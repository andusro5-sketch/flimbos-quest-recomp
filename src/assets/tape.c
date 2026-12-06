#include "tape.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- TAP ---------------- */
static uint32_t *tap_read(const char *path, long *count, char *err, int errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "cannot open %s", path); return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(n); if (fread(d, 1, n, f) != (size_t)n) { fclose(f); free(d); snprintf(err, errlen, "read error %s", path); return NULL; }
    fclose(f);
    if (n < 20 || memcmp(d, "C64-TAPE-RAW", 12)) { free(d); snprintf(err, errlen, "%s is not a C64 .tap file", path); return NULL; }
    int ver = d[12];
    uint32_t *p = malloc(sizeof(uint32_t) * (n + 1)); long np = 0;
    for (long i = 20; i < n;) {
        uint8_t b = d[i++];
        if (b) p[np++] = b * 8u;
        else if (ver >= 1 && i + 3 <= n) { p[np++] = d[i] | d[i + 1] << 8 | d[i + 2] << 16; i += 3; }
        else p[np++] = 256 * 8u;
    }
    free(d); *count = np; return p;
}

/* ---------------- standard CBM tape blocks (boot header) ---------------- */
typedef struct { long pos, end; int len; uint8_t data[256]; } CbmBlock;
static int cbm_blocks(const uint32_t *p, long n, CbmBlock *out, int max) {
    /* thresholds from the three histogram peaks of the first 50000 pulses */
    static long h[256]; memset(h, 0, sizeof h);
    long lim = n < 50000 ? n : 50000;
    for (long i = 0; i < lim; i++) { uint32_t v = p[i] / 8; if (v > 0x20 && v < 0x80) h[v]++; }
    /* short pulse = tallest peak (pilot tone); medium = tallest peak 6..40 bins above; long = same above medium */
    int pk[3] = {0, 0, 0};
    for (int v = 0x21; v < 0x80; v++) if (h[v] > h[pk[0]]) pk[0] = v;
    for (int k = 1; k < 3; k++) for (int v = pk[k - 1] + 6; v < pk[k - 1] + 40 && v < 0x80; v++) if (h[v] > h[pk[k]]) pk[k] = v;
    if (!pk[0] || h[pk[1]] < 20 || h[pk[2]] < 20) return 0;
    uint32_t sm = (pk[0] + pk[1]) * 4, ml = (pk[1] + pk[2]) * 4;
    int nb = 0;
    for (long i = 0; i + 20 < lim && nb < max;) {
        #define CLS(x) ((x) < sm ? 0 : (x) < ml ? 1 : 2)
        if (!(CLS(p[i]) == 2 && CLS(p[i + 1]) == 1)) { i++; continue; }
        CbmBlock *b = &out[nb]; b->len = 0; b->pos = i;
        long j = i;
        while (j + 20 <= lim && CLS(p[j]) == 2 && CLS(p[j + 1]) == 1 && b->len < 256) {
            int v = 0, ok = 1;
            for (int k = 0; k < 9 && ok; k++) {
                int a = CLS(p[j + 2 + 2 * k]), c = CLS(p[j + 3 + 2 * k]);
                int bit = (a == 0 && c == 1) ? 0 : (a == 1 && c == 0) ? 1 : -1;
                if (bit < 0) ok = 0; else if (k < 8) v |= bit << k;
            }
            if (!ok) break;
            b->data[b->len++] = (uint8_t)v; j += 20;
        }
        b->end = j;
        if (b->len > 8) nb++;
        i = j > i ? j + 1 : i + 1;
        #undef CLS
    }
    return nb;
}

/* ---------------- running the tape ---------------- */
static int trapped;
Machine tape_loader_snapshot; int tape_loader_valid;   /* side A's loading picture and music, running */
void (*tape_frame_hook)(long frame, int side);   /* optional, research: called after each emulated frame of side A */
void (*tape_sid_hook)(u8 reg, u8 val, uint64_t cycle);   /* optional: SID writes while side A plays */
void (*tape_eol_hook)(int raster);              /* optional: raster line callback while side A plays */
static void on_trap(const char *why, u16 pc) { (void)why; (void)pc; trapped = 1; }

