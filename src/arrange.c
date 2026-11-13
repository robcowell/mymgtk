#include "arrange.h"

#include <string.h>

#include "edit.h"

int arr_length(const MymSong *s) { return s->length ? s->length : MYM_SONGLEN; }

static bool in_song(const MymSong *s, int pos) { return pos >= 0 && pos < arr_length(s); }

int arr_rows(const MymSong *s, int pos)
{
    if (!in_song(s, pos)) return MYM_ROWS;
    for (int r = 0; r < MYM_ROWS; r++)
        for (int t = 0; t < MYM_YM_TRACKS; t++) {
            int p = s->songlist[pos][t];
            if (p >= MYM_REAL_PATTERNS) continue;
            const uint8_t *row = s->patterns[p][r];
            if (row[ROW_FX1] == 'B' || row[ROW_FX2] == 'B') return r + 1;
        }
    return MYM_ROWS;
}

bool arr_skipped(const MymSong *s, int pos)
{
    int n = arr_length(s);
    if (pos <= 0 || pos >= n - 1) return false;
    for (int t = 0; t < MYM_TRACKS; t++)
        if (s->songlist[pos][t] == MYM_PAT_LOOP) return true;
    return false;
}

static int rate(const MymSong *s)
{
    int hz = s->state[ST_TCHZ];
    return hz >= 25 && hz <= 200 ? hz : 50;
}

static int start_speed(const MymSong *s)
{
    int v = s->state[ST_SPEED];
    return v >= 1 ? v : 6;
}

/* one row's S effect (the last column wins, as the replayer parses FX1 then FX2), or the speed as it was */
static int row_speed(const MymSong *s, int pos, int row, int speed)
{
    for (int t = 0; t < MYM_YM_TRACKS; t++) {
        int p = s->songlist[pos][t];
        if (p >= MYM_REAL_PATTERNS) continue;
        const uint8_t *r = s->patterns[p][row];
        if (r[ROW_FX1] == 'S' && r[ROW_FX1V] >= 2) speed = r[ROW_FX1V];
        if (r[ROW_FX2] == 'S' && r[ROW_FX2V] >= 2) speed = r[ROW_FX2V];
    }
    return speed;
}

int arr_speed_at(const MymSong *s, int pos)
{
    int speed = start_speed(s);
    for (int e = 0; e < pos && e < arr_length(s); e++) {
        if (arr_skipped(s, e)) continue;
        int rows = arr_rows(s, e);
        for (int r = 0; r < rows; r++) speed = row_speed(s, e, r, speed);
    }
    return speed;
}

double arr_row_time(const MymSong *s, int pos, int row, int speed0)
{
    int speed = speed0 ? speed0 : arr_speed_at(s, pos);
    long ticks = 0;
    for (int r = 0; r < row && r < MYM_ROWS; r++) {
        speed = row_speed(s, pos, r, speed);
        ticks += speed;
    }
    return (double)ticks / rate(s);
}

double arr_times(const MymSong *s, double *times, int n)
{
    int speed = start_speed(s);
    double t = 0;
    int len = arr_length(s);
    for (int e = 0; e < len; e++) {
        double start = t;
        if (!arr_skipped(s, e)) {
            int rows = arr_rows(s, e);
            long ticks = 0;
            for (int r = 0; r < rows; r++) {
                speed = row_speed(s, e, r, speed);
                ticks += speed;
            }
            t += (double)ticks / rate(s);
        }
        if (e < n) { times[e * 2] = start; times[e * 2 + 1] = t - start; }
    }
    return t;
}

int arr_uses(const MymSong *s, int p)
{
    int k = 0;
    for (int e = 0; e < arr_length(s); e++)
        for (int t = 0; t < MYM_TRACKS; t++) k += s->songlist[e][t] == p;
    return k;
}

