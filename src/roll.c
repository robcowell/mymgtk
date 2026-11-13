#include "roll.h"

#include <stdlib.h>
#include <string.h>

const char *const roll_glide_names[GLIDE_KINDS] = { "Slow", "Medium", "Fast" };
const char *const roll_chord_names[CHORD_KINDS] = { "Major", "Minor", "Sus2", "Sus4", "Diminished", "Augmented",
                                                     "Power", "Octave" };
/* P's rate (period units a tick), and X's two semitone steps above the note ($F_: a 2-step arpeggio) */
static const uint8_t glide_rate[GLIDE_KINDS] = { 0x04, 0x10, 0x40 };
static const uint8_t chord_x[CHORD_KINDS] = { 0x47, 0x37, 0x27, 0x57, 0x36, 0x48, 0xF7, 0xFC };

static bool is_note(uint8_t n) { return n >= 2; }
static bool row_blank(const uint8_t *b) { for (int i = 0; i < 7; i++) if (b[i]) return false; return true; }

void roll_read(const MymSong *s, int pattern, Roll *r)
{
    memset(r, 0, sizeof *r);
    int cur = -1;                         /* the note sounding */
    for (int row = 0; row < MYM_ROWS; row++) {
        const uint8_t *b = s->patterns[pattern & 0xFF][row];
        if (is_note(b[ROW_NOTE])) {
            if (cur >= 0) r->notes[cur].len = row - r->notes[cur].start;
            cur = r->nnotes++;
            RollNote *n = &r->notes[cur];
            n->start = row;
            memcpy(n->row, b, 7);
            continue;
        }
        if (b[ROW_NOTE] == MYM_NOTE_OFF && cur >= 0) {
            RollNote *n = &r->notes[cur];
            n->len = row - n->start;
            n->off = true;
            memcpy(n->offrow, b, 7);
            cur = -1;
            continue;
        }
        if (!row_blank(b)) {
            memcpy(r->other[row], b, 7);
            r->hasother[row] = true;
        }
    }
    if (cur >= 0) r->notes[cur].len = MYM_ROWS - r->notes[cur].start;
}

static int by_start(const void *a, const void *b)
{
    return ((const RollNote *)a)->start - ((const RollNote *)b)->start;
}

void roll_sort(Roll *r)
{
    qsort(r->notes, (size_t)r->nnotes, sizeof r->notes[0], by_start);
    /* one note a row: a later one at the same row replaces an earlier one (qsort isn't stable: keep the last
     * in index order is not knowable, so keep the first) */
    int k = 0;
    for (int i = 0; i < r->nnotes; i++) {
        if (k && r->notes[k - 1].start == r->notes[i].start) continue;
        r->notes[k++] = r->notes[i];
    }
    r->nnotes = k;
}

void roll_write(MymSong *s, int pattern, Roll *r)
{
    roll_sort(r);
    uint8_t (*p)[MYM_ROWBYTES] = s->patterns[pattern & 0xFF];
    memset(p, 0, sizeof s->patterns[0]);
    for (int row = 0; row < MYM_ROWS; row++)
        if (r->hasother[row]) memcpy(p[row], r->other[row], 7);
    for (int i = 0; i < r->nnotes; i++) {
        RollNote *n = &r->notes[i];
        if (n->start < 0 || n->start >= MYM_ROWS) continue;
        int next = i + 1 < r->nnotes ? r->notes[i + 1].start : MYM_ROWS;
        if (n->len < 1) n->len = 1;
        if (n->start + n->len > next) n->len = next - n->start;
        int end = n->start + n->len;
        /* a note that ends before the next one starts (or before the pattern's end) needs a note off */
        if (end < next && end < MYM_ROWS) {
            if (!n->off) {
                memset(n->offrow, 0, 7);
                if (r->hasother[end]) memcpy(n->offrow + 1, r->other[end] + 1, 6);
                n->off = true;
            }
        } else
            n->off = false;
        memcpy(p[n->start], n->row, 7);
        if (n->off) {
            n->offrow[ROW_NOTE] = MYM_NOTE_OFF;
            memcpy(p[end], n->offrow, 7);
        }
    }
}

int roll_instrument(const Roll *r, int index)
{
    if (index < 0 || index >= r->nnotes) return 0;
    if (r->notes[index].row[ROW_INST]) return r->notes[index].row[ROW_INST];
    int start = r->notes[index].start, best = -1, inst = 0;
    for (int i = 0; i < r->nnotes; i++)
        if (r->notes[i].start < start && r->notes[i].row[ROW_INST] && r->notes[i].start > best) {
            best = r->notes[i].start;
            inst = r->notes[i].row[ROW_INST];
        }
    for (int row = best + 1; row < start; row++)
        if (r->hasother[row] && r->other[row][ROW_INST]) inst = r->other[row][ROW_INST];
    return inst;
}

