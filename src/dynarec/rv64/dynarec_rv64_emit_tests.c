// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <errno.h>

#include "debug.h"
#include "box64context.h"
#include "box64cpu.h"
#include "emu/x64emu_private.h"
#include "x64emu.h"
#include "box64stack.h"
#include "callback.h"
#include "emu/x64run_private.h"
#include "x64trace.h"
#include "dynarec_native.h"

#include "rv64_printer.h"
#include "dynarec_rv64_private.h"
#include "dynarec_rv64_functions.h"
#include "../dynarec_helper.h"

void emit_comis(dynarec_rv64_t* dyn, int ninst, int left, int right, int is_double)
{
    COMIS_MARK();
    if (COMIS_FUSED()) {
        int cond = dyn->insts[ninst].comis_fusion;
        if (cond == 0x2 || cond == 0x3) {
            if (cpuext.zfa) {
                if (is_double) { FLEQD(COMIS_REG, right, left); }
                else { FLEQS(COMIS_REG, right, left); }
            } else {
                if (is_double) { FLED(COMIS_REG, right, left); }
                else { FLES(COMIS_REG, right, left); }
            }
        } else if (cond == 0x6 || cond == 0x7) {
            if (cpuext.zfa) {
                if (is_double) { FLTQD(COMIS_REG, right, left); }
                else { FLTQS(COMIS_REG, right, left); }
            } else {
                if (is_double) { FLTD(COMIS_REG, right, left); }
                else { FLTS(COMIS_REG, right, left); }
            }
        } else if (left == right) {
            if (cond == 0x4 || cond == 0x5) {
                MV(COMIS_REG, xZR);
            } else {
                if (is_double) { FEQD(COMIS_REG, left, left); }
                else { FEQS(COMIS_REG, left, left); }
            }
        } else {
            if (cpuext.zfa) {
                if (is_double) { FLEQD(x2, right, left); FLEQD(x3, left, right); }
                else { FLEQS(x2, right, left); FLEQS(x3, left, right); }
            } else {
                if (is_double) { FLED(x2, right, left); FLED(x3, left, right); }
                else { FLES(x2, right, left); FLES(x3, left, right); }
            }
            if (cond == 0x4 || cond == 0x5) {
                XOR(COMIS_REG, x2, x3);
            } else {
                OR(COMIS_REG, x2, x3);
            }
        }
        if (!dyn->insts[ninst].x64.gen_flags)
            return;
    }

    CLEAR_FLAGS();
    unsigned needed = dyn->insts[ninst].x64.gen_flags & (X_CF | X_ZF | X_PF);
    if (!needed) return;

    if (left == right) {
        if (is_double) { FEQD(x2, left, left); }
        else { FEQS(x2, left, left); }
        unsigned unordered_flags = 0;
        if (needed & X_CF) unordered_flags |= 1 << F_CF;
        if (needed & X_PF) unordered_flags |= 1 << F_PF;
        if (unordered_flags) {
            ADDI(x2, x2, -1);
            ANDI(x2, x2, unordered_flags);
            OR(xFlags, xFlags, x2);
        }
        if (needed & X_ZF) { ORI(xFlags, xFlags, 1 << F_ZF); }
        return;
    }

    if (cpuext.zfa) {
        if (is_double) { FLEQD(x2, right, left); }
        else { FLEQS(x2, right, left); }
        if (needed & (X_ZF | X_PF)) {
            if (is_double) { FLEQD(x3, left, right); }
            else { FLEQS(x3, left, right); }
        }
        unsigned invert_flags = 0;
        if (needed & X_CF) {
            OR(xFlags, xFlags, x2);
            invert_flags |= 1 << F_CF;
        }
        if (needed & X_ZF) {
            XOR(x4, x2, x3);
            SLLI(x4, x4, F_ZF);
            OR(xFlags, xFlags, x4);
            invert_flags |= 1 << F_ZF;
        }
        if (needed & X_PF) {
            OR(x4, x2, x3);
            SLLI(x4, x4, F_PF);
            OR(xFlags, xFlags, x4);
            invert_flags |= 1 << F_PF;
        }
        XORI(xFlags, xFlags, invert_flags);
        return;
    }

    int j64;
    MAYUSE(j64);
    if (is_double) {
        FEQD(x3, left, left);
        FEQD(x2, right, right);
    } else {
        FEQS(x3, left, left);
        FEQS(x2, right, right);
    }
    AND(x2, x2, x3);
    BNE_MARK(x2, xZR);
    ORI(xFlags, xFlags, (1 << F_ZF) | (1 << F_PF) | (1 << F_CF));
    B_NEXT_nocond;
    MARK;
    if (needed & X_CF) {
        if (is_double) { FLTD(x2, left, right); }
        else { FLTS(x2, left, right); }
        BEQ_MARK2(x2, xZR);
        ORI(xFlags, xFlags, 1 << F_CF);
        B_NEXT_nocond;
    }
    MARK2;
    if (needed & X_ZF) {
        if (is_double) { FEQD(x2, left, right); }
        else { FEQS(x2, left, right); }
        CBZ_NEXT(x2);
        ORI(xFlags, xFlags, 1 << F_ZF);
    }
}