/* quick test: is this .tap side A of the original cassette (its boot header names the game)? */
int tape_is_side_a(const char *path) {
    long n; char err[64];
    uint32_t *p = tap_read(path, &n, err, sizeof err); if (!p) return 0;
    CbmBlock blk[8]; int nblk = cbm_blocks(p, n, blk, 8), ok = 0;
    if (nblk >= 4 && blk[0].len >= 9 + 192 && blk[0].data[9] == 3) {
        const uint8_t *hdr = blk[0].data + 9;
        for (int k = 0; k + 14 <= 16; k++) if (!memcmp(hdr + 5 + k, "FLIMBO'S QUEST", 14)) ok = 1;
    }
    free(p);
    return ok;
}

/* the loading screen starts where its music starts: the machine as it was just before the first SID write */
static long sid_first_frame = -1, cur_frame;
static void extract_sid_write(u8 reg, u8 val, uint64_t cycle) {
    if (sid_first_frame < 0) sid_first_frame = cur_frame;
    if (tape_sid_hook) tape_sid_hook(reg, val, cycle);
}

int tape_extract(const char *side_a, const char *side_b, TapeAssets *A, TapeProgress cb, char *err, int errlen) {
    long na, nb;
    uint32_t *pa = tap_read(side_a, &na, err, errlen); if (!pa) return 1;
    uint32_t *pb = tap_read(side_b, &nb, err, errlen); if (!pb) { free(pa); return 1; }
    CbmBlock blk[8]; int nblk = cbm_blocks(pa, na, blk, 8);
    if (nblk < 4 || blk[0].len < 9 + 192 || blk[0].data[9] != 3) { snprintf(err, errlen, "side A: boot header not found"); goto fail; }
    const uint8_t *hdr = blk[0].data + 9;
    int start = hdr[1] | hdr[2] << 8, end = hdr[3] | hdr[4] << 8;
    int named = 0; for (int k = 0; k + 14 <= 16; k++) if (!memcmp(hdr + 5 + k, "FLIMBO'S QUEST", 14)) named = 1;
    if (!named || start != 0x0326 || end != 0x0328) { snprintf(err, errlen, "side A: not Flimbo's Quest (System 3 tape)"); goto fail; }

    /* state after the KERNAL has loaded the header (tape buffer) and the 2-byte vector patch */
    machine_reset();
    memset(machine_hooks, 0, sizeof(NativeHook) * 65536);
    H.trap = on_trap; H.read_joy2 = NULL; H.read_keys = NULL; H.end_of_line = tape_eol_hook; H.sid_write = extract_sid_write; H.end_of_frame = NULL;
    trapped = 0;
    memcpy(M.ram + 0x033C, hdr, 192);
    memcpy(M.ram + start, blk[2].data + 9, (size_t)(end - start));
    M.ram[0] = 0x2F; M.ram[1] = 0x07;
    M.pc = (u16)(M.ram[0x326] | M.ram[0x327] << 8); M.sp = 0xF0; M.fi = 1;
    machine_tape_insert(pa, na, blk[3].end);

    /* play side A; answer the prompt routine ($A9FC; $AA19 = BEQ wait-released / BNE wait-pressed) */
    int presses = 0, side = 0, a_done = 0; long asked = -1, bitmap_since = -1;
    tape_loader_valid = 0; sid_first_frame = -1;
    static Machine before;   /* the machine at the start of this frame */
    for (long fr = 0; ; fr++) {
        cur_frame = fr; if (side == 0 && !tape_loader_valid) before = M;
        if (fr > 30000 || trapped) { snprintf(err, errlen, "side A: boot did not reach the game (frame %ld)", fr); goto fail; }
        uint64_t f0 = M.frame; int reached = 0;
        while (M.frame == f0) {
            if (side == 1 && M.pc == 0x7500) { reached = 1; break; }
            if (cpu_step() < 0) { snprintf(err, errlen, "side A: emulation trap at $%04X", M.pc); goto fail; }
        }
        if (reached) break;
        if (tape_frame_hook) tape_frame_hook(fr, side);
        /* keep the machine as the loading picture appears (its music has just started) */
        if (side == 0 && !tape_loader_valid) {
            if ((M.vic[0x11] & 0x20) && bitmap_since < 0) bitmap_since = fr;
            if (sid_first_frame == fr) {   /* the music began in this frame: keep the machine from just before */
                tape_loader_snapshot = before; tape_loader_snapshot.take_irq = tape_loader_snapshot.take_nmi = 0; tape_loader_valid = 1;
            }
        }
        if (cb && fr % 250 == 0) cb(side ? "Side B" : "Loading side A", side ? 90 : (int)(machine_tape_position() * 89 / na));
        if (!a_done && presses == 0 && machine_tape_position() >= na - 1000) a_done = 1;
        if (side == 0 && a_done) {
            u8 op = M.ram[0xAA19];
            int want = op == 0xD0, pressed = (bus_read(1) & 0x10) == 0;
            if ((op == 0xD0 || op == 0xF0) && want != pressed) {
                if (asked < 0) asked = fr;
                if (fr - asked >= 50) {
                    /* flip the cassette (REWIND). Until the game asks for its first file the deck stays silent,
                     * so the start state does not depend on the length of a particular recording's leader. */
                    static const uint32_t silence[1] = { 0xFFFFFFu };
                    if (want && presses++ == 0) machine_tape_insert(silence, 1, 0);
                    else if (want) side = 1;                                     /* PLAY */
                    machine_tape_play(want); asked = -1;
                }
            } else asked = -1;
        }
    }
    A->start = M;
    A->start.take_irq = A->start.take_nmi = 0;

    /* level files: from the start state, let the game reach its cassette loader ($7660, X = file),
     * then run the loader with the game's raster IRQ masked and record every byte it writes. */
    static u8 trace[65536];
    long tpos = 0;   /* side B from its start (levels are files 0-7 in order) */
    for (int file = 0; file < 8; file++) {
        if (cb) cb("Loading side B", 90 + file);
        M = A->start;
        machine_tape_insert(pb, nb, tpos); machine_tape_play(1);
        M.ram[0x02A7] = (u8)file;
        long guard = 0;
        while (M.pc != 0x7660) { if (cpu_step() < 0 || ++guard > 5000000) { snprintf(err, errlen, "level %d: loader not reached", file); goto fail; } }
        TapeLevel *L = &A->level[file];
        L->tape_pos = (int32_t)tpos;
        u8 sp0 = M.sp; u8 d01a = M.vic[0x1A];
        Machine before = M;
        M.vic[0x1A] = 0;                                   /* mute the game's raster interrupt */
        memset(trace, 0, sizeof trace); machine_write_trace = trace;
        cpu_push(0xFF); cpu_push(0xFE);                    /* return to $FFFF sentinel */
        while (M.pc != 0xFFFF) {
            if (cpu_step() < 0 || M.frame - before.frame > 60000) { machine_write_trace = NULL; snprintf(err, errlen, "level %d: load failed", file); goto fail; }
        }
        machine_write_trace = NULL;
        M.sp = sp0;
        if (M.vic[0x1A] == 0) M.vic[0x1A] = d01a;
        L->n = 0;
        for (int a = 0; a < 65536; a++) {
            if (!trace[a]) continue;
            if (a >= 0x100 && a <= 0x100 + sp0) continue;  /* free stack area */
            if (L->n >= TAPE_MAX_PATCH) { snprintf(err, errlen, "level %d: too many writes", file); goto fail; }
            L->addr[L->n] = (uint16_t)a; L->val[L->n] = M.ram[a]; L->n++;
        }
        L->a = M.a; L->x = M.x; L->y = M.y;
        L->p = (u8)((M.fn<<7)|(M.fv<<6)|0x20|(M.fd<<3)|(M.fi<<2)|(M.fz<<1)|M.fc);
        L->cia1_before = before.cia1; L->cia1_after = M.cia1;
        L->cia2_before = before.cia2; L->cia2_after = M.cia2;
        memcpy(L->vic_before, before.vic, 64); memcpy(L->vic_after, M.vic, 64);
        L->vic_after[0x1A] = M.vic[0x1A];
        memcpy(L->sid_before, before.sid, 32); memcpy(L->sid_after, M.sid, 32);
        tpos = machine_tape_position();
    }
    machine_tape_insert(NULL, 0, 0);
    free(pa); free(pb);
    if (cb) cb("Done", 100);
    return 0;
fail:
    machine_write_trace = NULL;
    free(pa); free(pb);
    return 1;
}

