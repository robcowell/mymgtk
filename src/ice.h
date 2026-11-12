/* Pack-Ice ("ICE!"), which maxYMiser uses to pack its files (its packer is sub_35b5c in the editor). */
#ifndef MYM_ICE_H
#define MYM_ICE_H

#include <stddef.h>
#include <stdint.h>

/* the unpacked data (malloc'd), or NULL if it isn't valid ICE */
uint8_t *ice_depack(const uint8_t *in, size_t len, size_t *outlen);

/* packed as maxYMiser's editor packs (sub_35b5c: Pack-Ice, ripped by Grazey/PHF), malloc'd; *outlen set */
uint8_t *ice_pack(const uint8_t *in, size_t len, size_t *outlen);

#endif