static void emit_cmp_carry(dynarec_rv64_t* dyn, int ninst, int left, int right, int scratch)
{
    if (dyn->insts[ninst].x64.gen_flags == X_CF) {
        BGEU(left, right, 8);
        ORI(xFlags, xFlags, 1 << F_CF);
    } else {
        SLTU(scratch, left, right);
        OR(xFlags, xFlags, scratch);
    }
}

// emit CMP8 instruction, from cmp s1, s2, using s3, s4, s5 and s6 as scratch
void emit_cmp8(dynarec_rv64_t* dyn, int ninst, int s1, int s2, int s3, int s4, int s5, int s6)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SB(s1, xEmu, offsetof(x64emu_t, op1));
        SB(s2, xEmu, offsetof(x64emu_t, op2));
        SET_DF(s4, d_cmp8);
    } else {
        SET_DFNONE();
    }

    const int borrow_chain = dyn->insts[ninst].x64.gen_flags & (X_AF | X_OF);
    if (borrow_chain) {
        NOT(s5, s1);
    } else IFX (X_CF) {
        if (s1 != s2) {
            emit_cmp_carry(dyn, ninst, s1, s2, s3);
        }
    }

    IFX_PENDOR0 {
        SUB(s6, s1, s2);
        SB(s6, xEmu, offsetof(x64emu_t, res));
    } else IFX (X_ALL & ~X_CF) {
        SUB(s6, s1, s2);
    }
    IFX (X_ALL & ~X_CF) ANDI(s6, s6, 0xff);

    IFX (X_SF) {
        SRLI(s3, s6, 7);
        SET_FLAGS_NEZ(s3, F_SF, s4);
    }

    if (borrow_chain) {
        CALC_SUB_FLAGS(s5, s2, s6, s3, s4, 8);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s6, F_ZF, s4);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s6, s3, s4);
    }

    NAT_FLAGS_ENABLE_CARRY();
    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion) {
        if (dyn->insts[ninst].nat_flags_needsign) {
            SEXTB(s3, s1);
            SEXTB(s4, s2);
            NAT_FLAGS_OPS(s3, s4, s5, xZR);
        } else {
            NAT_FLAGS_OPS(s1, s2, s3, xZR);
        }
    }
}

// emit CMP8 instruction, from cmp s1, 0, using s3 and s4 as scratch
void emit_cmp8_0(dynarec_rv64_t* dyn, int ninst, int s1, int s3, int s4)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SB(s1, xEmu, offsetof(x64emu_t, op1));
        SB(xZR, xEmu, offsetof(x64emu_t, op2));
        SB(s1, xEmu, offsetof(x64emu_t, res));
        SET_DF(s3, d_cmp8);
    } else {
        SET_DFNONE();
    }

    IFX (X_SF) {
        SRLI(s3, s1, 7);
        SET_FLAGS_NEZ(s3, F_SF, s4);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s1, F_ZF, s4);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s1, s3, s4);
    }
    NAT_FLAGS_ENABLE_CARRY();
    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion) {
        if (dyn->insts[ninst].nat_flags_needsign) {
            SEXTB(s3, s1);
            NAT_FLAGS_OPS(s3, xZR, s4, xZR);
        } else {
            NAT_FLAGS_OPS(s1, xZR, s3, xZR);
        }
    }
}