static void apply_diff(u8 *dst, const u8 *before, const u8 *after, size_t n) {
    for (size_t i = 0; i < n; i++) if (before[i] != after[i]) dst[i] = after[i];
}
void tape_level_apply(const TapeAssets *A, int file) {
    const TapeLevel *L = &A->level[file & 7];
    for (uint32_t i = 0; i < L->n; i++) M.ram[L->addr[i]] = L->val[i];
    /* CIA: apply what the loader configured, but keep the free-running counters and the time-of-day
     * clocks: those only measure elapsed time, and the native load takes none (an infinitely fast tape). */
    for (int c = 0; c < 2; c++) {
        Cia *cia = c ? &M.cia2 : &M.cia1;
        u16 ta = cia->ta, tb = cia->tb; u8 tod[4]; memcpy(tod, cia->tod, 4); int div = cia->tod_div;
        apply_diff((u8 *)cia, (const u8 *)(c ? &L->cia2_before : &L->cia1_before), (const u8 *)(c ? &L->cia2_after : &L->cia1_after), sizeof(Cia));
        cia->ta = ta; cia->tb = tb; memcpy(cia->tod, tod, 4); cia->tod_div = div;
    }
    apply_diff(M.vic, L->vic_before, L->vic_after, 64);
    apply_diff(M.sid, L->sid_before, L->sid_after, 32);
    M.a = L->a; M.x = L->x; M.y = L->y;
    M.fn = L->p >> 7 & 1; M.fv = L->p >> 6 & 1; M.fd = L->p >> 3 & 1; M.fi = L->p >> 2 & 1; M.fz = L->p >> 1 & 1; M.fc = L->p & 1;
}

