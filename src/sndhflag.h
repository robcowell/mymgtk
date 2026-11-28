/* Export SNDH for Demos (mymgtk's own; maxYMiser writes no FLAG tag): a maxYMiser SNDH with an SNDH FLAG tag
 * saying what the tune drives, for demo tools (docs/re/formats.md 6.6). The tag goes in the zero padding after
 * the title (or the artist), so no byte of code or data moves. Saving (format.c) never writes it. No GTK. */
#ifndef MYM_SNDHFLAG_H
#define MYM_SNDHFLAG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "format.h"

#define MYM_SNDH_FLAGS_MAX 8          /* "abdely" and its NUL, with room */

/* the FLAG letters for the song, in alphabetical order (as the SNDH archive writes them, e.g. "abdy"):
 * a/b/d the MFP timers its effects can use (state $24 and every Y effect in the patterns the song list plays),
 * e STe DMA sound (DMA mode 1-3), l the LMC1992 (a U effect), y the YM (always) */
void mym_sndh_flags(const MymSong *s, char out[MYM_SNDH_FLAGS_MAX]);

/* writes "FLAG~<flags>\0" into the padding after the TITL (else the COMM) text of the SNDH in d; NULL, or why
 * not (no room, already tagged, not an SNDH) */
const char *mym_sndh_insert_flag(uint8_t *d, size_t len, const char *flags);

/* mym_save_sndh into out (empty), then the FLAG tag with mym_sndh_flags(); NULL, or why not (out stays empty) */
const char *mym_save_sndh_demo(const MymSong *s, const uint8_t *code, size_t codelen, bool trailer,
                               unsigned seconds, Buf *out);

#endif