// emit CMP16 instruction, from cmp s1, s2, using s3 and s4 as scratch
void emit_cmp16(dynarec_rv64_t* dyn, int ninst, int s1, int s2, int s3, int s4, int s5, int s6)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SH(s1, xEmu, offsetof(x64emu_t, op1));
        SH(s2, xEmu, offsetof(x64emu_t, op2));
        SET_DF(s4, d_cmp16);
    } else {
        SET_DFNONE();
    }

    const int borrow_chain = dyn->insts[ninst].x64.gen_flags & (X_AF | X_OF);
    if (borrow_chain) {
        NOT(s5, s1);
    } else IFX (X_CF) {
        if (s1 != s2) {
            emit_cmp_carry(dyn, ninst, s1, s2, s3);
        }
    }

    IFX_PENDOR0 {
        SUB(s6, s1, s2);
        SH(s6, xEmu, offsetof(x64emu_t, res));
    } else IFX (X_ALL & ~X_CF) {
        SUB(s6, s1, s2);
    }
    IFX (X_ALL & ~X_CF) ZEXTH(s6, s6);

    IFX (X_SF) {
        SRLI(s3, s6, 15);
        SET_FLAGS_NEZ(s3, F_SF, s4);
    }

    if (borrow_chain) {
        CALC_SUB_FLAGS(s5, s2, s6, s3, s4, 16);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s6, F_ZF, s4);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s6, s3, s4);
    }

    NAT_FLAGS_ENABLE_CARRY();
    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion) {
        if (dyn->insts[ninst].nat_flags_needsign) {
            SEXTH(s3, s1);
            SEXTH(s4, s2);
            NAT_FLAGS_OPS(s3, s4, s5, xZR);
        } else {
            NAT_FLAGS_OPS(s1, s2, s3, xZR);
        }
    }
}

// emit CMP16 instruction, from cmp s1, #0, using s3 and s4 as scratch
void emit_cmp16_0(dynarec_rv64_t* dyn, int ninst, int s1, int s3, int s4)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SH(s1, xEmu, offsetof(x64emu_t, op1));
        SH(xZR, xEmu, offsetof(x64emu_t, op2));
        SH(s1, xEmu, offsetof(x64emu_t, res));
        SET_DF(s3, d_cmp16);
    } else {
        SET_DFNONE();
    }
    IFX (X_SF) {
        SRLI(s3, s1, 15);
        SET_FLAGS_NEZ(s3, F_SF, s4);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s1, F_ZF, s4);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s1, s3, s4);
    }

    NAT_FLAGS_ENABLE_CARRY();
    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion) {
        if (dyn->insts[ninst].nat_flags_needsign) {
            SEXTH(s3, s1);
            NAT_FLAGS_OPS(s3, xZR, s4, xZR);
        } else {
            NAT_FLAGS_OPS(s1, xZR, s3, xZR);
        }
    }
}

// emit CMP32 instruction, from cmp s1, s2, using s3 and s4 as scratch
void emit_cmp32(dynarec_rv64_t* dyn, int ninst, rex_t rex, int s1, int s2, int s3, int s4, int s5, int s6)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SDxw(s1, xEmu, offsetof(x64emu_t, op1));
        SDxw(s2, xEmu, offsetof(x64emu_t, op2));
        SET_DF(s4, rex.w ? d_cmp64 : d_cmp32);
    } else {
        SET_DFNONE();
    }

    const int borrow_chain = dyn->insts[ninst].x64.gen_flags & (X_AF | X_OF);
    if (borrow_chain) {
        NOT(s5, s1);
    } else IFX (X_CF) {
        if (s1 != s2) {
            if (rex.w || (isUpper32Zero(dyn, ninst, s1) && isUpper32Zero(dyn, ninst, s2))) {
                emit_cmp_carry(dyn, ninst, s1, s2, s3);
            } else {
                SEXT_W(s3, s1);
                SEXT_W(s4, s2);
                emit_cmp_carry(dyn, ninst, s3, s4, s3);
            }
        }
    }

    IFX_PENDOR0 {
        SUBxw(s6, s1, s2);
        SDxw(s6, xEmu, offsetof(x64emu_t, res));
    } else IFX (X_ALL & ~X_CF) {
        SUBxw(s6, s1, s2);
    }

    IFX (X_SF) {
        SET_FLAGS_LTZ(s6, F_SF, s3, s4);
    }
    if (borrow_chain) {
        CALC_SUB_FLAGS(s5, s2, s6, s3, s4, rex.w ? 64 : 32);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s6, F_ZF, s4);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s6, s3, s4);
    }
    NAT_FLAGS_ENABLE_CARRY();
    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion) {
        if (rex.w)
            NAT_FLAGS_OPS(s1, s2, s3, s4);
        else {
            const int low_left = isUpper32Zero(dyn, ninst, s1);
            const int low_right = isUpper32Zero(dyn, ninst, s2);
            int op1 = s3;
            int op2 = s4;
            if (dyn->insts[ninst].nat_flags_needsign || (!cpuext.zba && !cpuext.xtheadbb && !low_left && !low_right)) {
                SEXT_W(s3, s1);
                SEXT_W(s4, s2);
            } else {
                if (low_left)
                    op1 = s1;
                else
                    ZEXTW2(s3, s1);
                if (low_right)
                    op2 = s2;
                else
                    ZEXTW2(s4, s2);
            }
            NAT_FLAGS_OPS(op1, op2, s5, s6);
        }
    }
}

