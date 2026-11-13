/* mymgtk's colours: a dark navy screen after maxYMiser's blue one, shared by the custom-drawn views (the channels,
 * the song list, the sequence editor) and, as CSS, by the rest of the window (main.c). */
#ifndef MYM_PALETTE_H
#define MYM_PALETTE_H

#include <cairo.h>

typedef struct { double r, g, b; } Rgb;
#define HEX(h) {((h) >> 16 & 255) / 255.0, ((h) >> 8 & 255) / 255.0, ((h) & 255) / 255.0}

static const Rgb C_BG = HEX(0x111827), C_BEAT = HEX(0x172036), C_BAR = HEX(0x1E2B47), C_GUTTER = HEX(0x0C1220),
                 C_SEP = HEX(0x2B3A5C), C_HEAD = HEX(0x22314F), C_HEAD_MUTED = HEX(0x4A2232),
                 C_ROWNUM = HEX(0x5C6B8C), C_ROWNUM_BEAT = HEX(0xB8C8E8), C_CURSOR_ROW = HEX(0x3D6FB8),
                 C_RECORD_ROW = HEX(0xA8423A), C_PLAY_ROW = HEX(0xE8A33D), C_BLOCK = HEX(0xC9A227),
                 C_WHITE = HEX(0xFFFFFF);
/* text colours, as Pango markup */
#define F_NOTE "#EAF2FF"
#define F_OFF "#FF7A7A"
#define F_INST "#8FE36A"
#define F_VOL "#FFC562"
#define F_FX "#FF8AD8"
#define F_FXV "#C7A8FF"
#define F_DIM "#3A4766"
#define F_TEXT "#CFE0FF"
#define F_FAINT "#5C6B8C"

static inline void palette_fill(cairo_t *cr, Rgb c, double a, double x, double y, double w, double h)
{
    cairo_set_source_rgba(cr, c.r, c.g, c.b, a);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill(cr);
}

#endif
