/* ported.c - routines of the ORIGINAL tape build translated to C.
 *
 * Rules (until the whole program is native):
 *  - results are bit-identical to the 6502 code: memory, A/X/Y, flags. Self-modified operands stay in
 *    memory at their original addresses (they are the routine's variables).
 *  - each routine returns its 6502 cycle cost (without JSR/RTS), so raster timing is unchanged.
 *  - every routine is verified by shadow mode (tests run the original alongside and compare).
 * Addresses refer to the tape build. Names are descriptive guesses where the purpose is known. */
#include "game.h"
#include "shadow.h"
#include "../c64/machine.h"

#define RAM(a) M.ram[(u16)(a)]
static inline u8 rd(u16 a) { return bus_read(a); }
static inline void wr(u16 a, u8 v) { bus_write(a, v); }
static inline int pagecross(u16 base, u8 idx) { return ((base & 0xFF) + idx) > 0xFF; }
static inline void setnz(u8 v) { cpu_nz(v); }
/* OPERAND RULE: code in $7A80-$90FF is swapped around tape loads and its callers patch operands just before
 * calling, so routines there read their operands from memory at call time (OP = immediate, ABS = address). */
#define OP(a)  RAM(a)
#define ABS(a) ((u16)(RAM(a) | (RAM((u16)((a) + 1)) << 8)))

/* $54BC: read zero-page byte at index RAM[$54BD] (self-incrementing pointer) */
static int r_54BC(void) {
    M.y = RAM(0x54BD);
    M.a = rd(M.y);
    setnz(++RAM(0x54BD));
    return 2 + 4 + 6;
}
/* $4BE9: pseudo-random byte: LDA (self-incrementing address) EOR its own high byte */
static int r_4BE9(void) {
    u16 a = RAM(0x4BEA) | (RAM(0x4BEB) << 8);
    M.a = rd(a) ^ RAM(0x4BEB);
    setnz(++RAM(0x4BEA));
    return 4 + 4 + 6;
}
/* $8364: 16-bit increment of ($34) */
static int r_8364(void) {
    int c = 5 + 2;
    setnz(++RAM(0x34));
    if (M.fz) { setnz(++RAM(0x35)); c += 5; } else c += 1;
    return c;
}
/* $293D: A*8 + $0C (+carry) -> $02 */
static int r_293D(void) {
    for (int i = 0; i < 3; i++) { M.fc = M.a >> 7; M.a = (u8)(M.a << 1); }
    cpu_adc(0x0C); RAM(0x02) = M.a;
    return 2 * 3 + 2 + 3;
}
/* $484A: decrement table entry $0600[$02B9[X]] */
static int r_484A(void) {
    M.y = RAM(0x02B9 + M.x);
    M.a = RAM(0x0600 + M.y);
    M.fc = 1; cpu_sbc(0x01);
    RAM(0x0600 + M.y) = M.a;
    return 4 + pagecross(0x02B9, M.x) + 4 + pagecross(0x0600, M.y) + 2 + 2 + 5;
}
/* $2795: lives display digit: min($02AF, 8) + $F3 -> $077C */
static int r_2795(void) {
    int c = 4 + 2 + 2;
    M.a = RAM(0x02AF);
    cpu_cmp(M.a, 0x09);
    if (M.fc) { M.a = 0x08; setnz(M.a); c += 2; } else c += 1;
    cpu_adc(0xF3); RAM(0x077C) = M.a;
    return c + 2 + 4;
}
/* $8781: store A in six sound/state slots */
static int r_8781(void) {
    static const u16 dst[6] = {0x1705, 0x1707, 0x1709, 0x1A8D, 0x1A8F, 0x1A91};
    for (int i = 0; i < 6; i++) wr(dst[i], M.a);
    return 6 * 4;
}
/* $270E: clear $04C0-$05FF, then the copy-protection check: ($7C)+$69 (= CIA2 SDR mirror) EOR $C4 -> $7A.
 * Kept exact for now; once the callers are native this becomes a constant "passed". */
