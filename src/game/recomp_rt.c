#include "recomp.h"
#include <stdio.h>
#include <string.h>

int rc_bailed; long rc_icount; uint64_t rc_frame0;
static int verify;
static long chunks, native_instr, interp_fallback, mismatches;
static Machine pre, post;
static int native_cycles;

static int verify_chunk(void) {
    /* replay the same number of instructions on the interpreter from the pre-state and compare */
    Machine saved_post = M;
    long n = rc_icount; int cyc = native_cycles;
    M = pre;
    machine_hooks_off = 1;
    uint64_t c0 = M.cycles;
    for (long i = 0; i < n; i++) if (cpu_step() < 0) break;
    int icyc = (int)(M.cycles - c0);
    machine_hooks_off = 0;
    int d = 0;
    for (int a = 0; a < 65536; a++) if (M.ram[a] != saved_post.ram[a]) { if (d < 6) fprintf(stderr, "recomp verify @%04X: ram %04X interp %02X native %02X\n", pre.pc, a, M.ram[a], saved_post.ram[a]); d++; }
    #define R(x) if (M.x != saved_post.x) { fprintf(stderr, "recomp verify @%04X: %s interp %d native %d\n", pre.pc, #x, (int)M.x, (int)saved_post.x); d++; }
    R(a) R(x) R(y) R(sp) R(pc) R(fc) R(fz) R(fi) R(fd) R(fv) R(fn) R(take_irq) R(take_nmi) R(raster) R(line_cycle)
    #undef R
    if (memcmp(M.vic, saved_post.vic, 0x2F) || memcmp(M.sid, saved_post.sid, 32) || memcmp(M.colram, saved_post.colram, 1024)) { fprintf(stderr, "recomp verify @%04X: I/O differs\n", pre.pc); d++; }
    if (icyc != cyc && 0) { fprintf(stderr, "recomp verify @%04X: cycles interp %d native %d (%ld instr)\n", pre.pc, icyc, cyc, n); d++; }
    if (icyc != cyc) { fprintf(stderr, "recomp verify @%04X: cycles interp %d native %d (%ld instr)\n", pre.pc, icyc, cyc, n); d++; }
    M = saved_post;
    return d;
}

static int hook(void) {
    u16 at = M.pc;
    rc_bailed = 0; rc_icount = 0; rc_frame0 = M.frame;
    uint64_t c_start = M.cycles;
    if (verify) pre = M;
    recomp_run(at);
    if (rc_icount == 0) {            /* nothing native here (opcode changed): interpret one instruction */
        interp_fallback++;
        machine_hooks_off = 1; int n = cpu_step(); machine_hooks_off = 0;
        (void)n; return 0;           /* time already advanced by that cpu_step */
    }
    chunks++; native_instr += rc_icount;
    if (verify) { native_cycles = (int)(M.cycles - c_start); if (verify_chunk()) mismatches++; }
    (void)post;
    return 0;                        /* time was advanced cycle by cycle */
}

void recomp_install(void) {
    for (int i = 0; recomp_entries[i]; i++)
        if (!machine_hooks[recomp_entries[i]]) machine_set_hook(recomp_entries[i], hook);   /* native hooks win */
}
void recomp_verify(int on) { verify = on; }
double recomp_native_fraction(void) {
    double t = (double)native_instr + (double)machine_interp_instr;
    return t > 0 ? native_instr / t : 0.0;
}

void recomp_report(void) {
    fprintf(stderr, "recomp: %d instructions translated, %ld native chunks, %ld instructions run natively, %ld fallbacks, %ld mismatches\n",
            recomp_instruction_count, chunks, native_instr, interp_fallback, mismatches);
    fprintf(stderr, "recomp: %.2f%% of executed instructions native (%ld interpreted)\n",
            100.0 * native_instr / (double)(native_instr + machine_interp_instr), machine_interp_instr);
}

void rc_branch_dyn(u16 at, int taken) {
    M.opc = at; RC_INS(); RC_F(); RC_F();
    u16 nxt = (u16)(at + 2);
    if (taken) {
        u16 t = (u16)(nxt + (int8_t)M.ram[(u16)(at + 1)]);
        if ((t & 0xFF00) != (nxt & 0xFF00)) { RC_F(); RC_F(); machine_end_instruction(0); }
        else { RC_F(); machine_end_instruction(1); }
        M.pc = t;
    } else { machine_end_instruction(0); M.pc = nxt; }
    rc_bailed = 1;
}
void rc_jmp_dyn(u16 at) {
    u16 t = (u16)(M.ram[(u16)(at + 1)] | (M.ram[(u16)(at + 2)] << 8));
    M.opc = at; RC_INS(); RC_F(); RC_F(); RC_F(); machine_end_instruction(0);
    M.pc = t; rc_bailed = 1;
}
void rc_jsr_dyn(u16 at) {
    u16 t = (u16)(M.ram[(u16)(at + 1)] | (M.ram[(u16)(at + 2)] << 8)), ret = (u16)(at + 2);
    M.opc = at; RC_INS(); RC_F(); RC_F(); RC_F(); rc_push((u8)(ret >> 8)); rc_push((u8)ret); RC_F(); machine_end_instruction(0);
    M.pc = t; rc_bailed = 1;
}
