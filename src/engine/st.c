#include "st.h"

#include <stdio.h>
#include <string.h>

#include "m68k.h"

extern int m68ki_remaining_cycles;     /* Musashi's cycle counter (m68kcpu.c) */

/* low memory: the vectors, then our code and data */
#define A_IDLE     0x600u          /* the main loop: polls the mailbox */
#define A_TIMERC   0x620u          /* the timer C handler: calls the replayer */
#define A_RTE      0x63Au
#define A_CRASH    0x63Cu          /* every unexpected exception */
#define A_MAILBOX  0x640u          /* entry.l, d0.l, d1.l, d2.l */
#define A_COOKIES  0x700u
#define A_HEAP     0x200000u       /* GEMDOS Malloc() from here up */
#define A_STACK    (ST_RAM_SIZE - 16)
/* timer C: 2457600 / 64 / 192 = 200 Hz, in CPU cycles (TC_PERIOD_NUM / MFP_CLOCK) */
#define TC_PERIOD_NUM ((uint64_t)CPU_CLOCK * 64 * 192)
#define PEND_MAX   65536           /* stereo frames waiting to be rendered */

static struct {
    uint8_t ram[ST_RAM_SIZE];
    Ym2149 ym;
    Mfp mfp;
    DmaSound dma;
    uint8_t ym_sel;
    uint32_t rate;
    uint64_t cycle, slice_base;    /* CPU cycles run; at the start of the current m68k_execute */
    uint64_t ym_ticks;             /* YM counter steps run */
    uint64_t next_tc, n_tc;        /* the next timer C tick, and its number */
    int hook_rem;                  /* Musashi's remaining cycles at the last instruction */
    int tc_rate, tc_count;
    bool ticking, in_call;
    uint32_t heap;
    uint32_t song, voice;
    float pend[2 * PEND_MAX];
    int npend;
    char crash[128];
    FILE *trace;
    /* MIDI (docs/re/midi.md): hooks around each replayer call from timer C, an external clock's ticks */
    void (*pre)(void *), (*post)(void *);
    void *hook_ud;
    bool external;                 /* while the replayer plays, timer C doesn't call it: clocks do */
    int ticks_wanted;              /* clocks received, ticks still to run */
    uint16_t mw_queue[16];         /* microwire commands waiting for the wire */
    int mw_n;
} M;

static uint64_t now(void) { return M.slice_base + (uint64_t)m68k_cycles_run(); }

/* run the YM and the DMA up to the CPU cycle c, into the pending output (the YM's counters at YM_COUNTER Hz) */
static void audio_to(uint64_t c)
{
    uint64_t target = c * YM_COUNTER / CPU_CLOCK;
    static int16_t mono[8192];
    static float st[2 * 8192];
    dma_advance(&M.dma, c);
    while (M.ym_ticks < target) {
        uint32_t n = (uint32_t)(target - M.ym_ticks);
        if (n > 4096) n = 4096;
        ym_run(&M.ym, n);
        M.ym_ticks += n;
        int got = ym_pull(&M.ym, mono, 8192);
        if (!got)
            continue;
        dma_mix(&M.dma, M.ram, ST_RAM_SIZE, mono, st, got);
        int room = PEND_MAX - M.npend;
        if (got > room) got = room;
        memcpy(M.pend + 2 * M.npend, st, sizeof(float) * 2 * (size_t)got);
        M.npend += got;
    }
}

/* ---------------------------------------------------------------- the bus */
static uint8_t io_read(uint32_t a)
{
    if (a >= 0xFF8800 && a < 0xFF8900)
        return (a & 3) == 0 ? (M.ym_sel < 16 ? M.ym.reg[M.ym_sel] : 0xFF) : 0xFF;
    if (a >= 0xFF8900 && a < 0xFF8940) {
        audio_to(now());
        return dma_read(&M.dma, a, now());
    }
    if (a >= 0xFFFA00 && a < 0xFFFA40) {
        if (!(a & 1)) return 0xFF;
        mfp_advance(&M.mfp, now());
        return mfp_read(&M.mfp, a);
    }
    return 0;
}