static int r_270E(void) {
    for (int x = 0xA0; x >= 1; x--) { wr(0x04BF + x, 0); wr(0x055F + x, 0); }
    M.y = 0x69; M.x = 0; M.a = 0;
    u16 p = RAM(0x7C) | (RAM(0x7D) << 8);
    M.a = rd((u16)(p + M.y)); M.a ^= 0xC4; setnz(M.a);
    RAM(0x7A) = M.a;
    return 2 + 2 + 2 + 0xA0 * (5 + 5 + 2 + 3) - 1 + 5 + pagecross(p, 0x69) + 2 + 3;
}
/* $4BD1: copy 4 bytes from ($44),Y.. into the four object tables at X */
static int r_4BD1(void) {
    static const u16 tab[4] = {0x03B4, 0x03C0, 0x03BA, 0x03C6};
    u16 p = RAM(0x44) | (RAM(0x45) << 8); int c = 0;
    for (int i = 0; i < 4; i++) {
        M.a = rd((u16)(p + M.y)); c += 5 + pagecross(p, M.y);
        wr(tab[i] + M.x, M.a); c += 5;
        if (i < 3) { M.y++; c += 2; }
    }
    setnz(M.a);
    return c;
}
/* $27AD: write A as two hex-ish digits (+$F3) to $0789,X / $078A,X */
static int r_27AD(void) {
    u8 v = M.a; M.y = v;
    M.fc = (v >> 3) & 1; M.a = v >> 4;
    M.fc = 0; cpu_adc(0xF3); wr(0x0789 + M.x, M.a);
    M.a = M.y; M.a &= 0x0F; cpu_adc(0xF3); wr(0x078A + M.x, M.a);
    return 2 + 8 + 2 + 2 + 5 + 2 + 2 + 2 + 5;
}
/* $4009 -> $4BB5: clear object tables $0600-$06C7, $4CF0-$4CF7, $4D00-$4D07 and $486A */
static int r_4009(void) {
    for (int y = 0x63; y >= 0; y--) { wr(0x0600 + y, 0); wr(0x0664 + y, 0); }
    for (int y = 7; y >= 0; y--) { wr(0x4CF0 + y, 0); wr(0x4D00 + y, 0); }
    wr(0x486A, 0);
    M.a = 0; M.y = 0xFF; M.fn = 1; M.fz = 0;
    return 3 + 2 + 2 + 0x64 * (5 + 5 + 2 + 3) - 1 + 2 + 8 * (5 + 5 + 2 + 3) - 1 + 4;
}
/* $8062: clear four buffers. Operands are read at call time: callers patch them (see OPERAND RULE). */
static int r_8062(void) {
    u8 v = OP(0x8063); u8 n1 = OP(0x8065);
    u16 d1 = ABS(0x8067), d2 = ABS(0x806A), d3 = ABS(0x8070), d4 = ABS(0x8073), d5 = ABS(0x807B);
    u8 n3 = OP(0x8079);
    M.a = v; int c = 2 + 2;
    M.y = n1;
    do { wr((u16)(d1 + M.y), M.a); wr((u16)(d2 + M.y), M.a); c += 5 + 5; M.y--; c += 2 + 3; } while (M.y);
    c -= 1;
    do { wr((u16)(d3 + M.y), M.a); wr((u16)(d4 + M.y), M.a); c += 5 + 5; M.y++; c += 2 + 3; } while (M.y);
    c -= 1;
    M.y = n3; c += 2;
    do { wr((u16)(d5 + M.y), M.a); c += 5; M.y--; c += 2 + 3; } while (!(M.y & 0x80));
    c -= 1; setnz(M.y);
    return c;
}
/* $82ED: copy block. Callers patch operands AND switch the copy loop between two addressing variants
 * (LDA src,X / STA dst,Y  or  LDA src,Y / STA dst,X). Anything else is handed back to the 6502 code. */