// emit CMP32 instruction, from cmp s1, 0, using s3 and s4 as scratch
void emit_cmp32_0(dynarec_rv64_t* dyn, int ninst, rex_t rex, uint8_t nextop, int s1, int s3, int s4, int s5)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SD(s1, xEmu, offsetof(x64emu_t, op1));
        SD(xZR, xEmu, offsetof(x64emu_t, op2));
        SD(s1, xEmu, offsetof(x64emu_t, res));
        SET_DF(s4, rex.w ? d_cmp64 : d_cmp32);
    } else {
        SET_DFNONE();
    }

    IFX (X_SF) {
        if (rex.w) {
            SET_FLAGS_LTZ(s1, F_SF, s3, s4);
        } else {
            SRLIW(s3, s1, 31);
            SET_FLAGS_NEZ(s3, F_SF, s4);
        }
    }
    int res = s1;
    IFX (X_ZF | X_PF) {
        if (!rex.w && MODREG && !isUpper32Zero(dyn, ninst, s1)) {
            ZEXTW2(s5, s1);
            res = s5;
        }
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(res, F_ZF, s3);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, res, s3, s4);
    }
    NAT_FLAGS_ENABLE_CARRY();
    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion) {
        if (rex.w)
            NAT_FLAGS_OPS(s1, xZR, s3, xZR);
        else {
            if (dyn->insts[ninst].nat_flags_needsign) {
                SEXT_W(s3, s1);
                NAT_FLAGS_OPS(s3, xZR, s4, xZR);
            } else if (res == s5) { // zero-up'd case
                NAT_FLAGS_OPS(s5, xZR, s4, xZR);
            } else {
                ZEXTW2(s3, s1);
                NAT_FLAGS_OPS(s3, xZR, s4, xZR);
            }
        }
    }
}

// emit TEST8 instruction, from test s1, s2, using s3, s4 and s5 as scratch
void emit_test8(dynarec_rv64_t* dyn, int ninst, int s1, int s2, int s3, int s4, int s5)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SET_DF(s3, d_tst8);
    } else {
        SET_DFNONE();
    }

    if (s1 != s2) AND(s1, s1, s2); // res = s1 & s2

    IFX_PENDOR0 {
        SD(s1, xEmu, offsetof(x64emu_t, res));
    }

    IFX (X_SF) {
        SRLI(s4, s1, 7);
        SET_FLAGS_NEZ(s4, F_SF, s5);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s1, F_ZF, s5);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s1, s4, s5);
    }

    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion && dyn->insts[ninst].nat_flags_needsign) {
        SEXTB(s1, s1);
    }
    if (dyn->insts[ninst].nat_flags_fusion) NAT_FLAGS_OPS(s1, xZR, s3, xZR);
}

// emit TEST8 instruction, from test s1, c, using s3, s4 and s5 as scratch
void emit_test8c(dynarec_rv64_t* dyn, int ninst, int s1, uint8_t c, int s3, int s4, int s5)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SET_DF(s3, d_tst8);
    } else {
        SET_DFNONE();
    }

    ANDI(s3, s1, c); // res = s1 & c

    IFX_PENDOR0 {
        SD(s3, xEmu, offsetof(x64emu_t, res));
    }

    IFX (X_SF) {
        SRLI(s4, s3, 7);
        SET_FLAGS_NEZ(s4, F_SF, s5);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s3, F_ZF, s5);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s3, s4, s5);
    }

    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion && dyn->insts[ninst].nat_flags_needsign) {
        SEXTB(s3, s3);
    }
    if (dyn->insts[ninst].nat_flags_fusion) NAT_FLAGS_OPS(s3, xZR, xZR, xZR);
}