int arr_free_pattern(const MymSong *s)
{
    bool used[256];
    mym_patterns_used(s, used);
    /* (the DMA track's patterns count as used even when the song is ST only: they're its data) */
    for (int e = 0; e < arr_length(s); e++)
        if (s->songlist[e][3] < MYM_REAL_PATTERNS) used[s->songlist[e][3]] = true;
    int unused = -1;
    for (int p = 0; p < MYM_REAL_PATTERNS; p++) {
        if (used[p]) continue;
        if (mym_pattern_empty(s, p)) return p;
        if (unused < 0) unused = p;
    }
    return unused;
}

int arr_new_pattern(MymSong *s)
{
    int p = arr_free_pattern(s);
    if (p >= 0) memset(s->patterns[p], 0, sizeof s->patterns[p]);
    return p;
}

int arr_copy_pattern(MymSong *s, int src)
{
    if (src < 0 || src >= MYM_REAL_PATTERNS) return -1;
    int p = arr_free_pattern(s);
    if (p >= 0) memcpy(s->patterns[p], s->patterns[src], sizeof s->patterns[p]);
    return p;
}

/* ---------------------------------------------------------------- positions */
static void set_length(MymSong *s, int n) { s->length = (uint8_t)(n >= MYM_SONGLEN ? 0 : n); }

static void empty_entry(uint8_t *e) { memset(e, MYM_PAT_EMPTY, MYM_TRACKS); }

/* make room before pos (pos may be the length: at the end) */
static bool open_gap(MymSong *s, int pos)
{
    int n = arr_length(s);
    if (n >= MYM_SONGLEN || pos < 0 || pos > n) return false;
    memmove(s->songlist[pos + 1], s->songlist[pos], (size_t)(n - pos) * MYM_TRACKS);
    empty_entry(s->songlist[pos]);
    set_length(s, n + 1);
    if (s->repeat >= pos && s->repeat < n && n > 1) s->repeat++;
    return true;
}

bool arr_insert_pos(MymSong *s, int pos) { return open_gap(s, pos); }

bool arr_copy_pos(MymSong *s, int from, int to, bool linked)
{
    if (!in_song(s, from) || arr_length(s) >= MYM_SONGLEN || to < 0 || to > arr_length(s)) return false;
    uint8_t e[MYM_TRACKS];
    memcpy(e, s->songlist[from], MYM_TRACKS);
    if (!open_gap(s, to)) return false;
    memcpy(s->songlist[to], e, MYM_TRACKS);
    if (linked) return true;
    /* a copy of each pattern, placed at once so the next search sees it used (the same pattern twice in one
     * entry: one copy for both) */
    for (int t = 0; t < MYM_TRACKS; t++) {
        int p = e[t];
        if (p >= MYM_REAL_PATTERNS) continue;
        int prev = -1;
        for (int u = 0; u < t; u++)
            if (e[u] == p) prev = u;
        if (prev >= 0) { s->songlist[to][t] = s->songlist[to][prev]; continue; }
        int q = arr_copy_pattern(s, p);
        if (q < 0) {
            /* no room: undo (the copies made so far go back to being free, emptied) */
            for (int u = 0; u < t; u++)
                if (s->songlist[to][u] != e[u]) memset(s->patterns[s->songlist[to][u]], 0, sizeof s->patterns[0]);
            arr_delete_pos(s, to);
            return false;
        }
        s->songlist[to][t] = (uint8_t)q;
    }
    return true;
}

bool arr_delete_pos(MymSong *s, int pos)
{
    int n = arr_length(s);
    if (n <= 1 || !in_song(s, pos)) return false;
    memmove(s->songlist[pos], s->songlist[pos + 1], (size_t)(n - pos - 1) * MYM_TRACKS);
    memset(s->songlist[n - 1], 0, MYM_TRACKS);          /* (bytes past the length are 0, as maxYMiser leaves them) */
    set_length(s, n - 1);
    if (s->repeat > pos) s->repeat--;
    if (s->repeat >= n - 1) s->repeat = (uint8_t)(n - 2);
    return true;
}