static void io_write(uint32_t a, uint8_t v)
{
    if (a >= 0xFF8800 && a < 0xFF8900) {
        if (a & 1) return;
        if (a & 2) {
            if (M.ym_sel < 16) {
                audio_to(now());
                ym_write(&M.ym, M.ym_sel, v);
                if (M.trace)
                    fprintf(M.trace, "%llu %d %d %u\n", (unsigned long long)now(), M.ym_sel, v, m68k_get_reg(NULL, M68K_REG_PPC));
            }
        } else
            M.ym_sel = v;
    } else if (a >= 0xFF8900 && a < 0xFF8940) {
        audio_to(now());
        dma_write(&M.dma, a, v, now());
    } else if (a >= 0xFFFA00 && a < 0xFFFA40) {
        if (!(a & 1)) return;
        mfp_advance(&M.mfp, now());
        mfp_write(&M.mfp, a, v);
        m68k_end_timeslice();          /* the next event or the interrupt line may have changed */
    }
}

static inline uint8_t rd8(uint32_t a)
{
    a &= 0xFFFFFF;
    return a < ST_RAM_SIZE ? M.ram[a] : io_read(a);
}

static inline void wr8(uint32_t a, uint8_t v)
{
    a &= 0xFFFFFF;
    if (a < ST_RAM_SIZE) M.ram[a] = v;
    else io_write(a, v);
}

unsigned int m68k_read_memory_8(unsigned int a) { return rd8(a); }
unsigned int m68k_read_memory_16(unsigned int a)
{
    a &= 0xFFFFFF;
    if (a + 1 < ST_RAM_SIZE) return (unsigned)M.ram[a] << 8 | M.ram[a + 1];
    return (unsigned)rd8(a) << 8 | rd8(a + 1);
}
unsigned int m68k_read_memory_32(unsigned int a) { return m68k_read_memory_16(a) << 16 | m68k_read_memory_16(a + 2); }
unsigned int m68k_read_disassembler_8(unsigned int a) { a &= 0xFFFFFF; return a < ST_RAM_SIZE ? M.ram[a] : 0; }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_disassembler_8(a) << 8 | m68k_read_disassembler_8(a + 1); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_disassembler_16(a) << 16 | m68k_read_disassembler_16(a + 2); }
void m68k_write_memory_8(unsigned int a, unsigned int v) { wr8(a, (uint8_t)v); }
void m68k_write_memory_16(unsigned int a, unsigned int v)
{
    a &= 0xFFFFFF;
    if (a + 1 < ST_RAM_SIZE) { M.ram[a] = (uint8_t)(v >> 8); M.ram[a + 1] = (uint8_t)v; return; }
    wr8(a, (uint8_t)(v >> 8));
    wr8(a + 1, (uint8_t)v);
}
void m68k_write_memory_32(unsigned int a, unsigned int v) { m68k_write_memory_16(a, v >> 16); m68k_write_memory_16(a + 2, v & 0xFFFF); }

/* ---------------------------------------------------------------- the ST's bus
 * The ST's GLUE gives the 68000 the bus in 4-cycle slots, so every instruction (and exception) takes a multiple
 * of 4 cycles: Musashi's MC68000 counts are rounded up before each instruction. */
static int round4(int used) { return (4 - (used & 3)) & 3; }

void st_instr_hook(unsigned int pc)
{
    if (pc == A_TIMERC + 8 && M.pre) M.pre(M.hook_ud);           /* the jsr to the replayer */
    else if (pc == A_TIMERC + 14 && M.post) M.post(M.hook_ud);   /* back from it */
    int used = M.hook_rem - m68ki_remaining_cycles;
    m68ki_remaining_cycles -= round4(used);
    M.hook_rem = m68ki_remaining_cycles;
}

/* ---------------------------------------------------------------- interrupts and traps */
int st_int_ack(int level)
{
    (void)level;
    int v = mfp_irq_vector(&M.mfp);
    m68k_end_timeslice();
    if (v < 0)
        return (int)M68K_INT_ACK_SPURIOUS;
    mfp_acknowledge(&M.mfp, v);
    return v;
}

