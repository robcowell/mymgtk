#include "recipe.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "edit.h"
#include "roll.h"

#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

const char *const recipe_kind_names[RK_KINDS] = { "Tone", "Kick", "Snare", "Hi-hat", "Tom", "Noise sweep", "Sampled drum" };
const char *const recipe_timer_names[RT_KINDS] = { "None", "SID", "Sync-buzzer", "Pulse width (PWM)" };
const char *const recipe_wave_names[RECIPE_WAVES] = { "Saw down", "Triangle", "Saw up", "Triangle (inverted)" };
const char *const recipe_start_names[RS_KINDS] = { "Plain", "Blip up an octave", "Blip up a fifth",
                                                   "Zip down from an octave", "Scoop up" };
static const int8_t start_steps[RS_KINDS][5] = {
    { 0 }, { 1, 12 }, { 1, 7 }, { 4, 12, 9, 6, 3 }, { 3, -3, -2, -1 },   /* (a count, then semitones a tick) */
};
static const uint8_t waves[RECIPE_WAVES] = { 0x8, 0xA, 0xC, 0xE };

/* ---------------------------------------------------------------- presets */
#define TONE(...) { .kind = RK_TONE, .tone = true, .chordspeed = 1, __VA_ARGS__ }
const RecipePreset recipe_presets[] = {
    { "Square Lead", "Leads", "A plain square wave with a little vibrato: the YM's own voice.",
      TONE(.decay = 3, .sustain = 11, .vibdepth = 2, .vibdelay = 4) },
    { "Soft Lead", "Leads", "Fades in, holds, and wobbles gently.",
      TONE(.attack = 4, .sustain = 13, .level = 1, .vibdepth = 3, .vibdelay = 3) },
    { "Pluck", "Leads", "Starts loud and dies away, like a plucked string.", TONE(.decay = 1) },
    { "SID Lead", "Leads",
      "A timer switches the voice's volume at the note's pitch: the classic ST sound named after the C64's chip.",
      TONE(.sustain = 12, .decay = 3, .vibdepth = 2, .vibdelay = 8, .timer = RT_SID, .timerdepth = 3) },
    { "PWM Lead", "Leads", "A square whose width sweeps, made with a timer.",
      TONE(.decay = 2, .sustain = 10, .timer = RT_PWM, .timerdepth = 8) },
    { "Square Bass", "Bass", "A square bass that fades a little.", TONE(.decay = 2, .sustain = 9) },
    { "Buzzer Bass", "Bass", "The YM's envelope played as a wave: a buzzy bass (the voices share one envelope).",
      { .kind = RK_TONE, .buzzer = true, .wave = 1, .chordspeed = 1, .sustain = 15 } },
    { "Square + Buzzer Bass", "Bass", "The square and the envelope together: fat and gritty.",
      { .kind = RK_TONE, .tone = true, .buzzer = true, .wave = 1, .chordspeed = 1, .decay = 2, .sustain = 10,
        .level = 2 } },
    { "Sync-Buzzer Bass", "Bass", "A timer restarts the envelope at the note's pitch: a hard, metallic bass.",
      { .kind = RK_TONE, .buzzer = true, .wave = 0, .chordspeed = 1, .decay = 2, .sustain = 12,
        .timer = RT_SYNCBUZZ, .timerdepth = 7 } },
    { "Major Chord", "Chords", "Flicks between the notes of a major chord (one voice plays one note at a time).",
      TONE(.decay = 2, .sustain = 7, .chord = 1 + CHORD_MAJOR) },
    { "Minor Chord", "Chords", "A minor chord, as an arpeggio.", TONE(.decay = 2, .sustain = 7, .chord = 1 + CHORD_MINOR) },
    { "Power Chord", "Chords", "The note and its fifth.", TONE(.decay = 2, .sustain = 8, .chord = 1 + CHORD_POWER) },
    { "Octave Arp", "Chords", "The note and the octave above.", TONE(.decay = 3, .sustain = 9, .chord = 1 + CHORD_OCTAVE) },
    { "PWM Chords", "Chords", "A major chord on a pulse-width swept square.",
      TONE(.decay = 2, .sustain = 8, .chord = 1 + CHORD_MAJOR, .timer = RT_PWM, .timerdepth = 12) },
    { "Kick", "Drums", "A square falling fast in pitch, with a click of noise.",
      { .kind = RK_KICK, .decay = 1, .drop = 8, .noisepitch = 0 } },
    { "Snare", "Drums", "Noise over a short falling square.", { .kind = RK_SNARE, .decay = 1, .drop = 4, .noisepitch = 9 } },
    { "Closed Hi-hat", "Drums", "A short tick of high noise.", { .kind = RK_HAT, .decay = 0, .noisepitch = 1 } },
    { "Open Hi-hat", "Drums", "High noise that rings on.", { .kind = RK_HAT, .decay = 3, .noisepitch = 1 } },
    { "Tom", "Drums", "A square falling slowly in pitch.", { .kind = RK_TOM, .decay = 2, .drop = 3 } },
    { "Noise Sweep", "Drums", "Noise falling from a hiss to a rumble.", { .kind = RK_SWEEP, .decay = 3, .noisepitch = 0 } },
    { "Sampled Kick", "Drums", "A recorded-style kick played through the YM by a timer (a digidrum).",
      { .kind = RK_DIGI, .sample = 0, .drop = 0 } },
    { "Sampled Snare", "Drums", "A sampled snare, as a digidrum.", { .kind = RK_DIGI, .sample = 0, .drop = 1 } },
    /* (new presets go at the end: an instrument keeps its preset's number) */
    { "Chip Lead", "Leads", "Each note starts with a blip an octave up, then a late vibrato: a classic chip lead.",
      TONE(.decay = 2, .sustain = 11, .start = RS_BLIP_OCTAVE, .vibdepth = 2, .vibdelay = 6) },
    { "Brass", "Leads", "Swells in and scoops up to the note, with a slow vibrato.",
      TONE(.attack = 3, .sustain = 12, .start = RS_SCOOP, .vibdepth = 2, .vibdelay = 8, .vibspeed = 2) },
    { "Zap", "Leads", "A laser zip down onto each note.", TONE(.decay = 1, .sustain = 6, .start = RS_ZIP) },
    { "Organ", "Leads", "Full and steady, with a tremolo.", TONE(.sustain = 15, .level = 1, .trem = 2) },
    { "Pluck Bass", "Bass", "An octave down, with a click of noise at the start of each note.",
      TONE(.decay = 2, .sustain = 6, .octave = -1, .click = 1, .noisepitch = 3) },
    { "Rolling Major", "Chords", "A major chord played up and down.",
      TONE(.decay = 2, .sustain = 7, .chord = 1 + CHORD_MAJOR, .arpdir = 2) },
    { "PWM Pad", "Chords", "Fades in, with a slow pulse-width sweep and a gentle tremolo.",
      TONE(.attack = 6, .sustain = 11, .timer = RT_PWM, .timerdepth = 10, .pwmspeed = 3, .trem = 1, .tremspeed = 1) },
};
const int recipe_npresets = (int)(sizeof recipe_presets / sizeof recipe_presets[0]);

