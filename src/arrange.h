/* The song list as an arrangement (ymonkey, docs/ymonkey.md): lanes of clips, one lane per track and one column
 * per song position. A clip is the pattern a track plays at a position; the presets show as a gap ($FF), a stop
 * ($FE, a note off) or a jam loop ($FD, which normal play skips). All four tracks move on together, so the
 * columns line up by themselves; a position is 64 rows unless a YM track breaks it early with B.
 *
 * Everything edits the song list and patterns in place, through the model the full editor uses, and leaves
 * what it doesn't change as it was. No GTK. */
#ifndef MYM_ARRANGE_H
#define MYM_ARRANGE_H

#include <stdbool.h>

#include "model.h"

/* the number of song positions (a length of 0 means all 256, as the replayer reads it) */
int arr_length(const MymSong *s);
/* the rows position pos plays: up to and including the first row with a B effect in a YM track, else 64 */
int arr_rows(const MymSong *s, int pos);
/* normal play skips a position with $FD in any track, except the first and the last (formats.md 2.2) */
bool arr_skipped(const MymSong *s, int pos);
/* the position's start and its length in seconds, from the song speed (ticks a row), the replay rate (TC Hz)
 * and the S effects met on the way; times[pos * 2] = start, times[pos * 2 + 1] = length (0 for a skipped
 * one). n: room for that many positions. Returns the song's length once through, in seconds. */
double arr_times(const MymSong *s, double *times, int n);
/* the time of a row inside position pos, from its start, at the speed it begins with (speed0: 0 = the song's) */
double arr_row_time(const MymSong *s, int pos, int row, int speed0);
/* the speed in force at the start of position pos (the song speed, then S effects in play order) */
int arr_speed_at(const MymSong *s, int pos);

/* how many cells of the song list (within its length, every track) play pattern p */
int arr_uses(const MymSong *s, int p);
/* a pattern nothing plays: the first one that's also empty, else the first unused one (cleared). -1: none */
int arr_free_pattern(const MymSong *s);
int arr_new_pattern(MymSong *s);                 /* a free pattern, emptied; -1 if none */
int arr_copy_pattern(MymSong *s, int src);       /* a free pattern holding src's rows; -1 if none */

/* track kinds: YM tracks (0-2) and the DMA track (3) have different rows, so clips only move between YM lanes */
static inline bool arr_compatible(int t1, int t2) { return (t1 == 3) == (t2 == 3); }

/* positions: insert one (empty, or a copy of another: linked = the same patterns, else copies of them) before
 * pos; delete one; move one. The song's repeat position follows the positions it pointed at. false: no room
 * (256 positions), the last position (a song keeps one), or out of the song. */
bool arr_insert_pos(MymSong *s, int pos);
bool arr_copy_pos(MymSong *s, int from, int to, bool linked);
bool arr_delete_pos(MymSong *s, int pos);
bool arr_move_pos(MymSong *s, int from, int to);

/* clips: put track t1's clip at pos1 in track t2 at pos2 (copy keeps the original, linked shares its pattern);
 * a move leaves a gap behind. Positions past the end grow the song (with gaps). false if the tracks don't take
 * the same kind of clip or there's no free pattern for a copy. */
bool arr_place(MymSong *s, int t1, int pos1, int t2, int pos2, bool copy, bool linked);
void arr_clear(MymSong *s, int t, int pos);                  /* a gap */
bool arr_set_new(MymSong *s, int t, int pos);                /* a new empty pattern there */
/* give the clip its own copy of its pattern if anything else plays it; false if there's no free pattern */
bool arr_make_unique(MymSong *s, int t, int pos);
/* transpose the clip's notes (only this clip: made unique first; or every copy); returns the notes changed,
 * -1 if there's no free pattern for a copy */
int arr_transpose(MymSong *s, int t, int pos, int semitones, bool every);
void arr_set_loop(MymSong *s, int pos);                      /* where the song repeats from */

#endif