static uint32_t peek32(uint32_t a) { return m68k_read_memory_32(a); }
static uint16_t peek16(uint32_t a) { return (uint16_t)m68k_read_memory_16(a); }
static void poke32(uint32_t a, uint32_t v) { m68k_write_memory_32(a, v); }
static void poke16(uint32_t a, uint16_t v) { m68k_write_memory_16(a, v); }

static uint32_t st_malloc(int32_t size)
{
    if (size < 0)
        return (ST_RAM_SIZE - 0x10000) - M.heap;      /* Malloc(-1): the largest free block */
    uint32_t p = M.heap, end = (p + (uint32_t)size + 15) & ~15u;
    if (end > ST_RAM_SIZE - 0x10000)
        return 0;
    M.heap = end;
    return p;
}

int st_trap(int t)
{
    uint32_t sp = m68k_get_reg(NULL, M68K_REG_A7);
    if (t == 1) {                                       /* GEMDOS */
        uint16_t fn = peek16(sp);
        uint32_t r = 0;
        switch (fn) {
        case 0x30: r = 0x1500; break;                   /* Sversion: GEMDOS 0.21 (TOS 1.4) */
        case 0x48: r = st_malloc((int32_t)peek32(sp + 2)); break;
        case 0x44: r = st_malloc((int32_t)peek32(sp + 2)); break;   /* Mxalloc: all RAM is ST RAM */
        case 0x49: r = 0; break;                        /* Mfree */
        default:
            snprintf(M.crash, sizeof M.crash, "GEMDOS call $%02X isn't emulated", fn);
            r = (uint32_t)-32;
        }
        m68k_set_reg(M68K_REG_D0, r);
        return 1;
    }
    if (t == 13) {                                      /* our crash stub: the frame is SR.w, PC.l */
        if (!M.crash[0])
            snprintf(M.crash, sizeof M.crash, "the 68000 took an unexpected exception (from $%06X)",
                     peek32(sp + 2) & 0xFFFFFF);
        m68k_end_timeslice();
        return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- the machine */
static void put_words(uint32_t a, const uint16_t *w, int n)
{
    for (int i = 0; i < n; i++) poke16(a + 2u * (uint32_t)i, w[i]);
}

void st_open(uint32_t rate)
{
    memset(&M, 0, sizeof M);
    M.rate = rate;
    ym_init(&M.ym, rate);
    mfp_init(&M.mfp);
    dma_init(&M.dma, rate);
    M.tc_rate = 50;
    M.heap = A_HEAP;
    for (uint32_t v = 2; v < 256; v++)
        poke32(v * 4, A_CRASH);
    poke32(0x60, A_RTE);                                /* spurious interrupt */
    poke32(0x114, A_TIMERC);                            /* MFP timer C (vector base $40 + 5) */
    poke32(0, A_STACK);
    poke32(4, A_IDLE);
    static const uint16_t idle[] = {
        0x2038, A_MAILBOX,                  /* idle: move.l mailbox.w,d0 */
        0x67FA,                             /*       beq.s idle */
        0x2040,                             /*       movea.l d0,a0 */
        0x4CF8, 0x0007, A_MAILBOX + 4,      /*       movem.l mailbox+4.w,d0-d2 */
        0x4E90,                             /*       jsr (a0) */
        0x42B8, A_MAILBOX,                  /*       clr.l mailbox.w */
        0x60EA,                             /*       bra.s idle */
    };
    put_words(A_IDLE, idle, sizeof idle / 2);
    static const uint16_t timerc[] = {
        0x48E7, 0xFFFE,                     /* movem.l d0-a6,-(sp) */
        0x46FC, 0x2500,                     /* move.w #$2500,sr (as PLAY_TC.S: timer effects run meanwhile) */
        0x4EB9, (ST_REPLAY_ADDR + REPLAY_PLAY) >> 16, (ST_REPLAY_ADDR + REPLAY_PLAY) & 0xFFFF,   /* jsr replayer+8 */
        0x4CDF, 0x7FFF,                     /* movem.l (sp)+,d0-a6 */
        0x08B8, 0x0005, 0xFA11,             /* bclr #5,$fffffa11.w (end of interrupt, if TOS's VR) */
        0x4E73,                             /* rte */
    };
    put_words(A_TIMERC, timerc, sizeof timerc / 2);
    poke16(A_RTE, 0x4E73);
    put_words(A_CRASH, (const uint16_t[]){0x4E4D, 0x60FE}, 2);   /* trap #13; bra.s * */
    /* the cookie jar: an STe (the replayer reads _MCH for the DMA sound, _CPU for caches) */
    poke32(0x5A0, A_COOKIES);
    poke32(A_COOKIES, 0x5F435055); poke32(A_COOKIES + 4, 0);            /* _CPU 68000 */
    poke32(A_COOKIES + 8, 0x5F4D4348); poke32(A_COOKIES + 12, 0x00010000);  /* _MCH STe */
    poke32(A_COOKIES + 16, 0x5F534E44); poke32(A_COOKIES + 20, 3);      /* _SND YM + 8-bit DMA */
    poke32(A_COOKIES + 24, 0); poke32(A_COOKIES + 28, 8);
    /* the MFP as TOS leaves it: timer C running and enabled */
    M.mfp.ierb = M.mfp.imrb = 0x20;
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    m68k_set_reg(M68K_REG_SR, 0x2300);
    M.n_tc = 1;
    M.next_tc = TC_PERIOD_NUM / MFP_CLOCK;
}

const char *st_load(const uint8_t *replay, size_t rlen, const uint8_t *myv, size_t vlen, const uint8_t *mys, size_t slen)
{
    uint32_t a = ST_REPLAY_ADDR;
    uint32_t offs = a + (uint32_t)((rlen + 1) & ~1u);      /* voiceoffset, songoffset, songlength */
    M.voice = offs + 12;
    M.song = (M.voice + (uint32_t)vlen + 1) & ~1u;
    if (M.song + slen >= A_HEAP)
        return "The song is too big for the ST's memory";
    memcpy(M.ram + a, replay, rlen);
    poke32(offs, M.voice - offs);
    poke32(offs + 4, M.song - (offs + 4));
    poke32(offs + 8, (uint32_t)slen);
    memcpy(M.ram + M.voice, myv, vlen);
    memcpy(M.ram + M.song, mys, slen);
    M.heap = A_HEAP;
    return NULL;
}

static void update_irq(void) { m68k_set_irq(mfp_irq_vector(&M.mfp) >= 0 ? 6 : 0); }

static void slice(void)
{
    uint64_t deadline = M.next_tc, e = mfp_next_event(&M.mfp);
    if (e < deadline) deadline = e;
    if (deadline > M.cycle + 2000) deadline = M.cycle + 2000;
    int want = deadline > M.cycle ? (int)(deadline - M.cycle) : 1;
    M.slice_base = M.cycle;
    M.hook_rem = want;
    int ran = m68k_execute(want);
    int tail = m68ki_remaining_cycles < M.hook_rem ? M.hook_rem - m68ki_remaining_cycles : 0;
    ran += round4(tail);                               /* the last instruction's bus slot */
    M.cycle += (uint64_t)(ran > 0 ? ran : want);
    audio_to(M.cycle);
    mfp_advance(&M.mfp, M.cycle);
    while (M.cycle >= M.next_tc) {
        M.next_tc = ++M.n_tc * TC_PERIOD_NUM / MFP_CLOCK;
        bool clocked = M.external && M.ram[M.song + 8 + 0x19];      /* (playing on an external clock) */
        if (M.ticking && !M.in_call && !clocked) {     /* maxYMiser's rate from the 200 Hz tick (PLAY_TC.S) */
            M.tc_count -= M.tc_rate;
            if (M.tc_count <= 0) {
                M.tc_count += 200;
                mfp_request(&M.mfp, 5);
            }
        }
    }
    /* a clock received: the next tick, once the last one is done */
    if (M.ticks_wanted > 0 && M.ticking && !M.in_call && !((M.mfp.iprb | M.mfp.isrb) & 0x20)) {
        M.ticks_wanted--;
        mfp_request(&M.mfp, 5);
    }
    /* the next microwire command, once the wire is free */
    dma_advance(&M.dma, M.cycle);
    if (M.mw_n && !M.dma.mw_busy) {
        uint16_t c = M.mw_queue[0];
        memmove(M.mw_queue, M.mw_queue + 1, (size_t)--M.mw_n * sizeof M.mw_queue[0]);
        dma_write(&M.dma, 0xFF8924, 0x07, M.cycle);
        dma_write(&M.dma, 0xFF8925, 0xFF, M.cycle);
        dma_write(&M.dma, 0xFF8922, (uint8_t)(c >> 8), M.cycle);
        dma_write(&M.dma, 0xFF8923, (uint8_t)c, M.cycle);
    }
    update_irq();
}

bool st_call(int entry, uint32_t d0, uint32_t d1, uint32_t d2)
{
    if (M.crash[0])
        return false;
    poke32(A_MAILBOX + 4, d0);
    poke32(A_MAILBOX + 8, d1);
    poke32(A_MAILBOX + 12, d2);
    poke32(A_MAILBOX, ST_REPLAY_ADDR + (uint32_t)entry);
    M.in_call = true;
    uint64_t limit = M.cycle + 8ull * CPU_CLOCK;           /* 8 s of 68000 time */
    while (peek32(A_MAILBOX) && !M.crash[0]) {
        if (M.cycle > limit) {
            snprintf(M.crash, sizeof M.crash, "the replayer didn't return from $%X", entry);
            break;
        }
        int keep = M.npend;
        slice();
        if (M.npend >= PEND_MAX - 4096)                   /* a long call: don't queue its silence */
            M.npend = keep < PEND_MAX / 2 ? keep : 0;
    }
    M.in_call = false;
    return !M.crash[0];
}

void st_set_tick_hooks(void (*pre)(void *), void (*post)(void *), void *ud)
{
    M.pre = pre;
    M.post = post;
    M.hook_ud = ud;
}

void st_external_clock(bool on) { M.external = on; if (!on) M.ticks_wanted = 0; }
void st_clock_tick(int n) { M.ticks_wanted += n; }

void st_microwire(uint16_t cmd)
{
    if (M.mw_n < (int)(sizeof M.mw_queue / sizeof M.mw_queue[0])) M.mw_queue[M.mw_n++] = cmd;
}

void st_set_rate(int hz) { M.tc_rate = hz < 1 ? 1 : hz > 200 ? 200 : hz; }
void st_ticking(bool on) { M.ticking = on; M.tc_count = 0; }

void st_render(float *out, int frames)
{
    while (M.npend < frames) {
        if (M.crash[0]) {                                  /* silence after a crash */
            memset(M.pend + 2 * M.npend, 0, sizeof(float) * 2 * (size_t)(frames - M.npend));
            M.npend = frames;
            break;
        }
        slice();
    }
    memcpy(out, M.pend, sizeof(float) * 2 * (size_t)frames);
    M.npend -= frames;
    memmove(M.pend, M.pend + 2 * frames, sizeof(float) * 2 * (size_t)M.npend);
}

void st_mute(int ch, bool m)
{
    if (ch == 3) M.dma.mute = m;
    else if (ch >= 0 && ch < 3) ym_set_mute(&M.ym, ch, m);
}

void st_trace(FILE *f) { M.trace = f; }
uint8_t *st_ram(void) { return M.ram; }
uint32_t st_song_addr(void) { return M.song; }
uint32_t st_voice_addr(void) { return M.voice; }
uint64_t st_cycles(void) { return M.cycle; }
const char *st_crash(void) { return M.crash; }
Ym2149 *st_ym(void) { return &M.ym; }
DmaSound *st_dma(void) { return &M.dma; }
Mfp *st_mfp(void) { return &M.mfp; }
