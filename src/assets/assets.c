/* Asset extraction: runs the release's own decrunchers on the user's D64 using the 6502 core.
 * Only the original game's memory image and level data are kept; the crack's menus, intros and
 * trainer code are never executed (see NOTES.md for the chain). */
#include "assets.h"
#include "../c64/machine.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* ---------------- D64 ---------------- */
static const int spt[41] = {0,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,21,19,19,19,19,19,19,19,18,18,18,18,18,18,17,17,17,17,17,17,17,17,17,17};
static long sec_off(int t, int s) { long o = 0; for (int i = 1; i < t; i++) o += spt[i]; return (o + s) * 256; }

typedef struct { char name[17]; uint8_t *data; int len; } D64File;

static int d64_files(const uint8_t *img, long size, D64File *out, int max) {
    int n = 0, t = 18, s = 1, guard = 0;
    while (t && guard++ < 40) {
        if (t > 40 || sec_off(t, s) + 256 > size) break;
        const uint8_t *b = img + sec_off(t, s);
        for (int i = 0; i < 8 && n < max; i++) {
            const uint8_t *e = b + i * 32;
            if ((e[2] & 7) != 2) continue;               /* PRG only */
            D64File *f = &out[n];
            int k; for (k = 0; k < 16 && e[5 + k] != 0xA0; k++) f->name[k] = (char)e[5 + k];
            f->name[k] = 0;
            f->data = malloc(65536 * 2); f->len = 0;
            int ft = e[3], fs = e[4], g = 0;
            while (ft && g++ < 800 && ft <= 40 && sec_off(ft, fs) + 256 <= size) {
                const uint8_t *d = img + sec_off(ft, fs);
                int len = d[0] ? 254 : d[1] - 1;
                if (f->len + len > 65536 * 2) break;
                memcpy(f->data + f->len, d + 2, len); f->len += len;
                ft = d[0]; fs = d[1];
            }
            n++;
        }
        t = b[0]; s = b[1];
    }
    return n;
}

/* ---------------- run helpers ---------------- */
static long run_until(u16 stop, int need_low_visit, long limit) {
    int low = 0; long n = 0;
    while (n < limit) {
        if (M.pc == stop && (!need_low_visit || low)) return n;
        if (M.pc < 0x400) low = 1;
        int c = cpu_step(); if (c < 0) return -1;
        n++;
    }
    return -1;
}

/* serial-bus stream used by the release's level loader */
static const uint8_t *stream; static int stream_len, stream_pos;
static int h_rts(void) { machine_rts(); return 6; }
static int h_open(void) { stream_pos = 0; M.ram[0x90] = 0; machine_rts(); return 6; }
static int h_acptr(void) {
    M.a = stream_pos < stream_len ? stream[stream_pos] : 0; stream_pos++;
    if (stream_pos >= stream_len) M.ram[0x90] |= 0x40;
    M.fc = 0; machine_rts(); return 6;
}

