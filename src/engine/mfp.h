/* The MC68901 MFP's timers A, B and D as the ST has them (2.4576 MHz, prescalers 4..200), with the interrupt
 * registers the replayer uses (IER, IPR, ISR, IMR, VR). Time is counted in CPU cycles (8 MHz). Timer C (the
 * 200 Hz system tick) isn't run: the engine calls the replayer at the song's rate itself. */
#ifndef MYM_MFP_H
#define MYM_MFP_H

#include <stdint.h>

#include "clocks.h"

typedef struct {
    uint8_t ctrl, data, count;
    uint64_t next;          /* the CPU cycle of its next underflow (0: stopped), in 1/MFP_CLOCK-of-a-cycle units */
} MfpTimer;

typedef struct {
    uint8_t iera, ierb, ipra, iprb, isra, isrb, imra, imrb, vr;
    MfpTimer t[3];          /* A, B, D */
    uint64_t now;           /* in units of 1 / (CPU_CLOCK * MFP_CLOCK) s: cpu cycles * MFP_CLOCK */
} Mfp;

void mfp_init(Mfp *m);
void mfp_advance(Mfp *m, uint64_t cpu_cycle);            /* run the timers up to this CPU cycle */
uint64_t mfp_next_event(const Mfp *m);                   /* the CPU cycle of the next underflow (UINT64_MAX: none) */
uint8_t mfp_read(Mfp *m, uint32_t addr);
void mfp_write(Mfp *m, uint32_t addr, uint8_t v);
int mfp_irq_vector(Mfp *m);      /* a pending, unmasked interrupt's vector (-1: none) */
void mfp_acknowledge(Mfp *m, int vector);   /* the CPU takes it */
void mfp_request(Mfp *m, int channel);      /* an interrupt from outside the timers (timer C, the engine's tick: 5) */

#endif