static int r_82ED(void) {
    u8 op_ld = RAM(0x8305), op_st = RAM(0x8308);
    int ld_x = op_ld == 0xBD, ld_y = op_ld == 0xB9, st_y = op_st == 0x99, st_x = op_st == 0x9D;
    if (!((ld_x && st_y) || (ld_y && st_x)) || RAM(0x830B) != 0x88 || RAM(0x830C) != 0xCA || RAM(0x830D) != 0x10)
        return NATIVE_DECLINE;
    RAM(ABS(0x82EE)) = M.a; RAM(ABS(0x82F1)) = M.x; RAM(ABS(0x82F4)) = M.y;
    M.y = RAM(ABS(0x82F7)); RAM(ABS(0x82FA)) = M.y;
    M.a = RAM((u16)(ABS(0x82FD) + M.y)); RAM(OP(0x8300)) = M.a; M.x = RAM(OP(0x8302));
    int c = 4 + 4 + 4 + 4 + 4 + 4 + pagecross(ABS(0x82FD), M.y) + 3 + 3;
    M.y = OP(0x8304); c += 2;
    u16 src = ABS(0x8306), dst = ABS(0x8309);
    do {
        u8 li = ld_x ? M.x : M.y, si = st_y ? M.y : M.x;
        M.a = rd((u16)(src + li)); c += 4 + pagecross(src, li);
        wr((u16)(dst + si), M.a); c += 5;
        M.y--; M.x--; c += 2 + 2 + 3;
    } while (!(M.x & 0x80));
    c -= 1; setnz(M.x);
    return c;
}
/* $290A: map coordinates: ($10:$0F)>>1 -> operand $291C; Y = (($16 - $59 - !C) >> 3) + that; A = $73A2 + 3 */
static int r_290A(void) {
    M.a = RAM(0x10); M.fc = M.a & 1;
    u8 lo = RAM(0x0F); u8 c0 = M.fc; M.fc = lo & 1; M.a = (u8)((lo >> 1) | (c0 << 7));
    RAM(0x291C) = M.a;
    M.a = RAM(0x16); cpu_sbc(0x59);
    for (int i = 0; i < 3; i++) { M.fc = M.a & 1; M.a >>= 1; }
    M.fc = 0; cpu_adc(RAM(0x291C));
    M.y = M.a;
    M.a = RAM(0x73A2); M.fc = 0; cpu_adc(0x03);
    return 3 + 2 + 3 + 2 + 4 + 3 + 2 + 6 + 2 + 2 + 2 + 4 + 2 + 2;
}
/* $8081: save screen rows (operands read at call time) */
static int r_8081(void) {
    int c = 2; M.y = OP(0x8082);
    u16 s1 = ABS(0x8084), d1 = ABS(0x8087);
    do { M.a = rd((u16)(s1 + M.y)); wr((u16)(d1 + M.y), M.a); c += 4 + pagecross(s1, M.y) + 5 + 2 + 3; M.y--; } while (M.y);
    c -= 1;
    u16 s2 = ABS(0x808D), d2 = ABS(0x8090), s3 = ABS(0x8093), d3 = ABS(0x8096);
    do { M.a = rd((u16)(s2 + M.y)); wr((u16)(d2 + M.y), M.a); M.a = rd((u16)(s3 + M.y)); wr((u16)(d3 + M.y), M.a);
         c += 4 + pagecross(s2, M.y) + 5 + 4 + pagecross(s3, M.y) + 5 + 2 + 3; M.y++; } while (M.y);
    c -= 1;
    M.y = OP(0x809C); c += 2;
    u16 s4 = ABS(0x809E), d4 = ABS(0x80A1);
    do { M.a = rd((u16)(s4 + M.y)); wr((u16)(d4 + M.y), M.a); c += 4 + pagecross(s4, M.y) + 5 + 2 + 3; M.y--; } while (!(M.y & 0x80));
    c -= 1; setnz(M.y);
    return c;
}
/* $27C1: copy 63-byte sprite shape: table $7380[A&3] / $88+(A>>2) -> $C300+X.. */
static int r_27C1(void) {
    RAM(0x27DD) = M.x;
    M.y = M.a; M.x = M.a & 3;
    M.a = RAM(0x7380 + M.x); RAM(0x27DA) = M.a;
    M.a = M.y >> 2; M.fc = 0; cpu_adc(0x88); RAM(0x27DB) = M.a;
    int c = 4 + 2 + 2 + 2 + 4 + 4 + 2 + 2 + 2 + 2 + 4 + 2;
    u16 src = RAM(0x27DA) | (RAM(0x27DB) << 8), dst = RAM(0x27DD) | (RAM(0x27DE) << 8);
    for (int y = 0x3E; y >= 0; y--) {
        M.a = rd((u16)(src + y)); c += 4 + pagecross(src, (u8)y);
        wr((u16)(dst + y), M.a); c += 5 + 2 + 3;
    }
    c -= 1; M.y = 0xFF; M.fn = 1; M.fz = 0;
    return c;
}
/* $80A7: restore screen rows saved by $8081 (operands read at call time) */
static int r_80A7(void) {
    int c = 2; M.y = OP(0x80A8);
    u16 s1 = ABS(0x80AA), d1 = ABS(0x80AD), d1b = ABS(0x80B2); u8 v = OP(0x80B0);
    do { M.a = rd((u16)(s1 + M.y)); wr((u16)(d1 + M.y), M.a); M.a = v; wr((u16)(d1b + M.y), M.a);
         c += 4 + pagecross(s1, M.y) + 5 + 2 + 5 + 2 + 3; M.y--; } while (M.y);
    c -= 1;
    u16 s2 = ABS(0x80B8), d2 = ABS(0x80BB), s3 = ABS(0x80BE), d3 = ABS(0x80C1);
    do { M.a = rd((u16)(s2 + M.y)); wr((u16)(d2 + M.y), M.a); M.a = rd((u16)(s3 + M.y)); wr((u16)(d3 + M.y), M.a);
         c += 4 + pagecross(s2, M.y) + 5 + 4 + pagecross(s3, M.y) + 5 + 2 + 3; M.y++; } while (M.y);
    c -= 1;
    M.y = OP(0x80C7); c += 2;
    u16 s4 = ABS(0x80C9), d4 = ABS(0x80CC);
    do { M.a = rd((u16)(s4 + M.y)); wr((u16)(d4 + M.y), M.a); c += 4 + pagecross(s4, M.y) + 5 + 2 + 3; M.y--; } while (!(M.y & 0x80));
    c -= 1; setnz(M.y);
    return c;
}
/* $2971: map tile lookup at column X, row pointer ($20)+$4FB9[X], offset Y */
static int r_2971(void) {
    M.a = RAM(0x20); M.fc = 0; cpu_adc(RAM(0x4FB9 + M.x)); RAM(0x298A) = M.a;
    M.a = RAM(0x21); cpu_adc(0x00); RAM(0x298B) = M.a;
    M.a = M.x; cpu_adc(RAM(0x73A2));
    int c = 3 + 2 + 4 + pagecross(0x4FB9, M.x) + 4 + 3 + 2 + 4 + 2 + 4 + 2 + 2;
    cpu_cmp(M.a, 0x12);
    if (M.fc) { M.a = 0x80; setnz(M.a); return c + 3 + 2; }
    u16 p = RAM(0x298A) | (RAM(0x298B) << 8);
    M.x = rd((u16)(p + M.y)); setnz(M.x); c += 2 + 4 + pagecross(p, M.y);
    M.y = RAM(0x74A3); setnz(M.y); c += 4 + 2;
    if (!M.fn) {
        c += 1 + 2;
        cpu_cmp(M.x, 0x5A);
        if (M.fz) { M.a = 0x00; setnz(M.a); return c + 2 + 2; }
        M.a = 0x80; setnz(M.a); return c + 3 + 2;
    }
    M.a = RAM(0x9200 + M.x); setnz(M.a);
    return c + 4 + pagecross(0x9200, M.x);
}
/* $8778: sound/effect parameter lookup (operands read at call time) */
static int r_8778(void) {
    M.a &= OP(0x8779); setnz(M.a); RAM(ABS(0x877B)) = M.a;
    M.a = OP(0x877E); setnz(M.a);
    int c = 2 + 4 + 2 + 2;
    if (M.fz) { r_8781(); return c + 2 + 24; }
    c += 3;
    cpu_cmp(M.a, OP(0x8795)); c += 2 + 2;
    if (M.fz) { M.a = RAM(ABS(0x8799)); setnz(M.a); return c + 4; }
    c += 1;
    for (int i = 0; i < 4; i++) { M.fc = M.a >> 7; M.a = (u8)(M.a << 1); }
    cpu_adc(OP(0x87A1)); M.y = M.a;
    u16 t = ABS(0x87A4);
    M.a = rd((u16)(t + M.y)); setnz(M.a);
    return c + 8 + 2 + 2 + 4 + pagecross(t, M.y);
}
/* $8392: fill rows of screen and colour RAM: X = column offset, A = page, Y = rows-1
 * (fill values and other operands read at call time) */
