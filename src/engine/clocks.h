/* The STe's clocks (PAL), as Hatari has them: the CPU at 32.084988 MHz / 4; the YM2149 and the DMA sound on
 * the separate 8.010613 MHz oscillator (SCLK): the YM at SCLK / 4, its counters at 1/8 of that; the MFP's
 * timers on their own 2.4576 MHz crystal. Time in the engine is counted in CPU cycles. */
#ifndef MYM_CLOCKS_H
#define MYM_CLOCKS_H

#define CPU_CLOCK 8021247u
#define SCLK 8010613u
#define YM_FREQ (SCLK / 4)                  /* 2002653 Hz */
#define YM_COUNTER (YM_FREQ / 8)            /* 250331 Hz: the YM's counters */
#define MFP_CLOCK 2457600u

#endif
