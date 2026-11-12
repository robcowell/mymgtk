/* maxYMiser's files (docs/re/formats.md). Loading so far: .MYS, .MYV (M1 layout) and maxYMiser SNDH files,
 * unpacked (ICE comes with milestone 2). */
#ifndef MYM_FORMAT_H
#define MYM_FORMAT_H

#include <stddef.h>
#include <stdint.h>

#include "model.h"

/* each returns NULL on success, or why it couldn't (a sentence) */
const char *mym_load_mys(MymSong *s, const uint8_t *data, size_t len);
const char *mym_load_myv(MymSong *s, const uint8_t *data, size_t len);
const char *mym_load_sndh(MymSong *s, const uint8_t *data, size_t len);
const char *mym_load_file(MymSong *s, const char *path);   /* by contents: SNDH, .MYS or .MYV */

#endif