static int r_8392(void) {
    RAM(ABS(0x8393)) = M.x; RAM(ABS(0x8396)) = M.x; RAM(ABS(0x8399)) = M.y;
    M.fc = 0; cpu_adc(OP(0x839D)); RAM(ABS(0x839F)) = M.a;
    M.a &= OP(0x83A2); M.a |= OP(0x83A4); setnz(M.a); RAM(ABS(0x83A6)) = M.a;
    int c = 4 + 4 + 4 + 2 + 2 + 4 + 2 + 2 + 4 + 2;
    M.y = OP(0x83A9);
    do {
        M.x = OP(0x83AB); c += 2;
        do {
            M.a = OP(0x83AD); wr((u16)(ABS(0x83AF) + M.y), M.a);
            M.a = OP(0x83B2); wr((u16)(ABS(0x83B4) + M.y), M.a);
            c += 2 + 5 + 2 + 5;
            M.y++; c += 2 + 2;
            if (M.y == 0) { u16 a1 = ABS(0x83BA), a2 = ABS(0x83BD); RAM(a1)++; RAM(a2)++; c += 6 + 6; } else c += 1;
            M.x--; c += 2 + 3;
        } while (!(M.x & 0x80));
        c -= 1;
        { u16 cnt = ABS(0x83C3); RAM(cnt)--; c += 6 + 3; if (RAM(cnt) & 0x80) { setnz(RAM(cnt)); break; } }
    } while (1);
    c -= 1;
    return c;
}

