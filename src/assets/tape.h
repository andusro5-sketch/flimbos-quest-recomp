/* Extraction from the ORIGINAL System 3 cassette (two .tap files: Side A and Side B).
 * The tape is played on the cycle-exact core, with a scripted player answering the game's
 * tape-button prompts. Result: the machine state at the game's first level-load call ($7500),
 * and, per level file, exactly what the original loader ($7660) writes. */
#ifndef FLIMBO_TAPE_H
#define FLIMBO_TAPE_H
#include "../c64/machine.h"

#define TAPE_MAX_PATCH 40000
typedef struct {
    uint32_t n;                         /* bytes written by the loader */
    int32_t tape_pos;                   /* side B pulse index where this file's load started */
    uint16_t addr[TAPE_MAX_PATCH];
    uint8_t  val[TAPE_MAX_PATCH];
    u8 a, x, y, p;                      /* registers / flags on return */
    Cia cia1_before, cia1_after, cia2_before, cia2_after;
    u8 vic_before[64], vic_after[64];
    u8 sid_before[32], sid_after[32];
} TapeLevel;

typedef struct {
    Machine start;                      /* state at first JSR $7500 (all of side A loaded, prompts done) */
    TapeLevel level[8];                 /* side B files 0-7 (7 levels + ending) */
} TapeAssets;

typedef void (*TapeProgress)(const char *what, int percent);
int tape_is_side_a(const char *path);   /* quick check (reads only the boot header) */
int tape_extract(const char *side_a, const char *side_b, TapeAssets *out, TapeProgress cb, char *err, int errlen);
int tape_assets_save(const char *path, const TapeAssets *a);
int tape_assets_load(const char *path, TapeAssets *a);
uint32_t tape_assets_fingerprint(const TapeAssets *a);
/* the loading screen: tape_extract also keeps the machine while side A's picture is up and its music plays.
 * Run it with no tape and the loader waits for the tape forever, music and all. */
extern Machine tape_loader_snapshot; extern int tape_loader_valid;
int tape_loader_save(const char *path);
int tape_loader_load(const char *path);
/* native replacement for the cassette loader: apply level file `file` to the running machine */
void tape_level_apply(const TapeAssets *a, int file);
#endif
