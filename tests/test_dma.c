/* STe DMA sound: frames play at their rate, loop or stop; the microwire shifts out and sets the LMC1992. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "engine/dmasound.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void set_frame(DmaSound *d, uint32_t s, uint32_t e)
{
    dma_write(d, 0xFF8903, (uint8_t)(s >> 16), 0); dma_write(d, 0xFF8905, (uint8_t)(s >> 8), 0); dma_write(d, 0xFF8907, (uint8_t)s, 0);
    dma_write(d, 0xFF890F, (uint8_t)(e >> 16), 0); dma_write(d, 0xFF8911, (uint8_t)(e >> 8), 0); dma_write(d, 0xFF8913, (uint8_t)e, 0);
}

static uint8_t ram[0x20000];
static int16_t ym[50066];
static float out[2 * 50066];

static void run(DmaSound *d, int n) { dma_mix(d, ram, sizeof ram, ym, out, n); }

int main(void)
{
    for (int i = 0; i < 25034; i++) ram[0x10000 + i] = (uint8_t)(int8_t)(i & 1 ? 100 : -100);
    DmaSound d;
    dma_init(&d, 50066);
    set_frame(&d, 0x10000, 0x10000 + 25034);
    dma_write(&d, 0xFF8921, 0x82, 0);       /* mono, 25033 Hz */
    dma_write(&d, 0xFF8901, 1, 0);          /* play once */
    run(&d, 50066 / 2);
    CHECK(d.ctrl & 1, "still playing after half a second");
    uint32_t pos = d.fcount - 0x10000;
    CHECK(pos > 12400 && pos < 12600, "half a second in: %u bytes", pos);
    float peak = 0;
    for (int i = 0; i < 2 * 1000; i++) peak = fmaxf(peak, fabsf(out[i]));
    CHECK(peak > 0.2f && peak < 0.6f, "a full-scale sample peaks at %.2f (DMA at 3/8 of the YM)", peak);
    run(&d, 50066);
    CHECK(!(d.ctrl & 1), "stopped at the end of a one-shot frame");
    dma_write(&d, 0xFF8901, 3, 0);
    for (int k = 0; k < 4; k++) run(&d, 50066 / 2);
    CHECK(d.ctrl & 1, "a looping frame keeps playing");
    /* the microwire: master volume -20 dB (10 011 011110 = master 30), 16 bits in 16 us */
    uint16_t cmd = (uint16_t)(2 << 9 | 3 << 6 | 30);
    dma_write(&d, 0xFF8924, 0x07, 100); dma_write(&d, 0xFF8925, 0xFF, 100);
    dma_write(&d, 0xFF8922, (uint8_t)(cmd >> 8), 100); dma_write(&d, 0xFF8923, (uint8_t)cmd, 100);
    CHECK(dma_read(&d, 0xFF8925, 100) == 0xFF && dma_read(&d, 0xFF8924, 100) == 0x07, "the mask as written at the start");
    CHECK(dma_read(&d, 0xFF8924, 100 + 3 * 8) != 0x07, "the mask moves while sending");
    CHECK(d.master == 65535, "the LMC1992 has the command only when it's all sent");
    dma_advance(&d, 100 + 16 * 8);
    CHECK(d.master == 6554, "master -20 dB (%u) after 16 us", d.master);
    CHECK(dma_read(&d, 0xFF8924, 200) == 0x07 && dma_read(&d, 0xFF8925, 200) == 0xFF, "the mask is back when it's done");
    CHECK(fabsf(d.gain_l - 0.2f) < 0.01f, "-20 dB is a gain of %.3f (x2 at 0 dB)", d.gain_l);
    printf(fails ? "%d failed\n" : "dma sound: all passed\n", fails);
    return fails != 0;
}