/* ---------------------------------------------------------------- the recipe bytes (formats.md 3.1.1) */
void recipe_pack(const Recipe *r, uint8_t o[9])
{
    o[0] = (uint8_t)((r->kind & 15) | (r->timer & 3) << 4 | (r->wave & 3) << 6);
    o[1] = (uint8_t)(r->tone | r->noise << 1 | r->buzzer << 2 | ((r->chordspeed ? r->chordspeed - 1 : 0) & 3) << 3 |
                     (r->pwmspeed & 3) << 5);
    o[2] = (uint8_t)((r->attack & 15) | (r->decay & 15) << 4);
    o[3] = (uint8_t)((r->sustain & 15) | (r->level & 15) << 4);
    o[4] = (uint8_t)((r->chord & 15) | (r->vibdepth & 15) << 4);
    o[5] = (uint8_t)((r->vibdelay & 15) | (r->timerdepth & 15) << 4);
    o[6] = (uint8_t)((r->noisepitch & 31) | (r->start & 7) << 5);
    if (r->kind == RK_TONE)
        o[7] = (uint8_t)((r->click & 3) | (r->trem & 3) << 2 | (r->tremspeed & 1) << 4);
    else
        o[7] = (uint8_t)((r->drop & 15) | (r->sample & 15) << 4);
    o[8] = (uint8_t)((r->octave & 7) | (r->vibspeed & 3) << 3 | (r->arpdir & 3) << 5);
}

void recipe_unpack(const uint8_t in[9], Recipe *r)
{
    memset(r, 0, sizeof *r);
    r->kind = in[0] & 15;
    if (r->kind >= RK_KINDS) r->kind = RK_TONE;
    r->timer = in[0] >> 4 & 3;
    r->wave = in[0] >> 6 & 3;
    r->tone = in[1] & 1;
    r->noise = in[1] >> 1 & 1;
    r->buzzer = in[1] >> 2 & 1;
    r->chordspeed = (uint8_t)((in[1] >> 3 & 3) + 1);
    r->attack = in[2] & 15;
    r->decay = in[2] >> 4;
    r->sustain = in[3] & 15;
    r->level = in[3] >> 4;
    r->chord = in[4] & 15;
    if (r->chord > CHORD_KINDS) r->chord = 0;
    r->vibdepth = in[4] >> 4;
    r->vibdelay = in[5] & 15;
    r->timerdepth = in[5] >> 4;
    r->noisepitch = in[6] & 31;
    r->pwmspeed = in[1] >> 5 & 3;
    r->start = in[6] >> 5;
    if (r->start >= RS_KINDS) r->start = 0;
    if (r->kind == RK_TONE) {
        r->click = in[7] & 3;
        r->trem = in[7] >> 2 & 3;
        r->tremspeed = in[7] >> 4 & 1;
    } else {
        r->drop = in[7] & 15;
        r->sample = in[7] >> 4;
    }
    r->octave = (int8_t)((in[8] & 7) ^ 4) - 4;          /* (3 bits, signed) */
    if (r->octave < -2) r->octave = -2;
    if (r->octave > 2) r->octave = 2;
    r->vibspeed = in[8] >> 3 & 3;
    r->arpdir = in[8] >> 5 & 3;
    if (r->arpdir > 2) r->arpdir = 0;
}

