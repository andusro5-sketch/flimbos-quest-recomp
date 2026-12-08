#include "mods.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

ModLevel mod_levels[MOD_LEVELS];

int mods_read_part(const char *path, uint8_t *dst, int size) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    static uint8_t buf[16384];
    size_t n = fread(buf, 1, sizeof buf, f); fclose(f);
    if ((int)n == size) { memcpy(dst, buf, size); return 1; }
    if ((int)n == size + 2) { memcpy(dst, buf + 2, size); return 1; }   /* as saved on the C64: load address first */
    return 0;
}

/* "level3.lv" / "LEVEL3.CH" / "level3.co" (an extra ".prg" is allowed): which level, which part */
static int parse_name(const char *name, int *level, char *part) {
    char low[64]; int i;
    for (i = 0; name[i] && i < 63; i++) low[i] = (char)tolower((unsigned char)name[i]);
    low[i] = 0;
    char *prg = strstr(low, ".prg"); if (prg && !prg[4]) *prg = 0;
    if (strncmp(low, "level", 5) || low[5] < '1' || low[5] > '7' || low[6] != '.') return 0;
    const char *ext = low + 7;
    if (strcmp(ext, "lv") && strcmp(ext, "ch") && strcmp(ext, "co")) return 0;
    *level = low[5] - '1'; *part = ext[1] == 'v' ? 'L' : ext[1] == 'h' ? 'C' : 'O';
    return 1;
}

static void take_file(const char *folder, const char *name, const char *label, void (*log)(const char *)) {
    int lv; char part; char path[1024], line[256];
    if (!parse_name(name, &lv, &part)) return;
    snprintf(path, sizeof path, "%s/%s", folder, name);
    ModLevel *m = &mod_levels[lv]; int ok = 0;
    if (part == 'L') ok = m->has_lv = (uint8_t)mods_read_part(path, m->lv, sizeof m->lv);
    if (part == 'C') ok = m->has_ch = (uint8_t)mods_read_part(path, m->ch, sizeof m->ch);
    if (part == 'O') ok = m->has_co = (uint8_t)mods_read_part(path, m->co, sizeof m->co);
    if (ok) snprintf(m->from, sizeof m->from, "%s", label);
    if (log) { snprintf(line, sizeof line, "mods: %s/%s %s", label, name, ok ? "used" : "skipped (not the size the level editor saves)"); log(line); }
}

static int cmp(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* the names in a folder, sorted; dirs_only picks folders, else files */
static int list(const char *dir, int dirs_only, char names[][128], int max) {
    int n = 0;
#ifdef _WIN32
    char pat[1024]; snprintf(pat, sizeof pat, "%s\\*", dir);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        int isdir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (fd.cFileName[0] == '.' || isdir != dirs_only || n >= max) continue;
        snprintf(names[n++], 128, "%.127s", fd.cFileName);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir); if (!d) return 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < max) {
        if (e->d_name[0] == '.') continue;
        char p[1024]; struct stat st; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &st)) continue;
        if ((S_ISDIR(st.st_mode) ? 1 : 0) != dirs_only) continue;
        snprintf(names[n++], 128, "%.127s", e->d_name);
    }
    closedir(d);
#endif
    char *ptr[256]; for (int i = 0; i < n; i++) ptr[i] = names[i];
    qsort(ptr, n, sizeof *ptr, cmp);
    static char tmp[256][128]; for (int i = 0; i < n; i++) memcpy(tmp[i], ptr[i], 128);
    memcpy(names, tmp, (size_t)n * 128);
    return n;
}

int mods_scan(const char *dir, void (*log)(const char *line)) {
    memset(mod_levels, 0, sizeof mod_levels);
    static char files[256][128], dirs[256][128];
    int nf = list(dir, 0, files, 256);
    for (int i = 0; i < nf; i++) take_file(dir, files[i], ".", log);
    int nd = list(dir, 1, dirs, 256);
    for (int d = 0; d < nd; d++) {
        char sub[1024]; snprintf(sub, sizeof sub, "%s/%s", dir, dirs[d]);
        static char inner[256][128];
        int ni = list(sub, 0, inner, 256);
        for (int i = 0; i < ni; i++) take_file(sub, inner[i], dirs[d], log);
    }
    int count = 0;
    for (int l = 0; l < MOD_LEVELS; l++) count += mod_levels[l].has_lv || mod_levels[l].has_ch || mod_levels[l].has_co;
    return count;
}

int mods_parallax_range(const uint8_t *lv) {
    /* the editor leaves these two bytes as they were (the original levels have "09 00" there): only a sensible
     * range counts, with room for the shifted copies the game makes, and not the tiles it animates (254, 255) */
    int first = lv[9406], end = lv[9407];
    return first >= 1 && end > first + 1 && end <= 254;
}

int mods_apply(int file, uint8_t *ram) {
    if (file < 0 || file >= MOD_LEVELS) return 0;
    const ModLevel *m = &mod_levels[file];
    if (m->has_lv) {
        memcpy(ram + 0xA250, m->lv, 7200);           /* the map */
        memcpy(ram + 0x9990, m->lv + 7200, 2200);    /* the parallax background */
        memcpy(ram + 0xA228, m->lv + 9400, 6);       /* colours: upper multicolour 1, 2, background; lower 1, 2, background */
    }
    if (m->has_ch) memcpy(ram + 0xC000, m->ch, 2048);   /* the game moves it to $E000 itself, as with its own file */
    if (m->has_lv && m->has_ch && mods_parallax_range(m->lv)) {   /* its own parallax tiles: first and end+1 */
        ram[0xA22E] = m->lv[9406]; ram[0xA22F] = m->lv[9407];
    }
    if (m->has_co)
        for (int i = 0; i < 256; i++)                    /* the game keeps "can't stand here" in bit 7 */
            ram[0x9200 + i] = (uint8_t)((m->co[i] & 0x0F) | (m->co[256 + i] ? 0x00 : 0x80));
    return m->has_lv || m->has_ch || m->has_co;
}
