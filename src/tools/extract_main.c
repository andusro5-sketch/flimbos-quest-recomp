/* flimbo-extract: build flimbo_assets.bin from your own copy of the game (D64). */
#include <stdio.h>
#include "../assets/assets.h"
static GameAssets A;
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s FLIMBOQS.D64 [flimbo_assets.bin]\n", argv[0]); return 1; }
    char err[256];
    if (assets_extract_d64(argv[1], &A, err, sizeof err)) { fprintf(stderr, "error: %s\n", err); return 1; }
    const char *out = argc > 2 ? argv[2] : "flimbo_assets.bin";
    if (assets_save(out, &A)) { fprintf(stderr, "cannot write %s\n", out); return 1; }
    unsigned fp = assets_fingerprint(&A);
    printf("wrote %s (fingerprint %08x)%s\n", out, fp,
           ASSETS_KNOWN_GOOD == 0 ? "" : fp == ASSETS_KNOWN_GOOD ? " - matches known-good release" : " - WARNING: differs from the tested release");
    return 0;
}
