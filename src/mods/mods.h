/* Custom levels: files saved by the original Flimbo's Quest level editor (Laurens van der Donk, 1989-90,
 * github.com/lvanderdonk/FlimboLevelEditor), put in a folder under "mods". Each one replaces part of a
 * level when the game loads it; the rest (enemies, items, rules) stays the original's. */
#pragma once
#include <stdint.h>

#define MOD_LEVELS 7

typedef struct {
    uint8_t has_lv, has_ch, has_co;
    uint8_t lv[9408];     /* map 400x18 ($A250), parallax 220x10 ($9990), 6 colours ($A228), parallax tile range ($A22E) */
    uint8_t ch[2048];     /* the 256 tiles; the level file puts them at $C000 */
    uint8_t co[512];      /* 256 tile colours, then 256 walkability flags (0 or $80) */
    char from[96];        /* the mod folder it came from */
} ModLevel;

extern ModLevel mod_levels[MOD_LEVELS];

/* Read every folder under <dir> (and files directly in it), in name order; a later folder wins.
 * Returns how many levels have something replaced. Lines describing what was found go to log (may be NULL). */
int mods_scan(const char *dir, void (*log)(const char *line));
/* After the game has loaded level file 0..6 into memory: lay the mod's parts over it. Returns 1 if it did. */
int mods_apply(int file, uint8_t *ram);
/* Bytes 9406-9407 of an LV file: the tiles the game scrolls as parallax (first, end+1), if they make sense. */
int mods_parallax_range(const uint8_t *lv);
/* Load one editor file (with or without its 2-byte C64 load address) into dst; 0 if the size is wrong. */
int mods_read_part(const char *path, uint8_t *dst, int size);