/* the 9 parameter bytes: record 25-31 and 42-43 */
static void params_get(const uint8_t *in, uint8_t p[9])
{
    memcpy(p, in + 25, 7);
    memcpy(p + 7, in + 42, 2);
}

static void params_set(uint8_t *in, const uint8_t p[9])
{
    memcpy(in + 25, p, 7);
    memcpy(in + 42, p + 7, 2);
}

static uint32_t fnv(uint32_t h, uint8_t b) { return (h ^ b) * 16777619u; }

uint32_t recipe_checksum(const MymSong *s, int inst)
{
    const uint8_t *in = s->inst[(inst - 1) & 31];
    uint32_t h = 2166136261u;
    for (int i = 16; i < 22; i++) h = fnv(h, in[i]);
    for (int i = 32; i < 42; i++) h = fnv(h, in[i]);
    for (int k = 0; k < SEQ_KINDS; k++) {
        int q = in[IN_SEQ + k];
        if (!q) { h = fnv(h, 0); continue; }
        int len = s->seq[q][126], rep = s->seq[q][127];
        h = fnv(h, 1);
        h = fnv(h, (uint8_t)len);
        h = fnv(h, (uint8_t)rep);
        for (int w = 0; w < len && w < MYM_SEQSTEPS; w++) {
            h = fnv(h, s->seq[q][2 * w]);
            h = fnv(h, s->seq[q][2 * w + 1]);
        }
    }
    return h;
}

bool recipe_read(const MymSong *s, int inst, Recipe *r, int *preset)
{
    if (inst < 1 || inst > MYM_INSTRUMENTS) return false;
    const uint8_t *in = s->inst[inst - 1];
    if (in[22] != 'Y' || in[23] != 1) return false;
    uint32_t sum = (uint32_t)in[44] << 24 | (uint32_t)in[45] << 16 | (uint32_t)in[46] << 8 | in[47];
    if (sum != recipe_checksum(s, inst)) return false;
    uint8_t p[9];
    params_get(in, p);
    if (r) recipe_unpack(p, r);
    if (preset) *preset = in[24] <= recipe_npresets ? in[24] : 0;
    return true;
}

/* ---------------------------------------------------------------- what's free */
bool recipe_slot_empty(const MymSong *s, int inst)
{
    const uint8_t *in = s->inst[(inst - 1) & 31];
    if (in[0]) return false;
    for (int k = 0; k < SEQ_KINDS; k++) if (in[IN_SEQ + k]) return false;
    uint8_t voices[MYM_INSTRUMENTS + 1];
    recipe_voices(s, voices);
    return !voices[inst];
}

int recipe_free_slot(const MymSong *s)
{
    for (int i = 1; i <= MYM_INSTRUMENTS; i++) if (recipe_slot_empty(s, i)) return i;
    return 0;
}

/* ---------------------------------------------------------------- building */
typedef struct {
    int len, rep;
    uint16_t w[MYM_SEQSTEPS];
} Seq;

static void seq_add(Seq *q, int v)
{
    if (q->len < MYM_SEQSTEPS) q->w[q->len++] = (uint16_t)v;
}

static bool seq_equal(const MymSong *s, int n, const Seq *q)
{
    if (s->seq[n][126] != q->len || s->seq[n][127] != q->rep) return false;
    for (int i = 0; i < q->len; i++)
        if (mym_seq_word(s, n, i) != q->w[i]) return false;
    return true;
}

static void seq_store(MymSong *s, int n, const Seq *q)
{
    memset(s->seq[n], 0, MYM_SEQBYTES);
    for (int i = 0; i < q->len; i++) mym_seq_setword(s, n, i, q->w[i]);
    s->seq[n][126] = (uint8_t)q->len;
    s->seq[n][127] = (uint8_t)q->rep;
}

static void seq_free(MymSong *s, int n)
{
    memset(s->seq[n], 0, MYM_SEQBYTES);
    s->seq[n][126] = 1;
}

/* the volume envelope: up over attack ticks, then down a step every decay ticks to the sustain, held */
static void envelope(Seq *v, const Recipe *r)
{
    int tn = r->trem ? (r->tremspeed ? 12 : 6) : 0, max = MYM_SEQSTEPS - tn;
    for (int i = 1; i <= r->attack; i++) seq_add(v, (15 * i + r->attack / 2) / r->attack);
    if (!r->attack) seq_add(v, 15);
    if (r->decay)
        for (int lvl = 14; lvl >= r->sustain && v->len < max; lvl--)
            for (int k = 0; k < r->decay && v->len < max; k++) seq_add(v, lvl);
    v->rep = v->len - 1;
    if (!tn) return;
    /* the tremolo: down from the level held and back, over and over */
    int hold = v->w[v->len - 1], depth = 2 * r->trem;
    v->rep = v->len;
    for (int i = 0; i < tn; i++) {
        int x = hold - (int)lround(depth * (1 - cos(2 * M_PI * i / tn)) / 2);
        seq_add(v, x < 0 ? 0 : x);
    }
}

static const int8_t chord_steps[CHORD_KINDS][3] = {
    { 0, 4, 7 }, { 0, 3, 7 }, { 0, 2, 7 }, { 0, 5, 7 }, { 0, 3, 6 }, { 0, 4, 8 }, { 0, 7, 12 }, { 0, 12, -1 },
};