/* Superseded by the recompiler (recomp_gen.c), which covers these routines cycle-exactly. Kept as readable,
 * hand-annotated references and for the shadow-verification tests; not installed by default. */
void game_install_ported_routines(void) {
    shadow_register(0x54BC, r_54BC, "read_zp_stream");
    shadow_register(0x4BE9, r_4BE9, "random_byte");
    shadow_register(0x8364, r_8364, "inc16_34");
    shadow_register(0x293D, r_293D, "times8_plus12");
    shadow_register(0x484A, r_484A, "dec_object_counter");
    shadow_register(0x2795, r_2795, "lives_digit");
    shadow_register(0x8781, r_8781, "store_sound_slots");
    shadow_register(0x270E, r_270E, "clear_rows_and_protection");
    shadow_register(0x4BD1, r_4BD1, "copy_object_params");
    shadow_register(0x27AD, r_27AD, "write_digits");
    shadow_register(0x4009, r_4009, "clear_object_tables");
    shadow_register(0x8062, r_8062, "clear_c300_ca7f");
    shadow_register(0x82ED, r_82ED, "copy_block_down");
    shadow_register(0x290A, r_290A, "map_coordinates");
    shadow_register(0x8081, r_8081, "save_screen_rows");
    shadow_register(0x27C1, r_27C1, "copy_sprite_shape");
    shadow_register(0x80A7, r_80A7, "restore_screen_rows");
    shadow_register(0x2971, r_2971, "map_tile_lookup");
    shadow_register(0x8778, r_8778, "effect_param_lookup");
    shadow_register(0x8392, r_8392, "fill_rows");
}
