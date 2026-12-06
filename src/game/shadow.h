/* Shadow verification of ported routines.
 * When enabled, each call of a ported routine runs the ORIGINAL 6502 code from the same machine state,
 * then the native version, and compares the full machine (RAM, registers, VIC, SID, colour RAM, CIA).
 * The original result is kept, so a run continues correctly even if a mismatch is found. */
#ifndef FLIMBO_SHADOW_H
#define FLIMBO_SHADOW_H
#include "../c64/machine.h"
typedef int (*NativeRoutine)(void);     /* does the routine's work (not the RTS); returns its 6502 cycle cost */
#define NATIVE_DECLINE (-1)             /* returned BEFORE changing anything: the 6502 code runs instead */
void shadow_register(u16 addr, NativeRoutine fn, const char *name);
void shadow_enable(int on);             /* off = native only (normal play) */
long shadow_mismatches(void);
void shadow_report(void);
#endif