typedef struct {
    uint8_t rec[MYM_INSTBYTES];
    Seq q[SEQ_KINDS];
    bool has[SEQ_KINDS];
    int sample;                   /* a digi drum: the sample to make (0 kick, 1 snare), -1 none */
} Built;

static void make(const Recipe *r, Built *b)
{
    memset(b, 0, sizeof *b);
    b->sample = -1;
    uint8_t *in = b->rec;
    in[IN_SEQSPEED] = 1;
    in[IN_DIGIRATE] = 0x20;
    in[IN_VOLUME] = r->level & 15;
    Seq *vol = &b->q[SEQ_VOL], *mix = &b->q[SEQ_MIX], *arp = &b->q[SEQ_ARP], *vib = &b->q[SEQ_VIB],
        *noise = &b->q[SEQ_NOISE], *fix = &b->q[SEQ_FIX], *tim = &b->q[SEQ_TIMER], *pwm = &b->q[SEQ_PWM];
    switch (r->kind) {
    case RK_TONE: {
        uint8_t dt = (uint8_t)((r->tone ? DT_SQUARE : 0) | (r->buzzer ? DT_BUZZER : 0) | (r->timer ? DT_TIMER : 0));
        int t = r->timer == RT_SID ? 0x5 : r->timer == RT_SYNCBUZZ ? 0xB : r->timer == RT_PWM ? 0x9 : 0;
        bool buzz = r->buzzer || r->timer == RT_SYNCBUZZ;
        /* (the arpeggio and vibrato move the sync-buzzer's envelope with its timer) */
        uint8_t dtp = (uint8_t)(dt | (r->timer == RT_SYNCBUZZ ? DT_BUZZER : 0));
        envelope(vol, r);
        b->has[SEQ_VOL] = true;
        int mixw = (r->noise ? 0x1000 : 0) | (r->tone ? 0x100 : 0) | (buzz ? 0x10 : 0) | t;
        for (int i = 0; i < (r->noise ? 0 : r->click); i++) seq_add(mix, mixw | 0x1000);
        seq_add(mix, mixw);
        mix->rep = mix->len - 1;
        b->has[SEQ_MIX] = true;
        if (r->noise || r->click) { seq_add(noise, r->noisepitch); b->has[SEQ_NOISE] = true; }
        in[IN_BUZZWAVE] = waves[r->wave & 3];
        in[IN_PORTA] = dt;
        /* the arpeggio: the start of the note, then the chord (or the note), all shifted by the octave */
        int oct = 12 * r->octave;
        const int8_t *st = start_steps[r->start < RS_KINDS ? r->start : 0];
        for (int i = 1; i <= st[0]; i++) seq_add(arp, (uint16_t)(int16_t)(st[i] + oct));
        arp->rep = arp->len;
        if (r->chord) {
            const int8_t *c = chord_steps[(r->chord - 1) % CHORD_KINDS];
            int n = c[2] >= 0 ? 3 : 2, order[4], no = 0;
            for (int k = 0; k < n; k++) order[no++] = r->arpdir == 1 ? c[n - 1 - k] : c[k];
            if (r->arpdir == 2 && n == 3) order[no++] = c[1];
            for (int k = 0; k < no; k++)
                for (int i = 0; i < (r->chordspeed ? r->chordspeed : 1); i++) seq_add(arp, (uint16_t)(int16_t)(order[k] + oct));
        } else
            seq_add(arp, (uint16_t)(int16_t)oct);
        if (r->chord || st[0] || oct) {
            in[IN_ARP] = dtp;
            b->has[SEQ_ARP] = true;
        }
        if (r->vibdepth) {
            in[IN_VIB] = dtp;
            for (int i = 0; i < r->vibdelay * 2; i++) seq_add(vib, 0);
            int a = r->vibdepth, h = (a + 1) / 2;
            vib->rep = vib->len;
            if (!r->vibspeed) {
                int shape[8] = { 0, h, a, h, 0, -h, -a, -h };
                for (int i = 0; i < 8; i++) seq_add(vib, (uint16_t)(int16_t)shape[i]);
            } else {
                static const int lens[4] = { 8, 4, 16, 32 };
                int n = lens[r->vibspeed & 3];
                for (int i = 0; i < n; i++) seq_add(vib, (uint16_t)(int16_t)lround(a * sin(2 * M_PI * i / n)));
            }
            b->has[SEQ_VIB] = true;
        }
        if (r->timer == RT_SID) {
            seq_add(tim, 0);
            seq_add(tim, 0xF);
            b->has[SEQ_TIMER] = true;
            in[IN_FIXDET] = DT_TIMER;
            in[IN_DETFINE] = r->timerdepth;
        } else if (r->timer == RT_SYNCBUZZ) {
            seq_add(tim, waves[r->wave & 3]);
            b->has[SEQ_TIMER] = true;
            in[IN_FIXDET] = DT_BUZZER;
            in[IN_DETCOARSE] = (uint8_t)(12 + r->timerdepth);     /* the envelope above the note (19: an octave and a fifth) */
        } else if (r->timer == RT_PWM) {
            in[IN_PULSEWIDTH] = 0x40;
            static const int lens[4] = { 12, 6, 24, 31 };
            int depth = 4 + r->timerdepth * 4, n = lens[r->pwmspeed & 3];
            for (int i = 0; i <= n; i++) seq_add(pwm, depth * i / n);
            for (int i = n - 1; i > 0; i--) seq_add(pwm, depth * i / n);
            b->has[SEQ_PWM] = true;
        }
        break;
    }
    case RK_KICK:
    case RK_TOM: {
        bool kick = r->kind == RK_KICK;
        int steps = 6 + 2 * (r->decay ? r->decay : 1);
        for (int i = 0; i < steps && i < MYM_SEQSTEPS; i++) seq_add(vol, 15 - 15 * i / steps);
        seq_add(vol, 0);
        vol->rep = vol->len - 1;
        seq_add(mix, kick ? 0x1100 : 0x100);
        if (kick) seq_add(mix, 0x100);
        mix->rep = mix->len - 1;
        seq_add(noise, r->noisepitch);
        int base = kick ? 0x180 : 0x100, step = (kick ? 0x30 : 0x10) * (r->drop ? r->drop : 1);
        for (int i = 0; i < steps && i < MYM_SEQSTEPS; i++) seq_add(fix, MIN(base + step * i, 0xFFE));
        fix->rep = fix->len - 1;
        in[IN_FIXFREQ] = DT_SQUARE;
        b->has[SEQ_VOL] = b->has[SEQ_MIX] = b->has[SEQ_FIX] = true;
        b->has[SEQ_NOISE] = kick;
        break;
    }
    case RK_SNARE: {
        int steps = 6 + 2 * (r->decay ? r->decay : 1);
        for (int i = 0; i < steps; i++) seq_add(vol, 15 - 15 * i / steps);
        seq_add(vol, 0);
        vol->rep = vol->len - 1;
        seq_add(mix, 0x1100);
        seq_add(mix, 0x1000);
        mix->rep = 1;
        for (int i = 0; i < 7; i++) seq_add(noise, MIN(r->noisepitch + i, 31));
        noise->rep = noise->len - 1;
        for (int i = 0; i < 3; i++) seq_add(fix, 0x200 + 0x30 * i * (r->drop ? r->drop : 1) / 2);
        fix->rep = fix->len - 1;
        in[IN_FIXFREQ] = DT_SQUARE;
        b->has[SEQ_VOL] = b->has[SEQ_MIX] = b->has[SEQ_NOISE] = b->has[SEQ_FIX] = true;
        break;
    }
    case RK_HAT:
    case RK_SWEEP: {
        bool sweep = r->kind == RK_SWEEP;
        int steps = sweep ? 8 + 6 * r->decay : 3 + 4 * r->decay;
        if (steps > MYM_SEQSTEPS - 1) steps = MYM_SEQSTEPS - 1;
        for (int i = 0; i < steps; i++) seq_add(vol, 12 - 12 * i / steps);
        seq_add(vol, 0);
        vol->rep = vol->len - 1;
        seq_add(mix, 0x1000);
        if (sweep) {
            for (int i = 0; i < steps; i++) seq_add(noise, MIN(r->noisepitch + 31 * i / steps, 31));
            noise->rep = noise->len - 1;
        } else
            seq_add(noise, r->noisepitch);
        b->has[SEQ_VOL] = b->has[SEQ_MIX] = b->has[SEQ_NOISE] = true;
        break;
    }
    case RK_DIGI:
        seq_add(vol, 15);
        seq_add(mix, 0xD);
        b->has[SEQ_VOL] = b->has[SEQ_MIX] = true;
        b->sample = r->drop & 1;            /* (0 a kick, 1 a snare) */
        break;
    }
    for (int k = 0; k < SEQ_KINDS; k++)
        if (b->has[k] && b->q[k].len == 1) b->q[k].rep = 0;
}