bool arr_move_pos(MymSong *s, int from, int to)
{
    int n = arr_length(s);
    if (!in_song(s, from) || !in_song(s, to)) return false;
    if (from == to) return true;
    uint8_t e[MYM_TRACKS];
    memcpy(e, s->songlist[from], MYM_TRACKS);
    bool loop = s->repeat == from;
    if (from < to) {
        memmove(s->songlist[from], s->songlist[from + 1], (size_t)(to - from) * MYM_TRACKS);
        if (!loop && s->repeat > from && s->repeat <= to) s->repeat--;
    } else {
        memmove(s->songlist[to + 1], s->songlist[to], (size_t)(from - to) * MYM_TRACKS);
        if (!loop && s->repeat >= to && s->repeat < from) s->repeat++;
    }
    memcpy(s->songlist[to], e, MYM_TRACKS);
    if (loop) s->repeat = (uint8_t)to;
    (void)n;
    return true;
}

/* ---------------------------------------------------------------- clips */
static void grow_to(MymSong *s, int pos)
{
    int n = arr_length(s);
    if (s->length == 0) return;               /* (already all 256) */
    while (n <= pos && n < MYM_SONGLEN) {
        empty_entry(s->songlist[n]);
        n++;
    }
    set_length(s, n);
}

bool arr_place(MymSong *s, int t1, int pos1, int t2, int pos2, bool copy, bool linked)
{
    if (!arr_compatible(t1, t2) || !in_song(s, pos1) || pos2 < 0 || pos2 >= MYM_SONGLEN || t1 < 0 || t1 > 3 ||
        t2 < 0 || t2 > 3)
        return false;
    if (t1 == t2 && pos1 == pos2) return true;
    int p = s->songlist[pos1][t1];
    if (copy && !linked && p < MYM_REAL_PATTERNS) {
        p = arr_copy_pattern(s, p);
        if (p < 0) return false;
    }
    grow_to(s, pos2);
    s->songlist[pos2][t2] = (uint8_t)p;
    if (!copy) s->songlist[pos1][t1] = MYM_PAT_EMPTY;
    return true;
}

void arr_clear(MymSong *s, int t, int pos)
{
    if (in_song(s, pos) && t >= 0 && t < MYM_TRACKS) s->songlist[pos][t] = MYM_PAT_EMPTY;
}

bool arr_set_new(MymSong *s, int t, int pos)
{
    if (t < 0 || t >= MYM_TRACKS || pos < 0 || pos >= MYM_SONGLEN) return false;
    int p = arr_new_pattern(s);
    if (p < 0) return false;
    grow_to(s, pos);
    s->songlist[pos][t] = (uint8_t)p;
    return true;
}

bool arr_make_unique(MymSong *s, int t, int pos)
{
    if (!in_song(s, pos) || t < 0 || t >= MYM_TRACKS) return false;
    int p = s->songlist[pos][t];
    if (p >= MYM_REAL_PATTERNS || arr_uses(s, p) <= 1) return true;
    int q = arr_copy_pattern(s, p);
    if (q < 0) return false;
    s->songlist[pos][t] = (uint8_t)q;
    return true;
}

int arr_transpose(MymSong *s, int t, int pos, int semitones, bool every)
{
    if (!in_song(s, pos) || t < 0 || t >= MYM_YM_TRACKS) return 0;
    if (!every && !arr_make_unique(s, t, pos)) return -1;
    int p = s->songlist[pos][t];
    if (p >= MYM_REAL_PATTERNS) return 0;
    MymRange r = { .scope = SCOPE_PATTERN, .track = t, .pattern = p };
    return mym_transpose(s, &r, semitones);
}

void arr_set_loop(MymSong *s, int pos)
{
    if (in_song(s, pos)) s->repeat = (uint8_t)pos;
}