int assets_extract_d64(const char *path, GameAssets *A, char *err, int errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "cannot open %s", path); return 1; }
    static uint8_t img[200000]; long size = (long)fread(img, 1, sizeof img, f); fclose(f);
    if (size < 174848) { snprintf(err, errlen, "%s is not a D64 image", path); return 1; }
    D64File files[144]; int nf = d64_files(img, size, files, 144);
    D64File *mainf = NULL, *lv[8] = {0};
    for (int i = 0; i < nf; i++) {
        if (!strncmp(files[i].name, "FLIMBO'S QUEST", 14) && files[i].len > 30000) mainf = &files[i];
        if (files[i].name[0] >= '1' && files[i].name[0] <= '8' && files[i].name[1] == '.' && strstr(files[i].name, "FLIMBO"))
            lv[files[i].name[0] - '1'] = &files[i];
    }
    if (!mainf) { snprintf(err, errlen, "main program FLIMBO'S QUEST not found on disk"); return 1; }
    for (int i = 0; i < 8; i++) if (!lv[i]) { snprintf(err, errlen, "level file %d missing", i + 1); return 1; }

    /* 1) outer crunchers: BASIC SYS 2061 -> $0810 -> trainer menu entry $0C00 (menu not run) */
    machine_reset(); memset(machine_hooks, 0, sizeof(NativeHook) * 65536);
    int la = mainf->data[0] | (mainf->data[1] << 8);
    memcpy(M.ram + la, mainf->data + 2, mainf->len - 2);
    M.pc = 2061;
    if (run_until(0x0810, 1, 50000000) < 0) { snprintf(err, errlen, "stage 1 decrunch failed"); return 1; }
    if (run_until(0x0C00, 1, 50000000) < 0) { snprintf(err, errlen, "stage 1b decrunch failed"); return 1; }
    /* 2) skip the trainer menu: do what its 'start' does (move $3001.. to $0801), then SYS 2064 */
    memmove(M.ram + 0x0801, M.ram + 0x3001, 0x10000 - 0x3001);
    M.pc = 0x0810;
    if (run_until(0xC000, 1, 50000000) < 0) { snprintf(err, errlen, "stage 2 decrunch failed"); return 1; }
    /* 3) skip the intro: apply only its exit restore ($C900 page -> $C000), then the game decruncher */
    memcpy(M.ram + 0xC000, M.ram + 0xC900, 256);
    M.ram[1] = 0x37; M.sp = 0xF6; M.fi = 1; M.pc = 0x0801;
    if (run_until(0x7800, 0, 50000000) < 0) { snprintf(err, errlen, "game decrunch failed"); return 1; }
    memcpy(A->boot, M.ram, 65536);

    /* 4) levels: run the release's stream decruncher ($76A7) per file against the boot image.
     * Run twice, the second time with the overlay regions inverted: bytes that come out the same
     * both times were written by the level file (mask = 1). */
    static u8 res[2][65536];
    for (int n = 0; n < 8; n++) {
        for (int pass = 0; pass < 2; pass++) {
            machine_reset();
            memset(machine_hooks, 0, sizeof(NativeHook) * 65536);
            static const u16 rts_only[] = {0xFFBA, 0xFFBD, 0xED09, 0xEDC7, 0xEDEF, 0xF642, 0xED0C, 0xEDB9, 0xEDFE, 0};
            for (int k = 0; rts_only[k]; k++) machine_set_hook(rts_only[k], h_rts);
            machine_set_hook(0xF3D5, h_open); machine_set_hook(0xEE13, h_acptr);
            memcpy(M.ram, A->boot, 65536);
            if (pass) for (int i = OVL_A_LO; i < 0x10000; i++) M.ram[i] ^= 0xFF;
            M.ram[1] = 0x35; M.ram[0x778E] = (u8)('1' + n);
            stream = lv[n]->data; stream_len = lv[n]->len;
            M.sp = 0xF0; cpu_push(0xFF); cpu_push(0xFE); M.pc = 0x76A7;
            long steps = 0;
            while (M.pc != 0xFFFF) {
                if (cpu_step() < 0 || ++steps > 40000000) { snprintf(err, errlen, "level %d decrunch failed", n + 1); return 1; }
            }
            memcpy(res[pass], M.ram, 65536);
        }
        LevelOverlay *L = &A->level[n];
        for (int i = 0; i < OVL_A_LEN + OVL_B_LEN; i++) {
            int a = i < OVL_A_LEN ? OVL_A_LO + i : OVL_B_LO + (i - OVL_A_LEN);
            L->mask[i] = res[0][a] == res[1][a];
            L->data[i] = L->mask[i] ? res[0][a] : 0;
        }
    }
    for (int i = 0; i < nf; i++) free(files[i].data);
    memset(machine_hooks, 0, sizeof(NativeHook) * 65536);
    return 0;
}

void level_apply(const GameAssets *A, int n, uint8_t *ram) {
    const LevelOverlay *L = &A->level[n];
    for (int i = 0; i < OVL_A_LEN + OVL_B_LEN; i++) {
        if (!L->mask[i]) continue;
        int a = i < OVL_A_LEN ? OVL_A_LO + i : OVL_B_LO + (i - OVL_A_LEN);
        ram[a] = L->data[i];
    }
}

static const char MAGIC[8] = {'F','L','I','M','B','O','A','1'};
int assets_save(const char *path, const GameAssets *a) {
    FILE *f = fopen(path, "wb"); if (!f) return 1;
    fwrite(MAGIC, 1, 8, f); fwrite(a, sizeof *a, 1, f); fclose(f); return 0;
}
int assets_load(const char *path, GameAssets *a) {
    FILE *f = fopen(path, "rb"); if (!f) return 1;
    char m[8]; int ok = fread(m, 1, 8, f) == 8 && !memcmp(m, MAGIC, 8) && fread(a, sizeof *a, 1, f) == 1;
    fclose(f); return ok ? 0 : 2;
}
uint32_t assets_fingerprint(const GameAssets *a) {
    uint32_t h = 2166136261u; const uint8_t *p = (const uint8_t *)a;
    for (size_t i = 0; i < sizeof *a; i++) { h ^= p[i]; h *= 16777619u; }
    return h;
}