/* ---------------------------------------------------------------- samples */
static uint32_t rng = 1;
static double white(void)
{
    rng = rng * 1103515245u + 12345u;
    return (double)(rng >> 8 & 0xFFFF) / 32768.0 - 1.0;
}

void recipe_drum_sample(MymSong *s, int slot, int drum, double rate)
{
    static const double len[4] = { 0.30, 0.22, 0.06, 0.25 };
    uint32_t n = (uint32_t)(len[drum & 3] * rate);
    if (n > MYM_SAMPLE_MAX) n = MYM_SAMPLE_MAX;
    mym_sample_clear(s, slot);
    int8_t *d = mym_sample(s, slot);
    double ph = 0, lp = 0, prev = 0;
    rng = 1;
    for (uint32_t k = 0; k < n; k++) {
        double t = k / rate, x = 0;
        switch (drum & 3) {
        case 0: {                               /* kick: a falling sine with a click */
            double f = 45 + 130 * exp(-t * 28);
            ph += 2 * M_PI * f / rate;
            x = exp(-t * 9) * (t < 0.002 ? t / 0.002 : 1) * (sin(ph) + (t < 0.006 ? 0.5 * white() : 0)) * 0.95;
            break;
        }
        case 1: {                               /* snare: a tone and noise */
            ph += 2 * M_PI * (190 - 40 * t / 0.22) / rate;
            double w = white();
            lp += 0.6 * (w - lp);
            x = 0.55 * exp(-t * 30) * sin(ph) + 0.75 * exp(-t * 14) * lp;
            break;
        }
        default: {                              /* hats: high-passed noise */
            double w = white(), hp = w - prev;
            prev = w;
            x = 0.6 * exp(-t * ((drum & 3) == 2 ? 70 : 14)) * hp;
        }
        }
        double v = round(x * 127.0);
        d[k] = (int8_t)(v > 127 ? 127 : v < -127 ? -127 : v);
    }
    mym_set_sample_len(s, slot, n);
}