// emit TEST16 instruction, from test s1, s2, using s3, s4 and s5 as scratch
void emit_test16(dynarec_rv64_t* dyn, int ninst, int s1, int s2, int s3, int s4, int s5)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SET_DF(s3, d_tst16);
    } else {
        SET_DFNONE();
    }

    AND(s3, s1, s2); // res = s1 & s2

    IFX_PENDOR0 {
        SH(s3, xEmu, offsetof(x64emu_t, res));
    }

    IFX (X_SF) {
        SRLI(s4, s3, 15);
        SET_FLAGS_NEZ(s4, F_SF, s5);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s3, F_ZF, s5);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s3, s4, s5);
    }

    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion && dyn->insts[ninst].nat_flags_needsign) {
        SEXTH(s3, s3);
    }
    if (dyn->insts[ninst].nat_flags_fusion) NAT_FLAGS_OPS(s3, xZR, xZR, xZR);
}

// emit TEST32 instruction, from test s1, s2, using s3 and s4 as scratch
void emit_test32(dynarec_rv64_t* dyn, int ninst, rex_t rex, int s1, int s2, int s3, int s4, int s5)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SET_DF(s3, rex.w ? d_tst64 : d_tst32);
    } else {
        SET_DFNONE();
    }

    AND(s3, s1, s2); // res = s1 & s2

    IFX_PENDOR0 {
        SDxw(s3, xEmu, offsetof(x64emu_t, res));
    }

    IFX (X_SF | X_ZF) {
        if (!rex.w && !isUpper32Zero(dyn, ninst, s1) && !isUpper32Zero(dyn, ninst, s2)) ZEROUP(s3);
    }

    IFX (X_SF) {
        SRLI(s4, s3, rex.w ? 63 : 31);
        SET_FLAGS_NEZ(s4, F_SF, s5);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s3, F_ZF, s5);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s3, s4, s5);
    }

    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion && !rex.w) {
        if (dyn->insts[ninst].nat_flags_needsign) {
            SEXT_W(s3, s3);
        } else {
            IFX (X_SF | X_ZF) {
            } else
                ZEROUP(s3);
        }
    }
    if (dyn->insts[ninst].nat_flags_fusion) NAT_FLAGS_OPS(s3, xZR, xZR, xZR);
}

// emit TEST32 instruction, from test s1, s2, using s3 and s4 as scratch
void emit_test32c(dynarec_rv64_t* dyn, int ninst, rex_t rex, int s1, int64_t c, int s3, int s4, int s5)
{
    CLEAR_FLAGS();
    IFX_PENDOR0 {
        SET_DF(s3, rex.w ? d_tst64 : d_tst32);
    } else {
        SET_DFNONE();
    }

    if (c >= -2048 && c <= 2047) {
        ANDI(s3, s1, c);
    } else {
        MOV64xw(s3, c);
        AND(s3, s1, s3); // res = s1 & s2
    }

    IFX (X_SF | X_ZF) {
        if (!rex.w && c < 0) ZEROUP(s3);
    }

    IFX_PENDOR0 {
        SDxw(s3, xEmu, offsetof(x64emu_t, res));
    }

    IFX (X_SF) {
        SRLI(s4, s3, rex.w ? 63 : 31);
        SET_FLAGS_NEZ(s4, F_SF, s5);
    }
    IFX (X_ZF) {
        SET_FLAGS_EQZ(s3, F_ZF, s5);
    }
    IFX (X_PF) {
        emit_pf(dyn, ninst, s3, s4, s5);
    }

    NAT_FLAGS_ENABLE_SIGN();
    if (dyn->insts[ninst].nat_flags_fusion && !rex.w) {
        if (dyn->insts[ninst].nat_flags_needsign) {
            SEXT_W(s3, s3);
        } else {
            IFX (X_SF | X_ZF) {
            } else if (c < 0)
                ZEROUP(s3);
        }
    }
    if (dyn->insts[ninst].nat_flags_fusion) NAT_FLAGS_OPS(s3, xZR, xZR, xZR);
}
