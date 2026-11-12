#include "mfp.h"

#include <string.h>

static const unsigned PRESCALE[8] = {0, 4, 10, 16, 50, 64, 100, 200};
/* timer -> interrupt channel (A 13, B 8, D 4), its bit in IERA/IERB etc. */
static const int CHANNEL[3] = {13, 8, 4};

void mfp_init(Mfp *m)
{
    memset(m, 0, sizeof *m);
    m->vr = 0x48;           /* TOS's: vectors from $100, software end of interrupt */
}

/* time unit: cpu_cycle * MFP_CLOCK (so both clocks are whole numbers) */
static uint64_t units(uint64_t cpu_cycle) { return cpu_cycle * MFP_CLOCK; }

static unsigned prescale(const MfpTimer *t) { return PRESCALE[t->ctrl & 7]; }

/* one tick of the timer's counter, in our units: prescale MFP cycles = prescale * CPU_CLOCK units */
static uint64_t tick(const MfpTimer *t) { return (uint64_t)prescale(t) * CPU_CLOCK; }

static void set_pending(Mfp *m, int ch)
{
    if (ch >= 8) {
        if (m->iera & (1 << (ch - 8))) m->ipra |= (uint8_t)(1 << (ch - 8));
    } else {
        if (m->ierb & (1 << ch)) m->iprb |= (uint8_t)(1 << ch);
    }
}

void mfp_request(Mfp *m, int channel) { set_pending(m, channel); }

void mfp_advance(Mfp *m, uint64_t cpu_cycle)
{
    uint64_t to = units(cpu_cycle);
    for (int i = 0; i < 3; i++) {
        MfpTimer *t = &m->t[i];
        if (!prescale(t) || (i < 2 && (t->ctrl & 8)))     /* stopped, or event-count mode (not used) */
            continue;
        uint64_t step = tick(t);
        /* each counter tick decrements; reaching 0 is an underflow: interrupt, reload from data */
        while (t->next && t->next <= to) {
            if (t->count == 1 || t->count == 0) {
                set_pending(m, CHANNEL[i]);
                t->count = t->data;
            } else
                t->count--;
            t->next += step;
        }
    }
    m->now = to;
}

uint64_t mfp_next_event(const Mfp *m)
{
    uint64_t best = UINT64_MAX;
    for (int i = 0; i < 3; i++) {
        const MfpTimer *t = &m->t[i];
        if (!prescale(t) || !t->next)
            continue;
        uint64_t remaining = (uint64_t)((t->count ? t->count : 256) - 1) * tick(t);
        uint64_t at = t->next + remaining;               /* the underflow */
        uint64_t cyc = (at + MFP_CLOCK - 1) / MFP_CLOCK;
        if (cyc < best) best = cyc;
    }
    return best;
}

static MfpTimer *timer_for(Mfp *m, uint32_t reg, int *which)
{
    switch (reg) {
    case 0x1F: *which = 0; return &m->t[0];
    case 0x21: *which = 1; return &m->t[1];
    case 0x25: *which = 2; return &m->t[2];
    default: return NULL;
    }
}

uint8_t mfp_read(Mfp *m, uint32_t addr)
{
    uint32_t reg = addr & 0x3F;
    int w;
    MfpTimer *t = timer_for(m, reg, &w);
    if (t)
        return t->count;
    switch (reg) {
    case 0x07: return m->iera;
    case 0x09: return m->ierb;
    case 0x0B: return m->ipra;
    case 0x0D: return m->iprb;
    case 0x0F: return m->isra;
    case 0x11: return m->isrb;
    case 0x13: return m->imra;
    case 0x15: return m->imrb;
    case 0x17: return m->vr;
    case 0x19: return m->t[0].ctrl;
    case 0x1B: return m->t[1].ctrl;
    case 0x1D: return (uint8_t)(m->t[2].ctrl & 7);
    default: return 0xFF;
    }
}

static void start(Mfp *m, MfpTimer *t)
{
    if (prescale(t))
        t->next = m->now + tick(t);
    else
        t->next = 0;
}

void mfp_write(Mfp *m, uint32_t addr, uint8_t v)
{
    uint32_t reg = addr & 0x3F;
    int w;
    MfpTimer *t = timer_for(m, reg, &w);
    if (t) {
        t->data = v;
        if (!prescale(t))
            t->count = v;               /* a stopped timer loads its counter too */
        return;
    }
    switch (reg) {
    case 0x07: m->iera = v; m->ipra &= v; break;   /* disabling a channel clears its pending bit */
    case 0x09: m->ierb = v; m->iprb &= v; break;
    case 0x0B: m->ipra &= v; break;                /* writing 0s clears pending bits */
    case 0x0D: m->iprb &= v; break;
    case 0x0F: m->isra &= v; break;
    case 0x11: m->isrb &= v; break;
    case 0x13: m->imra = v; break;
    case 0x15: m->imrb = v; break;
    case 0x17: m->vr = v; break;
    case 0x19:
    case 0x1B: {
        MfpTimer *tt = &m->t[reg == 0x19 ? 0 : 1];
        int was = prescale(tt) != 0;
        tt->ctrl = v & 0x1F;
        if (!prescale(tt)) tt->next = 0;
        else if (!was) { tt->count = tt->data; start(m, tt); }
        break;
    }
    case 0x1D: {                        /* timer C (high nibble, ignored) and D (low) */
        MfpTimer *tt = &m->t[2];
        int was = prescale(tt) != 0;
        tt->ctrl = v & 7;
        if (!prescale(tt)) tt->next = 0;
        else if (!was) { tt->count = tt->data; start(m, tt); }
        break;
    }
    default: break;
    }
}

/* the highest pending, unmasked channel not below one in service */
int mfp_irq_vector(Mfp *m)
{
    for (int ch = 15; ch >= 0; ch--) {
        uint8_t bit = (uint8_t)(1 << (ch & 7));
        int pend = ch >= 8 ? (m->ipra & bit) && (m->imra & bit) : (m->iprb & bit) && (m->imrb & bit);
        int serv = ch >= 8 ? (m->isra & bit) : (m->isrb & bit);
        if (serv)
            return -1;                  /* (a higher one is in service) */
        if (pend)
            return (m->vr & 0xF0) + ch;
    }
    return -1;
}

void mfp_acknowledge(Mfp *m, int vector)
{
    int ch = vector & 15;
    uint8_t bit = (uint8_t)(1 << (ch & 7));
    if (ch >= 8) {
        m->ipra &= (uint8_t)~bit;
        if (m->vr & 8) m->isra |= bit;  /* software end of interrupt: in service until cleared */
    } else {
        m->iprb &= (uint8_t)~bit;
        if (m->vr & 8) m->isrb |= bit;
    }
}