static int free_sample(const MymSong *s)
{
    bool used[MYM_SAMPLES] = { 0 };
    for (int i = 0; i < MYM_INSTRUMENTS; i++)
        if (s->inst[i][IN_DIGI] >= 1 && s->inst[i][IN_DIGI] <= 8) used[s->inst[i][IN_DIGI] - 1] = true;
    /* (and the DMA track's samples) */
    for (int e = 0; e < (s->length ? s->length : 256); e++) {
        int p = s->songlist[e][3];
        if (p >= MYM_REAL_PATTERNS) continue;
        for (int r = 0; r < MYM_ROWS; r++) {
            int a = s->patterns[p][r][DROW_SAMPLE1], b = s->patterns[p][r][DROW_SAMPLE2];
            if (a >= 1 && a <= 8) used[a - 1] = true;
            if (b >= 1 && b <= 8) used[b - 1] = true;
        }
    }
    for (int i = 0; i < MYM_SAMPLES; i++)
        if (!used[i] && !mym_sample_len(s, i)) return i + 1;
    for (int i = 0; i < MYM_SAMPLES; i++)
        if (!used[i]) return i + 1;
    return 0;
}

bool recipe_build(MymSong *s, int inst, const Recipe *r, int preset, const char *name)
{
    if (inst < 1 || inst > MYM_INSTRUMENTS) return false;
    Built b;
    make(r, &b);
    uint8_t *in = s->inst[inst - 1];
    /* the sequences everything else uses */
    uint8_t old[SEQ_KINDS];
    memcpy(old, in + IN_SEQ, SEQ_KINDS);
    memset(in + IN_SEQ, 0, SEQ_KINDS);
    bool used[256];
    mym_sequences_used(s, used);
    used[0] = true;
    int got[SEQ_KINDS] = { 0 };
    bool taken[256];
    memcpy(taken, used, sizeof taken);
    /* identical ones shared */
    for (int k = 0; k < SEQ_KINDS; k++) {
        if (!b.has[k]) continue;
        for (int n = 1; n < MYM_SEQUENCES && !got[k]; n++)
            if (used[n] && seq_equal(s, n, &b.q[k])) got[k] = n;
    }
    /* the rest: the instrument's own first, then free ones */
    for (int k = 0; k < SEQ_KINDS; k++) {
        if (!b.has[k] || got[k]) continue;
        for (int j = 0; j < SEQ_KINDS && !got[k]; j++)
            if (old[j] && !taken[old[j]]) got[k] = old[j];
        for (int n = 1; n < MYM_SEQUENCES && !got[k]; n++)
            if (!taken[n]) got[k] = n;
        if (!got[k]) {
            memcpy(in + IN_SEQ, old, SEQ_KINDS);
            return false;
        }
        taken[got[k]] = true;
    }
    int sample = 0;
    if (b.sample >= 0) {
        sample = in[IN_DIGI] >= 1 && in[IN_DIGI] <= 8 ? in[IN_DIGI] : 0;
        if (!sample) {
            sample = free_sample(s);
            if (!sample) {
                memcpy(in + IN_SEQ, old, SEQ_KINDS);
                return false;
            }
        }
    }
    /* now write: the old sequences nothing uses any more are freed */
    for (int j = 0; j < SEQ_KINDS; j++)
        if (old[j] && !taken[old[j]]) seq_free(s, old[j]);
    for (int k = 0; k < SEQ_KINDS; k++)
        if (b.has[k] && !used[got[k]]) seq_store(s, got[k], &b.q[k]);
    char keep[IN_NAMELEN + 1];
    memcpy(keep, in, IN_NAMELEN);
    keep[IN_NAMELEN] = 0;
    memcpy(in, b.rec, MYM_INSTBYTES);
    memset(in, 0, IN_NAMELEN + 1);
    snprintf((char *)in, IN_NAMELEN + 1, "%s", name ? name : keep);
    for (int k = 0; k < SEQ_KINDS; k++) in[IN_SEQ + k] = (uint8_t)got[k];
    if (sample) {
        recipe_drum_sample(s, sample - 1, b.sample, 614400.0 / 0x20);
        in[IN_DIGI] = (uint8_t)sample;
    }
    Recipe rr = *r;
    rr.sample = (uint8_t)sample;
    uint8_t p[9];
    recipe_pack(&rr, p);
    in[22] = 'Y';
    in[23] = 1;
    in[24] = (uint8_t)preset;
    params_set(in, p);
    uint32_t sum = recipe_checksum(s, inst);
    in[44] = (uint8_t)(sum >> 24);
    in[45] = (uint8_t)(sum >> 16);
    in[46] = (uint8_t)(sum >> 8);
    in[47] = (uint8_t)sum;
    return true;
}

