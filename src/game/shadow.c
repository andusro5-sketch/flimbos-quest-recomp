#include "shadow.h"
#include <stdio.h>
#include <string.h>

typedef struct { u16 addr; NativeRoutine fn; const char *name; long calls, bad, declined; } Entry;
static Entry tab[256]; static int n;
static int enabled;
static long mismatches;
static Machine ref;

static Entry *find(u16 a) { for (int i = 0; i < n; i++) if (tab[i].addr == a) return &tab[i]; return NULL; }

/* Run the original 6502 routine at M.pc until it returns past the current stack depth. */
static void run_original(u16 addr) {
    NativeHook h = machine_hooks[addr];
    machine_hooks[addr] = NULL;
    u8 sp0 = M.sp;
    long guard = 0;
    for (;;) {
        if (cpu_step() < 0) break;
        if ((u8)(M.sp - sp0) == 2 && M.pc != addr) {
            /* returned from the routine (RTS popped the 2 bytes the JSR pushed) */
            break;
        }
        if (++guard > 50000000L) break;
    }
    machine_hooks[addr] = h;
}

static int compare(const Entry *e) {
    int d = 0;
    for (int a = 0; a < 65536; a++) {
        if (a >= 0x100 && a <= 0x100 + ref.sp) continue;      /* free stack */
        if (ref.ram[a] != M.ram[a]) { if (d < 6) fprintf(stderr, "shadow %s($%04X): ram %04X original %02X native %02X\n", e->name, e->addr, a, ref.ram[a], M.ram[a]); d++; }
    }
    #define R(x) if (ref.x != M.x) { fprintf(stderr, "shadow %s: %s original %d native %d\n", e->name, #x, (int)ref.x, (int)M.x); d++; }
    R(a) R(x) R(y) R(sp) R(pc) R(fc) R(fz) R(fi) R(fd) R(fv) R(fn)
    #undef R
    if (memcmp(ref.vic, M.vic, 0x2F)) { fprintf(stderr, "shadow %s: VIC registers differ\n", e->name); d++; }
    if (memcmp(ref.sid, M.sid, 32)) { fprintf(stderr, "shadow %s: SID registers differ\n", e->name); d++; }
    if (memcmp(ref.colram, M.colram, 1024)) { fprintf(stderr, "shadow %s: colour RAM differs\n", e->name); d++; }
    return d;
}

static int hook(void) {
    Entry *e = find(M.pc);
    if (!e) return -1;
    e->calls++;
    if (!enabled) {
        int c = e->fn();
        if (c == NATIVE_DECLINE) { e->declined++; machine_hooks[e->addr] = NULL; int n = cpu_step(); machine_hooks[e->addr] = hook; return n; }
        machine_rts(); return c + 6;
    }
    /* interrupts are held off while both versions run, so only the routine's own effects are compared */
    u8 fi0 = M.fi; int ti = M.take_irq, tn = M.take_nmi;
    M.fi = 1; M.take_irq = M.take_nmi = 0;
    Machine pre = M;
    run_original(e->addr);
    ref = M;
    /* native from the same state */
    M = pre;
    if (e->fn() == NATIVE_DECLINE) { e->declined++; M = ref; M.fi = (pre.fi == ref.fi) ? fi0 : M.fi; M.take_irq |= ti; M.take_nmi |= tn; return 0; }
    machine_rts();
    /* time: native work takes no cycles; compare logic state, then continue from the original's result */
    M.cycles = ref.cycles; M.frame = ref.frame; M.raster = ref.raster; M.line_cycle = ref.line_cycle;
    M.cia1.ta = ref.cia1.ta; M.cia1.tb = ref.cia1.tb; M.cia2.ta = ref.cia2.ta; M.cia2.tb = ref.cia2.tb;
    int d = compare(e);
    if (d) {
        e->bad++; mismatches++;
        if (e->bad == 1) {
            fprintf(stderr, "  entry: a=%02X x=%02X y=%02X sp=%02X  code:", pre.a, pre.x, pre.y, pre.sp);
            for (int k = 0; k < 40; k++) fprintf(stderr, " %02X", pre.ram[(u16)(e->addr + k)]);
            fprintf(stderr, "\n");
        }
    }
    M = ref;
    if (pre.fi == M.fi) M.fi = fi0;   /* unless the routine itself changed I */
    M.take_irq |= ti; M.take_nmi |= tn;
    return 0;
}

void shadow_register(u16 addr, NativeRoutine fn, const char *name) {
    if (n >= 256) return;
    tab[n].addr = addr; tab[n].fn = fn; tab[n].name = name; tab[n].calls = tab[n].bad = tab[n].declined = 0; n++;
    machine_set_hook(addr, hook);
}
void shadow_enable(int on) { enabled = on; }
long shadow_mismatches(void) { return mismatches; }
void shadow_report(void) {
    for (int i = 0; i < n; i++) fprintf(stderr, "  %-28s $%04X  calls %8ld  mismatches %ld\n", tab[i].name, tab[i].addr, tab[i].calls, tab[i].bad);
}