int roll_note_at(const Roll *r, int row, int pitch)
{
    for (int i = 0; i < r->nnotes; i++) {
        const RollNote *n = &r->notes[i];
        if (row >= n->start && row < n->start + n->len && (pitch < 0 || n->row[ROW_NOTE] == pitch)) return i;
    }
    return -1;
}

int roll_add(Roll *r, int start, int len, int note, int inst)
{
    if (start < 0 || start >= MYM_ROWS) return -1;
    if (len < 1) len = 1;
    if (start + len > MYM_ROWS) len = MYM_ROWS - start;
    /* what overlaps: a note starting inside goes, one sounding at start is cut there */
    for (int i = 0; i < r->nnotes; i++) {
        RollNote *n = &r->notes[i];
        if (n->start >= start && n->start < start + len) { roll_remove(r, i); i--; continue; }
        if (n->start < start && n->start + n->len > start) n->len = start - n->start;
    }
    if (r->nnotes >= MYM_ROWS) return -1;
    RollNote *n = &r->notes[r->nnotes++];
    memset(n, 0, sizeof *n);
    n->start = start;
    n->len = len;
    n->row[ROW_NOTE] = (uint8_t)note;
    n->row[ROW_INST] = (uint8_t)inst;
    n->off = true;
    roll_sort(r);
    return roll_note_at(r, start, -1);
}

void roll_remove(Roll *r, int index)
{
    if (index < 0 || index >= r->nnotes) return;
    memmove(&r->notes[index], &r->notes[index + 1], (size_t)(r->nnotes - index - 1) * sizeof r->notes[0]);
    r->nnotes--;
}

RollFx roll_fx(const RollNote *n, int *kind)
{
    uint8_t t = n->row[ROW_FX1], v = n->row[ROW_FX1V];
    if (kind) *kind = -1;
    if (!t) return RFX_NONE;
    if (t == 'P') {
        for (int k = 0; k < GLIDE_KINDS; k++) if (glide_rate[k] == v && kind) *kind = k;
        return RFX_GLIDE;
    }
    if (t == 'X') {
        for (int k = 0; k < CHORD_KINDS; k++) if (chord_x[k] == v && kind) *kind = k;
        return RFX_CHORD;
    }
    return RFX_OTHER;
}

void roll_set_fx(RollNote *n, RollFx fx, int kind)
{
    switch (fx) {
    case RFX_NONE: n->row[ROW_FX1] = 0; n->row[ROW_FX1V] = 0; break;
    case RFX_GLIDE:
        if (kind < 0 || kind >= GLIDE_KINDS) kind = GLIDE_MEDIUM;
        n->row[ROW_FX1] = 'P'; n->row[ROW_FX1V] = glide_rate[kind]; break;
    case RFX_CHORD:
        if (kind < 0 || kind >= CHORD_KINDS) kind = CHORD_MAJOR;
        n->row[ROW_FX1] = 'X'; n->row[ROW_FX1V] = chord_x[kind]; break;
    case RFX_OTHER: break;
    }
}

/* ---------------------------------------------------------------- the DMA track */
void roll_read_dma(const MymSong *s, int pattern, Roll *r)
{
    memset(r, 0, sizeof *r);
    for (int row = 0; row < MYM_ROWS; row++) {
        const uint8_t *b = s->patterns[pattern & 0xFF][row];
        uint8_t rest[7];
        memcpy(rest, b, 7);
        if (is_note(b[DROW_NOTE1])) {
            RollNote *n = &r->notes[r->nnotes++];
            n->start = row;
            n->len = 1;
            memcpy(n->row, b, 3);
            memset(rest, 0, 3);
        }
        if (!row_blank(rest)) {
            memcpy(r->other[row], rest, 7);
            r->hasother[row] = true;
        }
    }
}

void roll_write_dma(MymSong *s, int pattern, Roll *r)
{
    roll_sort(r);
    uint8_t (*p)[MYM_ROWBYTES] = s->patterns[pattern & 0xFF];
    memset(p, 0, sizeof s->patterns[0]);
    for (int row = 0; row < MYM_ROWS; row++)
        if (r->hasother[row]) memcpy(p[row], r->other[row], 7);
    for (int i = 0; i < r->nnotes; i++) {
        RollNote *n = &r->notes[i];
        if (n->start < 0 || n->start >= MYM_ROWS) continue;
        n->len = 1;
        memcpy(p[n->start], n->row, 3);
    }
}