/* ---------------------------------------------------------------- what the song plays */
void recipe_voices(const MymSong *s, uint8_t voices[MYM_INSTRUMENTS + 1])
{
    memset(voices, 0, MYM_INSTRUMENTS + 1);
    static Roll r;
    for (int e = 0; e < (s->length ? s->length : 256); e++)
        for (int t = 0; t < MYM_YM_TRACKS; t++) {
            int p = s->songlist[e][t];
            if (p >= MYM_REAL_PATTERNS) continue;
            roll_read(s, p, &r);
            for (int i = 0; i < r.nnotes; i++) {
                int inst = roll_instrument(&r, i);
                if (inst >= 1 && inst <= MYM_INSTRUMENTS) voices[inst] |= (uint8_t)(1 << t);
            }
        }
}

static bool mixer_any(const MymSong *s, int inst, uint16_t mask, int shift)
{
    int q = s->inst[(inst - 1) & 31][IN_SEQ + SEQ_MIX];
    if (!q) return false;
    for (int i = 0; i < s->seq[q][126] && i < MYM_SEQSTEPS; i++)
        if ((mym_seq_word(s, q, i) & mask) >> shift) return true;
    return false;
}

bool recipe_uses_noise(const MymSong *s, int inst) { return mixer_any(s, inst, 0x1000, 12); }

bool recipe_uses_buzzer(const MymSong *s, int inst)
{
    if (mixer_any(s, inst, 0x00F0, 4)) return true;
    return recipe_timer_type(s, inst) == 0xB || recipe_timer_type(s, inst) == 0xC;   /* (sync-buzzer) */
}

int recipe_timer_type(const MymSong *s, int inst)
{
    int q = s->inst[(inst - 1) & 31][IN_SEQ + SEQ_MIX];
    if (!q) return 0;
    for (int i = 0; i < s->seq[q][126] && i < MYM_SEQSTEPS; i++)
        if (mym_seq_word(s, q, i) & 0xF) return mym_seq_word(s, q, i) & 0xF;
    return 0;
}

