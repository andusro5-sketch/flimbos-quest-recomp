#ifndef FLIMBO_ASSETS_H
#define FLIMBO_ASSETS_H
#include <stdint.h>

/* Overlay regions written by each level file. */
#define OVL_A_LO 0x9080
#define OVL_A_HI 0xC000
#define OVL_B_LO 0xCA00
#define OVL_B_HI 0x10000
#define OVL_A_LEN (OVL_A_HI - OVL_A_LO)
#define OVL_B_LEN (OVL_B_HI - OVL_B_LO)

typedef struct {
    uint8_t data[OVL_A_LEN + OVL_B_LEN];
    uint8_t mask[OVL_A_LEN + OVL_B_LEN];   /* 1 = byte written by the level file */
} LevelOverlay;

typedef struct {
    uint8_t boot[65536];       /* RAM at the freezer-restore entry ($7800) */
    LevelOverlay level[8];     /* files 1..8 (8 = ending sequence) */
} GameAssets;

/* Extract from a D64 image. Returns 0 on success, else writes a message to err. */
int assets_extract_d64(const char *d64_path, GameAssets *out, char *err, int errlen);
int assets_save(const char *path, const GameAssets *a);
int assets_load(const char *path, GameAssets *a);
uint32_t assets_fingerprint(const GameAssets *a);   /* FNV-1a over everything */
void level_apply(const GameAssets *a, int file_index /*0..7*/, uint8_t *ram);

/* Fingerprint of the known-good extraction (FLIMBOQS.D64, Sharks/I&A release). */
#define ASSETS_KNOWN_GOOD 0xad50d066u   /* FLIMBOQS.D64 (see README) */
#endif
