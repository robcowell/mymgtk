/* The MFP's timers: underflow rates (2457600 / prescale / data), pending and masking, vectors, end of interrupt. */
#include <stdio.h>

#include "engine/mfp.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* count timer A interrupts in a second, taking each as the CPU would */
static int count_a(Mfp *m)
{
    int n = 0;
    for (uint64_t c = 0; c <= CPU_CLOCK; c += 32) {
        mfp_advance(m, c);
        int v = mfp_irq_vector(m);
        if (v >= 0) { mfp_acknowledge(m, v); n++; m->isra = 0; }
    }
    return n;
}

int main(void)
{
    Mfp m;
    mfp_init(&m);
    /* timer A, /4, data 96: 2457600 / 4 / 96 = 6400 Hz */
    mfp_write(&m, 0xFFFA07, 0x20);          /* IERA: timer A */
    mfp_write(&m, 0xFFFA13, 0x20);          /* IMRA */
    mfp_write(&m, 0xFFFA1F, 96);
    mfp_write(&m, 0xFFFA19, 1);
    int n = count_a(&m);
    CHECK(n >= 6399 && n <= 6401, "timer A gives %d interrupts a second, want 6400", n);
    /* its vector: VR $48 -> base $40 + channel 13 = $4D (the $134 vector) */
    Mfp m2;
    mfp_init(&m2);
    mfp_write(&m2, 0xFFFA07, 0x20); mfp_write(&m2, 0xFFFA13, 0x20);
    mfp_write(&m2, 0xFFFA1F, 10); mfp_write(&m2, 0xFFFA19, 1);
    mfp_advance(&m2, 200);
    int v = mfp_irq_vector(&m2);
    CHECK(v == 0x4D, "timer A's vector %02X, want 4D ($134 / 4)", v);
    /* software end of interrupt: in service until the handler clears ISRA */
    mfp_acknowledge(&m2, v);
    CHECK(m2.isra == 0x20, "in service after acknowledging (ISRA %02X)", m2.isra);
    mfp_advance(&m2, 400);
    CHECK(mfp_irq_vector(&m2) < 0, "not again while in service");
    mfp_write(&m2, 0xFFFA0F, (uint8_t)~0x20);
    CHECK(mfp_irq_vector(&m2) == 0x4D, "again once the handler ends it");
    /* automatic end of interrupt (VR bit 3 clear, as the replayer sets it): not held in service */
    mfp_write(&m2, 0xFFFA17, 0x40);
    mfp_acknowledge(&m2, 0x4D);
    CHECK(m2.isra == 0, "automatic end of interrupt");
    /* masked: pending, but no interrupt */
    Mfp m3;
    mfp_init(&m3);
    mfp_write(&m3, 0xFFFA09, 0x10);         /* IERB: timer D */
    mfp_write(&m3, 0xFFFA25, 5);
    mfp_write(&m3, 0xFFFA1D, 0x01);
    mfp_advance(&m3, 1000);
    CHECK(m3.iprb & 0x10, "timer D pending");
    CHECK(mfp_irq_vector(&m3) < 0, "but masked");
    mfp_write(&m3, 0xFFFA15, 0x10);
    CHECK(mfp_irq_vector(&m3) == 0x44, "timer D's vector 44 ($110 / 4)");
    /* next event: timer D /4 data 5 = 20 MFP cycles = 65.1 CPU cycles after the last */
    uint64_t ne = mfp_next_event(&m3);
    CHECK(ne > 1000 && ne <= 1000 + 66, "next timer D underflow at cycle %llu", (unsigned long long)ne);
    printf(fails ? "%d failed\n" : "mfp: all passed\n", fails);
    return fails != 0;
}