/* ---------------------------------------------------------------- in words */
static void cat(char **buf, size_t *len, size_t *cap, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void cat(char **buf, size_t *len, size_t *cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char tmp[512];
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (*len + (size_t)n + 1 > *cap) {
        *cap = (*len + (size_t)n + 1) * 2;
        *buf = realloc(*buf, *cap);
    }
    memcpy(*buf + *len, tmp, (size_t)n + 1);
    *len += (size_t)n;
}

static const char *dt_text(uint8_t f)
{
    static char b[64];
    if (!f) return "nothing";
    b[0] = 0;
    if (f & DT_SQUARE) strcat(b, "square ");
    if (f & DT_BUZZER) strcat(b, "buzzer ");
    if (f & DT_TIMER) strcat(b, "timer ");
    b[strlen(b) - 1] = 0;
    return b;
}

static const char *timer_text(int t)
{
    switch (t) {
    case 0: return "no timer effect";
    case 1: return "sync square";
    case 5: return "SID";
    case 9: return "pulse width";
    case 0xB: return "sync-buzzer";
    case 0xC: return "sync-buzzer FM";
    case 0xD: return "digidrum";
    case 0xE: return "buzzer FM";
    case 0xF: return "square FM";
    default: return "nothing";
    }
}

const char *recipe_timer_effect_name(int t)
{
    switch (t & 15) {
    case 1: return "sync square";
    case 5: return "SID";
    case 9: return "pulse width (PWM)";
    case 0xB: return "sync-buzzer";
    case 0xC: return "sync-buzzer FM";
    case 0xD: return "digidrum";
    case 0xE: return "buzzer FM";
    case 0xF: return "square FM";
    default: return "";
    }
}

void recipe_summary(const MymSong *s, int inst, char *out, size_t n)
{
    const uint8_t *in = s->inst[(inst - 1) & 31];
    int q = in[IN_SEQ + SEQ_MIX];
    out[0] = 0;
    if (!q) { snprintf(out, n, "Silent: no mixer sequence"); return; }
    int len = s->seq[q][126];
    if (len < 1) len = 1;
    if (len > MYM_SEQSTEPS) len = MYM_SEQSTEPS;
    bool noise = false, square = false, buzz = false, changes = false, timers[16] = { 0 };
    for (int i = 0; i < len; i++) {
        uint16_t w = mym_seq_word(s, q, i);
        noise |= w >> 12 & 1;
        square |= w >> 8 & 1;
        buzz |= (w >> 4 & 15) != 0;
        timers[w & 15] = true;
        if (i && w != mym_seq_word(s, q, 0)) changes = true;
    }
    size_t at = 0;
#define ADD(...) do { if (at < n) at += (size_t)snprintf(out + at, n - at, __VA_ARGS__); } while (0)
    int parts = 0;
    const char *names[3][2] = { { "Square", "square" }, { "Noise", "noise" }, { "Buzzer", "buzzer" } };
    bool on[3] = { square, noise, buzz };
    for (int i = 0; i < 3; i++)
        if (on[i]) {
            ADD("%s%s", parts ? " + " : "", names[i][parts ? 1 : 0]);
            parts++;
        }
    bool anytimer = false;
    for (int t = 1; t < 16; t++) anytimer |= timers[t] && recipe_timer_effect_name(t)[0];
    if (!parts && !anytimer) ADD("Nothing: no square, noise, buzzer or timer effect");
    if (changes && parts) ADD(" (changing over %d steps)", len);
    for (int t = 1; t < 16; t++) {
        if (!timers[t] || !recipe_timer_effect_name(t)[0]) continue;
        const char *lead = parts++ ? " · timer: " : "Timer: ";
        if (t == 0xD && in[IN_DIGI]) ADD("%sdigidrum, sample %d", lead, in[IN_DIGI]);
        else ADD("%s%s", lead, recipe_timer_effect_name(t));
    }
    if (in[IN_SEQ + SEQ_ARP] && in[IN_ARP]) ADD(" · arpeggio");
    if (in[IN_SEQ + SEQ_VIB] && in[IN_VIB]) ADD(" · vibrato");
    if (in[IN_SEQ + SEQ_FIX] && in[IN_FIXFREQ]) ADD(" · fixed pitch");
    if (in[IN_SEQ + SEQ_NOISE] && noise && s->seq[in[IN_SEQ + SEQ_NOISE]][126] > 1) ADD(" · noise pitch moves");
#undef ADD
}

char *recipe_describe(const MymSong *s, int inst)
{
    const uint8_t *in = s->inst[(inst - 1) & 31];
    char *buf = NULL;
    size_t len = 0, cap = 0;
    char name[IN_NAMELEN + 1];
    memcpy(name, in, IN_NAMELEN);
    name[IN_NAMELEN] = 0;
    cat(&buf, &len, &cap, "Instrument %d, “%s”\n\n", inst, name);
    cat(&buf, &len, &cap, "Sequence speed: a step every %d tick%s\n", in[IN_SEQSPEED], in[IN_SEQSPEED] == 1 ? "" : "s");
    cat(&buf, &len, &cap, "Instrument volume: %d quieter than full\n", in[IN_VOLUME]);
    cat(&buf, &len, &cap, "Glides act on: %s · arpeggios on: %s · vibrato on: %s\n", dt_text(in[IN_PORTA]),
        dt_text(in[IN_ARP]), dt_text(in[IN_VIB]));
    if (in[IN_FIXFREQ]) cat(&buf, &len, &cap, "Fixed pitch (the fixed-frequency sequence) on: %s\n", dt_text(in[IN_FIXFREQ]));
    if (in[IN_FIXDET])
        cat(&buf, &len, &cap, "Detuned (%+d semitones, %+d fine) on: %s\n", (int8_t)in[IN_DETCOARSE],
            (int8_t)in[IN_DETFINE], dt_text(in[IN_FIXDET]));
    cat(&buf, &len, &cap, "Buzzer (envelope) shape: $%X\n", in[IN_BUZZWAVE]);
    if (in[IN_PULSEWIDTH]) cat(&buf, &len, &cap, "Pulse width: $%02X\n", in[IN_PULSEWIDTH]);
    if (in[IN_DIGI]) cat(&buf, &len, &cap, "Sample %d, at %d Hz\n", in[IN_DIGI], in[IN_DIGIRATE] ? 614400 / in[IN_DIGIRATE] : 0);
    static const char *const kinds[SEQ_KINDS] = { "Volume", "Arpeggio", "Vibrato", "Mixer", "Noise", "Fixed frequency",
                                                   "Timer", "Pulse width" };
    cat(&buf, &len, &cap, "\nSequences (a step a tick; the last step loops back to “repeat”):\n");
    for (int k = 0; k < SEQ_KINDS; k++) {
        int q = in[IN_SEQ + k];
        if (!q) continue;
        int n = s->seq[q][126], rep = s->seq[q][127];
        cat(&buf, &len, &cap, "\n%s: sequence %d, %d step%s, repeat from %d\n  ", kinds[k], q, n, n == 1 ? "" : "s", rep);
        for (int i = 0; i < n && i < MYM_SEQSTEPS; i++) {
            uint16_t w = mym_seq_word(s, q, i);
            if (k == SEQ_ARP || k == SEQ_VIB) cat(&buf, &len, &cap, "%d ", (int16_t)w);
            else cat(&buf, &len, &cap, k == SEQ_FIX || k == SEQ_MIX ? "%04X " : "%X ", w);
        }
        if (k == SEQ_MIX) {
            uint16_t w = mym_seq_word(s, q, 0);
            cat(&buf, &len, &cap, "\n  (first step: %s%s%s%s)", w & 0x1000 ? "noise, " : "", w & 0x100 ? "square, " : "",
                w & 0xF0 ? "buzzer, " : "", timer_text(w & 0xF));
        }
        cat(&buf, &len, &cap, "\n");
    }
    Recipe r;
    int preset;
    if (recipe_read(s, inst, &r, &preset))
        cat(&buf, &len, &cap, "\nBuilt by ymonkey%s%s.\n", preset ? " from the preset " : " in the designer",
            preset ? recipe_presets[preset - 1].name : "");
    else
        cat(&buf, &len, &cap, "\nMade (or changed) in mymgtk or maxYMiser: ymonkey plays it as it is.\n");
    return buf;
}
