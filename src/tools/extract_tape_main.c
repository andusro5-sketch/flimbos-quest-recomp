/* flimbo-extract-tape: build flimbo_tape.bin from your own original cassette (two .tap images). */
#include <stdio.h>
#include <stdlib.h>
#include "../assets/tape.h"
static void progress(const char *what, int pct) { fprintf(stderr, "\r%-16s %3d%%", what, pct); if (pct >= 100) fputc('\n', stderr); }
int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s side_a.tap side_b.tap [flimbo_tape.bin]\n", argv[0]); return 1; }
    TapeAssets *A = calloc(1, sizeof *A); char err[256];
    if (tape_extract(argv[1], argv[2], A, progress, err, sizeof err)) { fprintf(stderr, "\nerror: %s\n", err); return 1; }
    const char *out = argc > 3 ? argv[3] : "flimbo_tape.bin";
    if (tape_assets_save(out, A)) { fprintf(stderr, "cannot write %s\n", out); return 1; }
    printf("wrote %s (fingerprint %08x)\n", out, tape_assets_fingerprint(A));
    for (int f = 0; f < 8; f++) printf("  file %d: %u bytes written by the loader\n", f, A->level[f].n);
    return 0;
}