static const char TMAGIC[8] = {'F','L','I','M','B','O','T','1'};
/* L2: the snapshot starts where the music starts (L1 files could start seconds into the tune: rebuilt) */
static const char LMAGIC[8] = { 'F','L','I','M','B','O','L','2' };
int tape_loader_save(const char *path) {
    if (!tape_loader_valid) return 1;
    FILE *f = fopen(path, "wb"); if (!f) return 1;
    uint32_t sz = sizeof tape_loader_snapshot;
    fwrite(LMAGIC, 1, 8, f); fwrite(&sz, 4, 1, f); fwrite(&tape_loader_snapshot, sizeof tape_loader_snapshot, 1, f); fclose(f); return 0;
}
int tape_loader_load(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 1;
    char m[8]; uint32_t sz = 0;
    int ok = fread(m, 1, 8, f) == 8 && !memcmp(m, LMAGIC, 8) && fread(&sz, 4, 1, f) == 1 && sz == sizeof tape_loader_snapshot &&
             fread(&tape_loader_snapshot, sizeof tape_loader_snapshot, 1, f) == 1;
    fclose(f); tape_loader_valid = ok; return ok ? 0 : 2;
}
int tape_assets_save(const char *path, const TapeAssets *a) {
    FILE *f = fopen(path, "wb"); if (!f) return 1;
    uint32_t sz = sizeof *a;
    fwrite(TMAGIC, 1, 8, f); fwrite(&sz, 4, 1, f); fwrite(a, sizeof *a, 1, f); fclose(f); return 0;
}
int tape_assets_load(const char *path, TapeAssets *a) {
    FILE *f = fopen(path, "rb"); if (!f) return 1;
    char m[8]; uint32_t sz = 0;
    int ok = fread(m, 1, 8, f) == 8 && !memcmp(m, TMAGIC, 8) && fread(&sz, 4, 1, f) == 1 && sz == sizeof *a && fread(a, sizeof *a, 1, f) == 1;
    fclose(f); return ok ? 0 : 2;
}
uint32_t tape_assets_fingerprint(const TapeAssets *a) {
    uint32_t h = 2166136261u;
    const u8 *p = a->start.ram;                     /* the game's memory and the level data */
    for (int i = 0; i < 65536; i++) { h ^= p[i]; h *= 16777619u; }
    for (int f = 0; f < 8; f++) for (uint32_t i = 0; i < a->level[f].n; i++) { h ^= a->level[f].val[i]; h *= 16777619u; h ^= a->level[f].addr[i] & 0xFF; h *= 16777619u; }
    return h;
}
