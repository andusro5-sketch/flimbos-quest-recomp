#include "checkpoint.h"
#include "c64/machine.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define MAGIC "FLIMBOC1"

static Machine snap;
static CheckpointInfo cur;

void checkpoint_take(int level, long run_frames, long level_start, int cheated) {
    snap = M;
    cur.have = 1; cur.level = level; cur.run_frames = run_frames; cur.level_start = level_start; cur.cheated = cheated;
}
void checkpoint_forget(void) { cur.have = 0; }
const CheckpointInfo *checkpoint_current(void) { return &cur; }

typedef struct { char magic[8]; unsigned size; int level; long long run_frames, level_start; int cheated; } Header;

int checkpoint_write(const char *path) {
    if (!cur.have) return -1;
    char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb"); if (!f) return -1;
    Header h; memset(&h, 0, sizeof h); memcpy(h.magic, MAGIC, 8);
    h.size = (unsigned)sizeof snap; h.level = cur.level; h.run_frames = cur.run_frames; h.level_start = cur.level_start; h.cheated = cur.cheated;
    int ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(&snap, sizeof snap, 1, f) == 1;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { remove(tmp); return -1; }
    remove(path);                       /* Windows will not rename over a file */
    return rename(tmp, path) ? -1 : 0;
}

static int read_header(FILE *f, Header *h) {
    return fread(h, sizeof *h, 1, f) == 1 && !memcmp(h->magic, MAGIC, 8) && h->size == sizeof snap
        && h->level >= 0 && h->level < 7;
}

int checkpoint_peek(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return -1;
    Header h; int lv = read_header(f, &h) ? h.level : -1;
    fclose(f);
    return lv;
}

int checkpoint_restore(const char *path, CheckpointInfo *out) {
    FILE *f = fopen(path, "rb"); if (!f) return -1;
    Header h; static Machine tmp;
    int ok = read_header(f, &h) && fread(&tmp, sizeof tmp, 1, f) == 1;
    fclose(f);
    if (!ok) return -1;
    M = tmp; snap = tmp;
    cur.have = 1; cur.level = h.level; cur.run_frames = (long)h.run_frames; cur.level_start = (long)h.level_start; cur.cheated = h.cheated;
    if (out) *out = cur;
    return 0;
}

void checkpoint_delete(const char *path) { remove(path); }
