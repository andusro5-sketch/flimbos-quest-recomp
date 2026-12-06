/* C interface to reSID (C++). The port feeds it the SID register writes the game makes,
 * with their CPU cycle timestamps, and pulls 16-bit mono samples. */
#ifndef FLIMBO_RESID_SHIM_H
#define FLIMBO_RESID_SHIM_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct ResidShim ResidShim;

/* model: 6581 or 8580. Flimbo's Quest was composed for the 6581 (original C64). */
ResidShim *resid_create(double cpu_hz, int sample_rate, int model);
void resid_destroy(ResidShim *s);
void resid_write(ResidShim *s, uint8_t reg, uint8_t val);
/* Run the SID for `cycles` CPU cycles; writes up to `max` samples, returns samples written. */
int  resid_clock(ResidShim *s, int cycles, int16_t *out, int max);

#ifdef __cplusplus
}
#endif
#endif
