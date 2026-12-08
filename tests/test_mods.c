/* the mods folder: names, sizes, order, and what lands where in memory */
#include "mods/mods.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#endif

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void put(const char *path, int size, int header, uint8_t fill) {
    FILE *f = fopen(path, "wb");
    if (header) { fputc(0x00, f); fputc(0x20, f); }
    for (int i = 0; i < size; i++) fputc((i == 0) ? fill : (uint8_t)(fill + i), f);
    fclose(f);
}

int main(void) {
    const char *root = "mods_test_folder";
    char a[512], b[512], p[600];
    mkdir(root, 0755);
    snprintf(a, sizeof a, "%s/A first", root); mkdir(a, 0755);
    snprintf(b, sizeof b, "%s/B second", root); mkdir(b, 0755);
    snprintf(p, sizeof p, "%s/level3.lv", a); put(p, 9408, 1, 1);         /* with the C64 load address */
    snprintf(p, sizeof p, "%s/LEVEL3.CH.prg", a); put(p, 2048, 0, 2);     /* without; upper case; .prg */
    snprintf(p, sizeof p, "%s/level3.co", a); put(p, 512, 1, 0);
    snprintf(p, sizeof p, "%s/level3.ch", b); put(p, 2048, 1, 9);         /* a later folder wins */
    snprintf(p, sizeof p, "%s/level5.lv", b); put(p, 1000, 0, 3);         /* wrong size: skipped */
    snprintf(p, sizeof p, "%s/level8.lv", b); put(p, 9408, 0, 3);         /* no level 8 */
    snprintf(p, sizeof p, "%s/notes.txt", b); put(p, 10, 0, 'x');

    CHECK(mods_scan(root, NULL) == 1);
    CHECK(mod_levels[2].has_lv && mod_levels[2].has_ch && mod_levels[2].has_co);
    CHECK(!mod_levels[4].has_lv);
    CHECK(mod_levels[2].ch[0] == 9);                         /* from "B second" */

    static uint8_t ram[65536];
    memset(ram, 0x55, sizeof ram);
    CHECK(!mods_apply(0, ram) && ram[0xA250] == 0x55);       /* level 1 has no mod */
    /* walkable for even tiles, not for odd ones */
    for (int i = 0; i < 256; i++) { mod_levels[2].co[i] = (uint8_t)(i & 15); mod_levels[2].co[256 + i] = (i & 1) ? 0 : 0x80; }
    CHECK(mods_apply(2, ram));
    CHECK(ram[0xA250] == mod_levels[2].lv[0] && ram[0xA250 + 7199] == mod_levels[2].lv[7199]);
    CHECK(ram[0xA250 + 7200] == 0x55);                       /* nothing past the map */
    CHECK(ram[0x9990] == mod_levels[2].lv[7200] && ram[0x9990 + 2199] == mod_levels[2].lv[9399]);
    CHECK(ram[0xA228] == mod_levels[2].lv[9400] && ram[0xA22D] == mod_levels[2].lv[9405] && ram[0xA22E] == 0x55);
    CHECK(ram[0xC000] == 9 && ram[0xC7FF] == mod_levels[2].ch[2047]);
    CHECK(ram[0x9200] == 0x00 && ram[0x9201] == 0x81 && ram[0x920F] == 0x8F);
    /* the parallax range: only a level with its own tiles, and only a sensible range */
    CHECK(ram[0xA22E] == 0x55);                              /* the test file holds 191, 192 there: too narrow */
    mod_levels[2].lv[9406] = 100; mod_levels[2].lv[9407] = 196; memset(ram, 0x55, sizeof ram);
    mods_apply(2, ram); CHECK(ram[0xA22E] == 100 && ram[0xA22F] == 196);
    mod_levels[2].lv[9406] = 9; mod_levels[2].lv[9407] = 0; memset(ram, 0x55, sizeof ram);   /* as the editor leaves it */
    mods_apply(2, ram); CHECK(ram[0xA22E] == 0x55);
    mod_levels[2].lv[9406] = 100; mod_levels[2].lv[9407] = 196; mod_levels[2].has_ch = 0; memset(ram, 0x55, sizeof ram);
    mods_apply(2, ram); CHECK(ram[0xA22E] == 0x55);
    printf("%d failures\n", fails);
    return fails != 0;
}
