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
#include "bitutils.h"

#include "rv64_printer.h"
#include "dynarec_rv64_private.h"
#include "dynarec_rv64_functions.h"
#include "../dynarec_helper.h"
#include "emu/x64compstrings.h"

uintptr_t dynarec64_660F38(dynarec_rv64_t* dyn, uintptr_t addr, uint8_t opcode, uintptr_t ip, int ninst, rex_t rex, int* ok, int* need_epilog)
{
    (void)ip;
    (void)need_epilog;

    uint8_t nextop, u8, s8, tmp8u;
    int32_t i32;
    uint8_t gd, ed;
    uint8_t wback, wb1, wb2, gback;
    uint8_t eb1, eb2;
    int64_t j64;
    uint64_t tmp64u, tmp64u2;
    int v0, v1;
    int v2;
    int q0, q1;
    int d0, d1, d2;
    int64_t fixedaddress, gdoffset;
    int unscaled;

    MAYUSE(d0);
    MAYUSE(d1);
    MAYUSE(v2);
    MAYUSE(q0);
    MAYUSE(q1);
    MAYUSE(eb1);
    MAYUSE(eb2);
    MAYUSE(j64);

    static const int8_t round_round[] = { RD_RNE, RD_RDN, RD_RUP, RD_RTZ };

    switch (opcode) {
        case 0x38: // SSSE3 opcodes
            nextop = F8;
            switch (nextop) {
                case 0x00:
                    INST_NAME("PSHUFB Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 15);

                    ADDI(x5, xEmu, offsetof(x64emu_t, scratch));

                    // preserve gd
                    LD(x3, gback, gdoffset + 0);
                    LD(x4, gback, gdoffset + 8);
                    SD(x3, x5, 0);
                    SD(x4, x5, 8);

                    for (int i = 0; i < 16; ++i) {
                        LBU(x3, wback, fixedaddress + i);
                        ANDI(x4, x3, 128);
                        BEQZ(x4, 4 + 4 * 2);
                        SB(xZR, gback, gdoffset + i);
                        J(4 + 4 * 4); // continue
                        ANDI(x4, x3, 15);
                        ADD(x4, x4, x5);
                        LBU(x4, x4, 0);
                        SB(x4, gback, gdoffset + i);
                    }
                    break;
                case 0x01:
                    INST_NAME("PHADDW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    for (int i = 0; i < 4; ++i) {
                        // GX->sw[i] = GX->sw[i*2+0]+GX->sw[i*2+1];
                        LH(x3, gback, gdoffset + 2 * (i * 2 + 0));
                        LH(x4, gback, gdoffset + 2 * (i * 2 + 1));
                        ADDW(x3, x3, x4);
                        SH(x3, gback, gdoffset + 2 * i);
                    }
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        // GX->q[1] = GX->q[0];
                        LD(x3, gback, gdoffset + 0);
                        SD(x3, gback, gdoffset + 8);
                    } else {
                        GETEX(x2, 0, 14);
                        for (int i = 0; i < 4; ++i) {
                            // GX->sw[4+i] = EX->sw[i*2+0] + EX->sw[i*2+1];
                            LH(x3, wback, fixedaddress + 2 * (i * 2 + 0));
                            LH(x4, wback, fixedaddress + 2 * (i * 2 + 1));
                            ADDW(x3, x3, x4);
                            SH(x3, gback, gdoffset + 2 * (4 + i));
                        }
                    }
                    break;
                case 0x02:
                    INST_NAME("PHADDD Gx, Ex");
                    nextop = F8;
                    GETGX();
                    // GX->sd[0] += GX->sd[1];
                    LW(x3, gback, gdoffset + 0 * 4);
                    LW(x4, gback, gdoffset + 1 * 4);
                    ADDW(x3, x3, x4);
                    SW(x3, gback, gdoffset + 0 * 4);
                    // GX->sd[1] = GX->sd[2] + GX->sd[3];
                    LW(x3, gback, gdoffset + 2 * 4);
                    LW(x4, gback, gdoffset + 3 * 4);
                    ADDW(x3, x3, x4);
                    SW(x3, gback, gdoffset + 1 * 4);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        // GX->q[1] = GX->q[0];
                        LD(x3, gback, gdoffset + 0);
                        SD(x3, gback, gdoffset + 8);
                    } else {
                        GETEX(x2, 0, 12);
                        // GX->sd[2] = EX->sd[0] + EX->sd[1];
                        LW(x3, wback, fixedaddress + 0 * 4);
                        LW(x4, wback, fixedaddress + 1 * 4);
                        ADDW(x3, x3, x4);
                        SW(x3, gback, gdoffset + 2 * 4);
                        // GX->sd[3] = EX->sd[2] + EX->sd[3];
                        LW(x3, wback, fixedaddress + 2 * 4);
                        LW(x4, wback, fixedaddress + 3 * 4);
                        ADDW(x3, x3, x4);
                        SW(x3, gback, gdoffset + 3 * 4);
                    }
                    break;
                case 0x03:
                    INST_NAME("PHADDSW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    MOV64x(x6, -32768);
                    MOV32w(x7, 0x7FFF);
                    for (int i = 0; i < 4; ++i) {
                        // tmp32s = GX->sw[i*2+0]+GX->sw[i*2+1];
                        // GX->sw[i] = sat(tmp32s);
                        LH(x3, gback, gdoffset + 2 * (i * 2 + 0));
                        LH(x4, gback, gdoffset + 2 * (i * 2 + 1));
                        ADDW(x3, x3, x4);
                        SATw(x3, x6, x7);
                        SH(x3, gback, gdoffset + i * 2);
                    }
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        // GX->q[1] = GX->q[0];
                        LD(x3, gback, gdoffset + 0);
                        SD(x3, gback, gdoffset + 8);
                    } else {
                        GETEX(x2, 0, 14);
                        for (int i = 0; i < 4; ++i) {
                            // tmp32s = EX->sw[i*2+0] + EX->sw[i*2+1];
                            // GX->sw[4+i] = sat(tmp32s);
                            LH(x3, wback, fixedaddress + 2 * (i * 2 + 0));
                            LH(x4, wback, fixedaddress + 2 * (i * 2 + 1));
                            ADDW(x3, x3, x4);
                            SATw(x3, x6, x7);
                            SH(x3, gback, gdoffset + 2 * (4 + i));
                        }
                    }
                    break;
                case 0x04:
                    INST_NAME("PMADDUBSW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 15);
                    MOV64x(x6, -32768);
                    MOV32w(x7, 0x7FFF);
                    for (int i = 0; i < 8; ++i) {
                        LBU(x3, gback, gdoffset + i * 2);
                        LB(x4, wback, fixedaddress + i * 2);
                        MUL(x1, x3, x4);
                        LBU(x3, gback, gdoffset + i * 2 + 1);
                        LB(x4, wback, fixedaddress + i * 2 + 1);
                        MUL(x3, x3, x4);
                        ADD(x3, x3, x1);
                        SATw(x3, x6, x7);
                        SH(x3, gback, gdoffset + i * 2);
                    }
                    break;
                case 0x05:
                    INST_NAME("PHSUBW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    for (int i = 0; i < 4; ++i) {
                        // GX->sw[i] = GX->sw[i*2+0] - GX->sw[i*2+1];
                        LH(x3, gback, gdoffset + 2 * (i * 2 + 0));
                        LH(x4, gback, gdoffset + 2 * (i * 2 + 1));
                        SUBW(x3, x3, x4);
                        SH(x3, gback, gdoffset + 2 * i);
                    }
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        // GX->q[1] = GX->q[0];
                        LD(x3, gback, gdoffset + 0);
                        SD(x3, gback, gdoffset + 8);
                    } else {
                        GETEX(x2, 0, 14);
                        for (int i = 0; i < 4; ++i) {
                            // GX->sw[4+i] = EX->sw[i*2+0] - EX->sw[i*2+1];
                            LH(x3, wback, fixedaddress + 2 * (i * 2 + 0));
                            LH(x4, wback, fixedaddress + 2 * (i * 2 + 1));
                            SUBW(x3, x3, x4);
                            SH(x3, gback, gdoffset + 2 * (4 + i));
                        }
                    }
                    break;
                case 0x06:
                    INST_NAME("PHSUBD Gx, Ex");
                    nextop = F8;
                    GETGX();
                    // GX->sd[0] -= GX->sd[1];
                    LW(x3, gback, gdoffset + 0 * 4);
                    LW(x4, gback, gdoffset + 1 * 4);
                    SUBW(x3, x3, x4);
                    SW(x3, gback, gdoffset + 0 * 4);
                    // GX->sd[1] = GX->sd[2] - GX->sd[3];
                    LW(x3, gback, gdoffset + 2 * 4);
                    LW(x4, gback, gdoffset + 3 * 4);
                    SUBW(x3, x3, x4);
                    SW(x3, gback, gdoffset + 1 * 4);
                    if (MODREG && gd == ((nextop & 7) + (rex.b << 3))) {
                        // GX->q[1] = GX->q[0];
                        LD(x3, gback, gdoffset + 0);
                        SD(x3, gback, gdoffset + 8);
                    } else {
                        GETEX(x2, 0, 12);
                        // GX->sd[2] = EX->sd[0] - EX->sd[1];
                        LW(x3, wback, fixedaddress + 0 * 4);
                        LW(x4, wback, fixedaddress + 1 * 4);
                        SUBW(x3, x3, x4);
                        SW(x3, gback, gdoffset + 2 * 4);
                        // GX->sd[3] = EX->sd[2] - EX->sd[3];
                        LW(x3, wback, fixedaddress + 2 * 4);
                        LW(x4, wback, fixedaddress + 3 * 4);
                        SUBW(x3, x3, x4);
                        SW(x3, gback, gdoffset + 3 * 4);
                    }
                    break;
                case 0x07:
                    INST_NAME("PHSUBSW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    MOV64x(x6, -32768);
                    MOV32w(x7, 0x7FFF);
                    for (int i = 0; i < 4; ++i) {
                        LH(x3, gback, gdoffset + 2 * (i * 2 + 0));
                        LH(x4, gback, gdoffset + 2 * (i * 2 + 1));
                        SUBW(x3, x3, x4);
                        SATw(x3, x6, x7);
                        SH(x3, gback, gdoffset + 2 * i);
                    }
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        LD(x3, gback, gdoffset + 0);
                        SD(x3, gback, gdoffset + 8);
                    } else {
                        GETEX(x2, 0, 14);
                        for (int i = 0; i < 4; ++i) {
                            LH(x3, wback, fixedaddress + 2 * (i * 2 + 0));
                            LH(x4, wback, fixedaddress + 2 * (i * 2 + 1));
                            SUBW(x3, x3, x4);
                            SATw(x3, x6, x7);
                            SH(x3, gback, gdoffset + 2 * (4 + i));
                        }
                    }
                    break;
                case 0x08:
                    INST_NAME("PSIGNB Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 15);
                    for (int i = 0; i < 16; ++i) {
                        LB(x3, gback, gdoffset + i);
                        LB(x4, wback, fixedaddress + i);
                        SLT(x1, xZR, x4);
                        SRAI(x5, x4, 63);
                        OR(x1, x1, x5);
                        MUL(x3, x1, x3);
                        SB(x3, gback, gdoffset + i);
                    }
                    break;
                case 0x09:
                    INST_NAME("PSIGNW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 14);
                    for (int i = 0; i < 8; ++i) {
                        LH(x3, gback, gdoffset + i * 2);
                        LH(x4, wback, fixedaddress + i * 2);
                        SLT(x1, xZR, x4);
                        SRAI(x5, x4, 63);
                        OR(x1, x1, x5);
                        MUL(x3, x1, x3);
                        SH(x3, gback, gdoffset + i * 2);
                    }
                    break;
                case 0x0A:
                    INST_NAME("PSIGND Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    for (int i = 0; i < 4; ++i) {
                        LW(x3, gback, gdoffset + i * 4);
                        LW(x4, wback, fixedaddress + i * 4);
                        SLT(x1, xZR, x4);
                        SRAI(x5, x4, 63);
                        OR(x1, x1, x5);
                        MUL(x3, x1, x3);
                        SW(x3, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x0B:
                    INST_NAME("PMULHRSW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 14);
                    for (int i = 0; i < 8; ++i) {
                        LH(x3, gback, gdoffset + i * 2);
                        LH(x4, wback, fixedaddress + i * 2);
                        MUL(x3, x3, x4);
                        SRAI(x3, x3, 14);
                        ADDI(x3, x3, 1);
                        SRAI(x3, x3, 1);
                        SH(x3, gback, gdoffset + i * 2);
                    }
                    break;
                case 0x10:
                    INST_NAME("PBLENDVB Gx,Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 15);
                    simd_forget_fp_reg(dyn, ninst, x6, 0); // forget xmm[0]
                    for (int i = 0; i < 16; ++i) {
                        LB(x3, xEmu, XMMOFF(0) + i);
                        BGE(x3, xZR, 12); // continue
                        LBU(x3, wback, fixedaddress + i);
                        SB(x3, gback, gdoffset + i);
                        // continue
                    }
                    break;
                case 0x14:
                    INST_NAME("PBLENDVPS Gx,Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    simd_forget_fp_reg(dyn, ninst, x6, 0);
                    for (int i = 0; i < 4; ++i) {
                        LW(x3, xEmu, XMMOFF(0) + i * 4);
                        BGE(x3, xZR, 4 + 4 * 2);
                        LWU(x3, wback, fixedaddress + i * 4);
                        SW(x3, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x15:
                    INST_NAME("PBLENDVPD Gx,Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 8);
                    simd_forget_fp_reg(dyn, ninst, x6, 0);
                    for (int i = 0; i < 2; ++i) {
                        LD(x3, xEmu, XMMOFF(0) + i * 8);
                        BGE(x3, xZR, 4 + 4 * 2);
                        LD(x3, wback, fixedaddress + i * 8);
                        SD(x3, gback, gdoffset + i * 8);
                    }
                    break;
                case 0x17:
                    INST_NAME("PTEST Gx, Ex");
                    nextop = F8;
                    SETFLAGS(X_ALL, SF_SET_NODF, NAT_FLAGS_NOFUSION);
                    GETGX();
                    GETEX(x1, 0, 8);
                    CLEAR_FLAGS();
                    SET_DFNONE();
                    IFX (X_ZF | X_CF) {
                        LD(x2, wback, fixedaddress + 0);
                        LD(x3, wback, fixedaddress + 8);
                        LD(x4, gback, gdoffset + 0);
                        LD(x5, gback, gdoffset + 8);

                        IFX (X_ZF) {
                            AND(x6, x4, x2);
                            AND(x7, x5, x3);
                            OR(x6, x6, x7);
                            SET_FLAGS_EQZ(x6, F_ZF, x7);
                        }
                        IFX (X_CF) {
                            NOT(x4, x4);
                            NOT(x5, x5);
                            AND(x6, x4, x2);
                            AND(x7, x5, x3);
                            OR(x6, x6, x7);
                            SET_FLAGS_EQZ(x6, F_CF, x7);
                        }
                    }
                    break;

                case 0x1C:
                    INST_NAME("PABSB Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 15);
                    for (int i = 0; i < 16; ++i) {
                        LB(x4, wback, fixedaddress + i);
                        BGE(x4, xZR, 4 + 4);
                        NEG(x4, x4);
                        SB(x4, gback, gdoffset + i);
                    }
                    break;
                case 0x1D:
                    INST_NAME("PABSW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 14);
                    for (int i = 0; i < 8; ++i) {
                        LH(x4, wback, fixedaddress + i * 2);
                        BGE(x4, xZR, 4 + 4);
                        NEG(x4, x4);
                        SH(x4, gback, gdoffset + i * 2);
                    }
                    break;
                case 0x1E:
                    INST_NAME("PABSD Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    for (int i = 0; i < 4; ++i) {
                        LW(x4, wback, fixedaddress + i * 4);
                        BGE(x4, xZR, 4 + 4);
                        NEG(x4, x4);
                        SW(x4, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x20:
                    INST_NAME("PMOVSXBW Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 7);
                    for (int i = 7; i >= 0; --i) {
                        // GX->sw[i] = EX->sb[i];
                        LB(x3, wback, fixedaddress + i);
                        SH(x3, gback, gdoffset + i * 2);
                    }
                    break;
                case 0x21:
                    INST_NAME("PMOVSXBD Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 3);
                    for (int i = 3; i >= 0; --i) {
                        // GX->sd[i] = EX->sb[i];
                        LB(x3, wback, fixedaddress + i);
                        SW(x3, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x22:
                    INST_NAME("PMOVSXBQ Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 1);
                    for (int i = 1; i >= 0; --i) {
                        // GX->sq[i] = EX->sb[i];
                        LB(x3, wback, fixedaddress + i);
                        SD(x3, gback, gdoffset + i * 8);
                    }
                    break;
                case 0x23:
                    INST_NAME("PMOVSXWD Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 6);
                    for (int i = 3; i >= 0; --i) {
                        // GX->sd[i] = EX->sw[i];
                        LH(x3, wback, fixedaddress + i * 2);
                        SW(x3, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x24:
                    INST_NAME("PMOVSXWQ Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 2);
                    for (int i = 1; i >= 0; --i) {
                        // GX->sq[i] = EX->sw[i];
                        LH(x3, wback, fixedaddress + i * 2);
                        SD(x3, gback, gdoffset + i * 8);
                    }
                    break;
                case 0x25:
                    INST_NAME("PMOVSXDQ Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 4);
                    for (int i = 1; i >= 0; --i) {
                        // GX->sq[i] = EX->sd[i];
                        LW(x4, wback, fixedaddress + i * 4);
                        SD(x4, gback, gdoffset + i * 8);
                    }
                    break;
                case 0x28:
                    INST_NAME("PMULDQ Gx, Ex");
                    nextop = F8;
                    GETEX(x2, 0, 8);
                    GETGX();
                    for (int i = 1; i >= 0; --i) {
                        LW(x3, wback, fixedaddress + i * 8);
                        LW(x4, gback, gdoffset + i * 8);
                        MUL(x3, x3, x4);
                        SD(x3, gback, gdoffset + i * 8);
                    }
                    break;
                case 0x29:
                    INST_NAME("PCMPEQQ Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 8);
                    SSE_LOOP_Q(x3, x4, XOR(x3, x3, x4); SNEZ(x3, x3); ADDI(x3, x3, -1));
                    break;
                case 0x2B:
                    INST_NAME("PACKUSDW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    MOV32w(x5, 0xFFFF);
                    for (int i = 0; i < 4; ++i) {
                        LW(x3, gback, gdoffset + i * 4);
                        SATUw(x3, x5);
                        SH(x3, gback, gdoffset + i * 2);
                    }
                    if (MODREG && gd == ed) {
                        LD(x3, gback, gdoffset + 0);
                        SD(x3, gback, gdoffset + 8);
                    } else
                        for (int i = 0; i < 4; ++i) {
                            LW(x3, wback, fixedaddress + i * 4);
                            SATUw(x3, x5);
                            SH(x3, gback, gdoffset + 8 + i * 2);
                        }
                    break;

                case 0x30:
                    INST_NAME("PMOVZXBW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 7);
                    for (int i = 7; i >= 0; --i) {
                        LBU(x3, wback, fixedaddress + i);
                        SH(x3, gback, gdoffset + i * 2);
                    }
                    break;
                case 0x31:
                    INST_NAME("PMOVZXBD Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 3);
                    for (int i = 3; i >= 0; --i) {
                        LBU(x3, wback, fixedaddress + i);
                        SW(x3, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x32:
                    INST_NAME("PMOVZXBQ Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 2);
                    for (int i = 1; i >= 0; --i) {
                        LBU(x3, wback, fixedaddress + i);
                        SD(x3, gback, gdoffset + i * 8);
                    }
                    break;
                case 0x33:
                    INST_NAME("PMOVZXWD Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 6);
                    for (int i = 3; i >= 0; --i) {
                        LHU(x3, wback, fixedaddress + i * 2);
                        SW(x3, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x34:
                    INST_NAME("PMOVZXWQ Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 2);
                    for (int i = 1; i >= 0; --i) {
                        LHU(x3, wback, fixedaddress + i * 2);
                        SD(x3, gback, gdoffset + i * 8);
                    }
                    break;
                case 0x35:
                    INST_NAME("PMOVZXDQ Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 4);
                    for (int i = 1; i >= 0; --i) {
                        LWU(x3, wback, fixedaddress + i * 4);
                        SD(x3, gback, gdoffset + i * 8);
                    }
                    break;
                case 0x37:
                    INST_NAME("PCMPGTQ Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 8);
                    SSE_LOOP_Q(x3, x4, SLT(x4, x4, x3); NEG(x3, x4));
                    break;
                case 0x38:
                    INST_NAME("PMINSB Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 15);
                    for (int i = 0; i < 16; ++i) {
                        LB(x3, gback, gdoffset + i);
                        LB(x4, wback, fixedaddress + i);
                        if (cpuext.zbb)
                            MIN(x4, x3, x4);
                        else
                            BLT(x3, x4, 4 + 4);
                        SB(x4, gback, gdoffset + i);
                    }
                    break;
                case 0x39:
                    INST_NAME("PMINSD Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    for (int i = 0; i < 4; ++i) {
                        LW(x3, gback, gdoffset + i * 4);
                        LW(x4, wback, fixedaddress + i * 4);
                        if (cpuext.zbb)
                            MIN(x4, x3, x4);
                        else
                            BLT(x3, x4, 4 + 4);
                        SW(x4, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x3A:
                    INST_NAME("PMINUW Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 14);
                    for (int i = 0; i < 8; ++i) {
                        LHU(x3, gback, gdoffset + i * 2);
                        LHU(x4, wback, fixedaddress + i * 2);
                        if (cpuext.zbb)
                            MINU(x4, x3, x4);
                        else
                            BLTU(x3, x4, 4 + 4);
                        SH(x4, gback, gdoffset + i * 2);
                    }
                    break;
                case 0x3B:
                    INST_NAME("PMINUD Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    for (int i = 0; i < 4; ++i) {
                        LWU(x3, gback, gdoffset + i * 4);
                        LWU(x4, wback, fixedaddress + i * 4);
                        if (cpuext.zbb)
                            MINU(x4, x3, x4);
                        else
                            BLTU(x3, x4, 4 + 4);
                        SW(x4, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x3C:
                    INST_NAME("PMAXSB Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 15);
                    for (int i = 0; i < 16; ++i) {
                        LB(x3, gback, gdoffset + i);
                        LB(x4, wback, fixedaddress + i);
                        if (cpuext.zbb)
                            MAX(x4, x3, x4);
                        else
                            BLT(x4, x3, 4 + 4);
                        SB(x4, gback, gdoffset + i);
                    }
                    break;
                case 0x3D:
                    INST_NAME("PMAXSD Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    for (int i = 0; i < 4; ++i) {
                        LW(x3, gback, gdoffset + i * 4);
                        LW(x4, wback, fixedaddress + i * 4);
                        if (cpuext.zbb)
                            MAX(x4, x3, x4);
                        else
                            BLT(x4, x3, 4 + 4);
                        SW(x4, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x3E:
                    INST_NAME("PMAXUW Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 14);
                    for (int i = 0; i < 8; ++i) {
                        LHU(x3, gback, gdoffset + i * 2);
                        LHU(x4, wback, fixedaddress + i * 2);
                        if (cpuext.zbb)
                            MAXU(x4, x3, x4);
                        else
                            BLTU(x4, x3, 4 + 4);
                        SH(x4, gback, gdoffset + i * 2);
                    }
                    break;
                case 0x3F:
                    INST_NAME("PMAXUD Gx, Ex"); // SSE4 opcode!
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    for (int i = 0; i < 4; ++i) {
                        LWU(x3, gback, gdoffset + i * 4);
                        LWU(x4, wback, fixedaddress + i * 4);
                        if (cpuext.zbb)
                            MAXU(x4, x3, x4);
                        else
                            BLTU(x4, x3, 4 + 4);
                        SW(x4, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x40:
                    INST_NAME("PMULLD Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 12);
                    for (int i = 0; i < 4; ++i) {
                        LW(x3, gback, gdoffset + i * 4);
                        LW(x4, wback, fixedaddress + i * 4);
                        MUL(x3, x3, x4);
                        SW(x3, gback, gdoffset + i * 4);
                    }
                    break;
                case 0x41:
                    INST_NAME("PHMINPOSUW Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 15);
                    LHU(x3, wback, fixedaddress);
                    ADDI(x4, xZR, 0);
                    for (int i = 1; i < 8; ++i) {
                        LHU(x5, wback, fixedaddress + 2 * i);
                        BGEU(x5, x3, 4 + 4 + 4);
                        MV(x3, x5);
                        ADDI(x4, xZR, i);
                    }
                    SH(x3, gback, gdoffset);
                    SH(x4, gback, gdoffset + 2);
                    SW(xZR, gback, gdoffset + 4);
                    SD(xZR, gback, gdoffset + 8);
                    break;
                case 0xDB:
                    INST_NAME("AESIMC Gx, Ex"); // AES-NI
                    nextop = F8;
                    if (cpuext.zvkned) {
                        SET_ELEMENT_WIDTH(x1, VECTOR_SEW32);
                        GETGX_vector(v0, 1, VECTOR_SEW32);
                        GETEX_vector(v1, 0, 0, VECTOR_SEW32);
                        v2 = vpu_get_scratch(dyn);
                        MOV32w(x4, 0x63636363);
                        VMV_V_X(v2, x4);
                        VAESDM_VV(v2, v1);
                        VMV_V_V(v0, v2);
                        break;
                    }
                    GETGX();
                    GETEX(x2, 0, 8);
                    SSE_LOOP_MV_Q(x3);
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    MOV32w(x1, gd);
                    CALL(const_native_aesimc, -1, x1, 0);
                    break;
                case 0xDC:
                    INST_NAME("AESENC Gx, Ex"); // AES-NI
                    nextop = F8;
                    if (cpuext.zvkned) {
                        SET_ELEMENT_WIDTH(x1, VECTOR_SEW32);
                        GETGX_vector(v0, 1, VECTOR_SEW32);
                        GETEX_vector(v1, 0, 0, VECTOR_SEW32);
                        VAESEM_VV(v0, v1);
                        break;
                    }
                    GETG;
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        LD(x3, xEmu, XMMOFF(gd) + 0);
                        SD(x3, xEmu, offsetof(x64emu_t, scratch) + 0);
                        LD(x3, xEmu, XMMOFF(gd) + 8);
                        SD(x3, xEmu, offsetof(x64emu_t, scratch) + 8);
                    }
                    MOV32w(x1, gd);
                    CALL(const_native_aese, -1, x1, 0);
                    GETGX();
                    GETEX(x2, 0, 8);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        wback = xEmu;
                        fixedaddress = offsetof(x64emu_t, scratch);
                    }
                    SSE_LOOP_Q(x3, x4, XOR(x3, x3, x4));
                    break;
                case 0xDD:
                    INST_NAME("AESENCLAST Gx, Ex"); // AES-NI
                    nextop = F8;
                    if (cpuext.zvkned) {
                        SET_ELEMENT_WIDTH(x1, VECTOR_SEW32);
                        GETGX_vector(v0, 1, VECTOR_SEW32);
                        GETEX_vector(v1, 0, 0, VECTOR_SEW32);
                        VAESEF_VV(v0, v1);
                        break;
                    }
                    GETG;
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        LD(x3, xEmu, XMMOFF(gd) + 0);
                        SD(x3, xEmu, offsetof(x64emu_t, scratch) + 0);
                        LD(x3, xEmu, XMMOFF(gd) + 8);
                        SD(x3, xEmu, offsetof(x64emu_t, scratch) + 8);
                    }
                    MOV32w(x1, gd);
                    CALL(const_native_aeselast, -1, x1, 0);
                    GETGX();
                    GETEX(x2, 0, 8);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        wback = xEmu;
                        fixedaddress = offsetof(x64emu_t, scratch);
                    }
                    SSE_LOOP_Q(x3, x4, XOR(x3, x3, x4));
                    break;
                case 0xDE:
                    INST_NAME("AESDEC Gx, Ex"); // AES-NI
                    nextop = F8;
                    if (cpuext.zvkned) {
                        SET_ELEMENT_WIDTH(x1, VECTOR_SEW32);
                        GETGX_vector(v0, 1, VECTOR_SEW32);
                        GETEX_vector(v1, 0, 0, VECTOR_SEW32);
                        int state = v0;
                        if (v0 == v1) {
                            state = vpu_get_scratch(dyn);
                            VMV_V_V(state, v0);
                        }
                        v2 = vpu_get_scratch(dyn);
                        VMV_V_I(v2, 0);
                        VAESDM_VV(state, v2);
                        VXOR_VV(v0, state, v1, VECTOR_UNMASKED);
                        break;
                    }
                    GETG;
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        LD(x3, xEmu, XMMOFF(gd) + 0);
                        SD(x3, xEmu, offsetof(x64emu_t, scratch) + 0);
                        LD(x3, xEmu, XMMOFF(gd) + 8);
                        SD(x3, xEmu, offsetof(x64emu_t, scratch) + 8);
                    }
                    MOV32w(x1, gd);
                    CALL(const_native_aesd, -1, x1, 0);
                    GETGX();
                    GETEX(x2, 0, 8);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        wback = xEmu;
                        fixedaddress = offsetof(x64emu_t, scratch);
                    }
                    SSE_LOOP_Q(x3, x4, XOR(x3, x3, x4));
                    break;

                case 0xDF:
                    INST_NAME("AESDECLAST Gx, Ex"); // AES-NI
                    nextop = F8;
                    if (cpuext.zvkned) {
                        SET_ELEMENT_WIDTH(x1, VECTOR_SEW32);
                        GETGX_vector(v0, 1, VECTOR_SEW32);
                        GETEX_vector(v1, 0, 0, VECTOR_SEW32);
                        VAESDF_VV(v0, v1);
                        break;
                    }
                    GETG;
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        LD(x3, xEmu, XMMOFF(gd) + 0);
                        SD(x3, xEmu, offsetof(x64emu_t, scratch) + 0);
                        LD(x3, xEmu, XMMOFF(gd) + 8);
                        SD(x3, xEmu, offsetof(x64emu_t, scratch) + 8);
                    }
                    MOV32w(x1, gd);
                    CALL(const_native_aesdlast, -1, x1, 0);
                    GETGX();
                    GETEX(x2, 0, 8);
                    if (MODREG && gd == (nextop & 7) + (rex.b << 3)) {
                        wback = xEmu;
                        fixedaddress = offsetof(x64emu_t, scratch);
                    }
                    SSE_LOOP_Q(x3, x4, XOR(x3, x3, x4));
                    break;
                case 0xF6:
                    INST_NAME("ADCX Gd, Ed");
                    nextop = F8;
                    READFLAGS(X_CF);
                    SETFLAGS(X_CF, SF_SUBSET, NAT_FLAGS_NOFUSION);
                    GETGD;
                    GETED(0);
                    ANDI(x3, xFlags, 1 << F_CF);
                    IFX (X_CF) {
                        if (rex.w) {
                            ADD(x4, gd, ed);
                            SLTU(x5, x4, gd);
                            ADD(gd, x4, x3);
                            SLTU(x6, gd, x4);
                            OR(x5, x5, x6);
                        } else {
                            if (MODREG) {
                                ZEXTW2(x5, ed);
                                ed = x5;
                            }
                            if (cpuext.zba) {
                                ADDUW(x4, gd, ed);
                            } else {
                                ZEXTW2(x4, gd);
                                ADD(x4, x4, ed);
                            }
                            ADD(x4, x4, x3);
                            SRLI(x5, x4, 32);
                            ZEXTW2(gd, x4);
                        }
                        ANDI(xFlags, xFlags, ~(1 << F_CF));
                        OR(xFlags, xFlags, x5);
                    } else {
                        ADDxw(x5, gd, ed);
                        ADDxw(gd, x5, x3);
                        if (!rex.w) ZEROUP(gd);
                    }
                    break;
                case 0xF0:
                    INST_NAME("MOVBE Gw, Ew");
                    nextop = F8;
                    GETGD;
                    SMREAD();
                    addr = geted(dyn, addr, ninst, nextop, &ed, x3, x2, &fixedaddress, rex, NULL, 1, 0);
                    LHU(x1, ed, fixedaddress);
                    if (cpuext.zbb) {
                        REV8(x1, x1);
                        SRLI(x1, x1, 48);
                    } else if (cpuext.xtheadbb) {
                        TH_REVW(x1, x1);
                        SRLI(x1, x1, 16);
                    } else {
                        ANDI(x2, x1, 0xff);
                        SLLI(x2, x2, 8);
                        SRLI(x1, x1, 8);
                        OR(x1, x1, x2);
                    }
                    MOV64x(x2, 0xFFFFFFFFFFFF0000);
                    AND(gd, gd, x2);
                    OR(gd, gd, x1);
                    break;
                case 0xF1:
                    INST_NAME("MOVBE Ew, Gw");
                    nextop = F8;
                    GETGD;
                    addr = geted(dyn, addr, ninst, nextop, &wback, x3, x2, &fixedaddress, rex, NULL, 1, 0);
                    if (cpuext.zbb) {
                        REV8(x1, gd);
                        SRLI(x1, x1, 48);
                    } else if (cpuext.xtheadbb) {
                        TH_REVW(x1, gd);
                        SRLI(x1, x1, 16);
                    } else {
                        ANDI(x1, gd, 0xff);
                        SLLI(x1, x1, 8);
                        SRLI(x2, gd, 8);
                        ANDI(x2, x2, 0xff);
                        OR(x1, x1, x2);
                    }
                    SH(x1, wback, fixedaddress);
                    SMWRITE();
                    break;
                case 0x2A:
                    INST_NAME("MOVNTDQA Gx, Ex");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 0, 16);
                    LD(x3, wback, fixedaddress + 0);
                    LD(x4, wback, fixedaddress + 8);
                    SD(x3, gback, gdoffset + 0);
                    SD(x4, gback, gdoffset + 8);
                    break;
                default:
                    DEFAULT;
            }
            break;
        case 0x3A: // these are some more SSSE3+ opcodes
            opcode = F8;
            switch (opcode) {
                case 0x08:
                    INST_NAME("ROUNDPS Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 12);
                    u8 = F8;
                    if (cpuext.zfa) {
                        d0 = fpu_get_scratch(dyn);
                        if (BOX64ENV(dynarec_fastnan)) {
                            for (int i = 0; i < 4; ++i) {
                                FLW(d0, wback, fixedaddress + i * 4);
                                FROUNDS(d0, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                                FSW(d0, gback, gdoffset + i * 4);
                            }
                        } else {
                            d1 = fpu_get_scratch(dyn);
                            if (fixedaddress)
                                ADDI(x1, wback, fixedaddress);
                            else
                                MV(x1, wback);
                            ADDI(x2, gback, gdoffset);
                            MOV32w(x6, 4);
                            MARK;
                            FLW(d0, x1, 0);
                            FROUNDS(d1, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                            FEQS(x4, d0, d0);
                            BNEZ_MARK2(x4);
                            FMVXW(x4, d0);
                            BSETI(x4, x4, 22, x5);
                            FMVWX(d1, x4);
                            MARK2;
                            FSW(d1, x2, 0);
                            ADDI(x1, x1, 4);
                            ADDI(x2, x2, 4);
                            ADDI(x6, x6, -1);
                            BNEZ(x6, GETMARK - (dyn->native_size));
                        }
                        break;
                    }
                    d0 = fpu_get_scratch(dyn);
                    d1 = fpu_get_scratch(dyn);
                    d2 = fpu_get_scratch(dyn);
                    v1 = fpu_get_scratch(dyn);
                    MOV64x(x3, 1ULL << __FLT_MANT_DIG__);
                    FCVTSW(d1, x3, RD_RTZ);
                    if (fixedaddress)
                        ADDI(x1, wback, fixedaddress);
                    else
                        MV(x1, wback);
                    ADDI(x2, gback, gdoffset);
                    MOV32w(x6, 4);
                    MARK; // loop over the 4 dwords
                    FLW(d0, x1, 0);
                    FABSS(v1, d0);
                    FLTS(x3, v1, d1);
                    FEQS(x4, d0, d0);
                    AND(x3, x3, x4);
                    BNEZ_MARK2(x3);
                    FEQS(x3, d0, d0);
                    XORI(x3, x3, 1);
                    SLLI(x3, x3, 22);
                    FMVXW(x4, d0);
                    OR(x4, x4, x3);
                    FMVWX(d2, x4);
                    B_MARK3_nocond;
                    MARK2; // needs rounding
                    FMVXW(x3, d0);
                    if (u8 & 4) {
                        FCVTWS(x5, d0, RD_DYN);
                        FCVTSW(d2, x5, RD_RTZ);
                    } else {
                        FCVTWS(x5, d0, round_round[u8 & 3]);
                        FCVTSW(d2, x5, RD_RTZ);
                    }
                    SEQZ(x4, x5);
                    SLLI(x4, x4, 31);
                    AND(x3, x3, x4);
                    FMVXW(x4, d2);
                    OR(x4, x4, x3);
                    FMVWX(d2, x4);
                    MARK3;
                    FSW(d2, x2, 0);
                    ADDI(x1, x1, 4);
                    ADDI(x2, x2, 4);
                    ADDI(x6, x6, -1);
                    BNEZ(x6, GETMARK - (dyn->native_size));
                    break;
                case 0x09:
                    INST_NAME("ROUNDPD Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 8);
                    u8 = F8;
                    if (cpuext.zfa) {
                        d0 = fpu_get_scratch(dyn);
                        if (BOX64ENV(dynarec_fastnan)) {
                            for (int i = 0; i < 2; ++i) {
                                FLD(d0, wback, fixedaddress + i * 8);
                                FROUNDD(d0, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                                FSD(d0, gback, gdoffset + i * 8);
                            }
                        } else {
                            d1 = fpu_get_scratch(dyn);
                            // i = 0
                            FLD(d0, wback, fixedaddress + 0);
                            FROUNDD(d1, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                            FEQD(x4, d0, d0);
                            BNEZ_MARK(x4);
                            FMVXD(x4, d0);
                            BSETI(x4, x4, 51, x5);
                            FMVDX(d1, x4);
                            MARK;
                            FSD(d1, gback, gdoffset + 0);
                            // i = 1
                            FLD(d0, wback, fixedaddress + 8);
                            FROUNDD(d1, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                            FEQD(x4, d0, d0);
                            BNEZ_MARK2(x4);
                            FMVXD(x4, d0);
                            BSETI(x4, x4, 51, x5);
                            FMVDX(d1, x4);
                            MARK2;
                            FSD(d1, gback, gdoffset + 8);
                        }
                        break;
                    }
                    d0 = fpu_get_scratch(dyn);
                    d1 = fpu_get_scratch(dyn);
                    v1 = fpu_get_scratch(dyn);
                    MOV64x(x3, 1ULL << __DBL_MANT_DIG__);
                    FCVTDL(d1, x3, RD_RTZ);

                    // i = 0
                    FLD(d0, wback, fixedaddress);
                    FEQD(x4, d0, d0);
                    BNEZ_MARK3(x4);
                    if (!BOX64ENV(dynarec_fastnan)) {
                        // sNaN -> qNaN, d0 |= (0x1 << 51)
                        FMVXD(x3, d0);
                        MOV64x(x4, 1ULL << 51);
                        OR(x3, x3, x4);
                        FMVDX(d0, x3);
                    }
                    B_MARK_nocond;
                    MARK3;
                    // d0 is not nan
                    FABSD(v1, d0);
                    FLTD(x4, v1, d1);
                    BNEZ(x4, 8);
                    B_MARK_nocond;
                    FMVXD(x3, d0);
                    if (u8 & 4) {
                        FCVTLD(x5, d0, RD_DYN);
                        FCVTDL(d0, x5, RD_RTZ);
                    } else {
                        FCVTLD(x5, d0, round_round[u8 & 3]);
                        FCVTDL(d0, x5, RD_RTZ);
                    }
                    SEQZ(x4, x5);
                    SLLI(x4, x4, 63);
                    AND(x3, x3, x4);
                    FMVXD(x4, d0);
                    OR(x4, x4, x3);
                    FMVDX(d0, x4);
                    MARK;
                    FSD(d0, gback, gdoffset + 0);

                    // i = 1
                    FLD(d0, wback, fixedaddress + 8);
                    FEQD(x4, d0, d0);
                    BNEZ_MARK4(x4);
                    if (!BOX64ENV(dynarec_fastnan)) {
                        // sNaN -> qNaN, d0 |= (0x1 << 51)
                        FMVXD(x3, d0);
                        MOV64x(x4, 1ULL << 51);
                        OR(x3, x3, x4);
                        FMVDX(d0, x3);
                    }
                    B_MARK2_nocond;
                    MARK4;

                    // d0 is not nan
                    FABSD(v1, d0);
                    FLTD(x4, v1, d1);
                    BNEZ(x4, 8);
                    B_MARK2_nocond;
                    FMVXD(x3, d0);
                    if (u8 & 4) {
                        FCVTLD(x5, d0, RD_DYN);
                        FCVTDL(d0, x5, RD_RTZ);
                    } else {
                        FCVTLD(x5, d0, round_round[u8 & 3]);
                        FCVTDL(d0, x5, RD_RTZ);
                    }
                    SEQZ(x4, x5);
                    SLLI(x4, x4, 63);
                    AND(x3, x3, x4);
                    FMVXD(x4, d0);
                    OR(x4, x4, x3);
                    FMVDX(d0, x4);
                    MARK2;
                    FSD(d0, gback, gdoffset + 8);
                    break;
                case 0x0A:
                    INST_NAME("ROUNDSS Gx, Ex, Ib");
                    nextop = F8;
                    GETEXSS(d0, 1);
                    GETGXSS_empty(v0);
                    u8 = F8;
                    if (cpuext.zfa) {
                        if (BOX64ENV(dynarec_fastnan)) {
                            FROUNDS(v0, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                        } else {
                            d1 = (v0 == d0) ? fpu_get_scratch(dyn) : v0;
                            FROUNDS(d1, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                            FEQS(x4, d0, d0);
                            BNEZ_MARK(x4);
                            FMVXW(x4, d0);
                            BSETI(x4, x4, 22, x5);
                            FMVWX(d1, x4);
                            MARK;
                            if (d1 != v0) FMVS(v0, d1);
                        }
                        break;
                    }
                    d1 = fpu_get_scratch(dyn);
                    v1 = fpu_get_scratch(dyn);
                    FEQS(x2, d0, d0);
                    BNEZ_MARK(x2);
                    FMVXW(x3, d0);
                    MOV32w(x4, 0x00400000);
                    OR(x3, x3, x4);
                    FMVWX(v0, x3);
                    B_NEXT_nocond;
                    MARK; // d0 is not nan
                    FABSS(v1, d0);
                    MOV64x(x3, 1ULL << __FLT_MANT_DIG__);
                    FCVTSW(d1, x3, RD_RTZ);
                    FLTS(x3, v1, d1);
                    BNEZ_MARK2(x3);
                    if (v0 != d0) FMVS(v0, d0);
                    B_NEXT_nocond;
                    MARK2;
                    FMVXW(x3, d0);
                    if (u8 & 4) {
                        FCVTWS(x5, d0, RD_DYN);
                        FCVTSW(v0, x5, RD_RTZ);
                    } else {
                        FCVTWS(x5, d0, round_round[u8 & 3]);
                        FCVTSW(v0, x5, RD_RTZ);
                    }
                    SEQZ(x4, x5);
                    SLLI(x4, x4, 31);
                    AND(x3, x3, x4);
                    FMVXW(x4, v0);
                    OR(x4, x4, x3);
                    FMVWX(v0, x4);
                    break;
                case 0x0B:
                    INST_NAME("ROUNDSD Gx, Ex, Ib");
                    nextop = F8;
                    GETEXSD(d0, 1);
                    GETGXSD_empty(v0);
                    u8 = F8;
                    if (cpuext.zfa) {
                        if (BOX64ENV(dynarec_fastnan)) {
                            FROUNDD(v0, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                        } else {
                            d1 = (v0 == d0) ? fpu_get_scratch(dyn) : v0;
                            FROUNDD(d1, d0, (u8 & 4) ? RD_DYN : round_round[u8 & 3], !(u8 & 8));
                            FEQD(x4, d0, d0);
                            BNEZ_MARK(x4);
                            FMVXD(x4, d0);
                            BSETI(x4, x4, 51, x5);
                            FMVDX(d1, x4);
                            MARK;
                            if (d1 != v0) FMVD(v0, d1);
                        }
                        break;
                    }
                    d1 = fpu_get_scratch(dyn);
                    v1 = fpu_get_scratch(dyn);
                    FEQD(x2, d0, d0);
                    BNEZ_MARK(x2);
                    FMVXD(x3, d0);
                    MOV64x(x4, 0x0008000000000000ULL);
                    OR(x3, x3, x4);
                    FMVDX(v0, x3);
                    B_NEXT_nocond;
                    MARK; // d0 is not nan
                    FABSD(v1, d0);
                    MOV64x(x3, 1ULL << __DBL_MANT_DIG__);
                    FCVTDL(d1, x3, RD_RTZ);
                    FLTD(x3, v1, d1);
                    BNEZ_MARK2(x3);
                    if (v0 != d0) FMVD(v0, d0);
                    B_NEXT_nocond;
                    MARK2;
                    FMVXD(x3, d0);
                    if (u8 & 4) {
                        FCVTLD(x5, d0, RD_DYN);
                        FCVTDL(v0, x5, RD_RTZ);
                    } else {
                        FCVTLD(x5, d0, round_round[u8 & 3]);
                        FCVTDL(v0, x5, RD_RTZ);
                    }
                    SEQZ(x4, x5);
                    SLLI(x4, x4, 63);
                    AND(x3, x3, x4);
                    FMVXD(x4, v0);
                    OR(x4, x4, x3);
                    FMVDX(v0, x4);
                    break;
                case 0x0C:
                    INST_NAME("BLENDPS Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 12);
                    u8 = F8 & 0b1111;
                    for (int i = 0; i < 4; ++i)
                        if (u8 & (1 << i)) {
                            LWU(x1, wback, fixedaddress + i * 4);
                            SW(x1, gback, gdoffset + i * 4);
                        }
                    break;
                case 0x0D:
                    INST_NAME("BLENDPD Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 12);
                    u8 = F8 & 0b11;
                    for (int i = 0; i < 2; ++i) {
                        if (u8 & (1 << i)) {
                            LD(x1, wback, fixedaddress + i * 8);
                            SD(x1, gback, gdoffset + i * 8);
                        }
                    }
                    break;
                case 0x0E:
                    INST_NAME("PBLENDW Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 14);
                    u8 = F8;
                    i32 = 0;
                    if (MODREG && gd == ed) break;
                    while (u8)
                        if (u8 & 1) {
                            if (!(i32 & 1) && u8 & 2) {
                                if (!(i32 & 3) && (u8 & 0xf) == 0xf) {
                                    // whole 64bits
                                    LD(x3, wback, fixedaddress + 8 * (i32 >> 2));
                                    SD(x3, gback, gdoffset + 8 * (i32 >> 2));
                                    i32 += 4;
                                    u8 >>= 4;
                                } else {
                                    // 32bits
                                    LWU(x3, wback, fixedaddress + 4 * (i32 >> 1));
                                    SW(x3, gback, gdoffset + 4 * (i32 >> 1));
                                    i32 += 2;
                                    u8 >>= 2;
                                }
                            } else {
                                // 16 bits
                                LHU(x3, wback, fixedaddress + 2 * i32);
                                SH(x3, gback, gdoffset + 2 * i32);
                                i32++;
                                u8 >>= 1;
                            }
                        } else {
                            // nope
                            i32++;
                            u8 >>= 1;
                        }
                    break;
                case 0x0F:
                    INST_NAME("PALIGNR Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 8);
                    u8 = F8;
                    if (u8 > 31) {
                        SD(xZR, gback, gdoffset + 0);
                        SD(xZR, gback, gdoffset + 8);
                    } else if (u8 > 23) {
                        LD(x5, gback, gdoffset + 8);
                        if (u8 > 24) {
                            SRLI(x5, x5, 8 * (u8 - 24));
                        }
                        SD(x5, gback, gdoffset + 0);
                        SD(xZR, gback, gdoffset + 8);
                    } else if (u8 > 15) {
                        if (u8 > 16) {
                            LD(x5, gback, gdoffset + 8);
                            LD(x4, gback, gdoffset + 0);
                            SRLI(x3, x5, 8 * (u8 - 16)); // lower of higher 64 bits
                            SLLI(x5, x5, 8 * (24 - u8)); // higher of lower 64 bits
                            SD(x3, gback, gdoffset + 8);
                            SRLI(x4, x4, 8 * (u8 - 16)); // lower of lower 64 bits
                            OR(x4, x4, x5);              // lower 64 bits
                            SD(x4, gback, gdoffset + 0);
                        }
                    } else if (u8 > 7) {
                        if (u8 > 8) {
                            LD(x5, gback, gdoffset + 8);
                            LD(x4, gback, gdoffset + 0);
                            LD(x3, wback, fixedaddress + 8);
                            SLLI(x5, x5, 8 * (16 - u8)); // higher of higher 64 bits
                            SRLI(x1, x4, 8 * (u8 - 8));  // lower of higher 64 bits
                            SLLI(x4, x4, 8 * (16 - u8)); // higher of lower 64 bits
                            OR(x5, x1, x5);              // higher 64 bits
                            SRLI(x3, x3, 8 * (u8 - 8));  // lower of lower 64 bits
                            SD(x5, gback, gdoffset + 8);
                            OR(x4, x4, x3); // lower 64 bits
                            SD(x4, gback, gdoffset + 0);
                        } else {
                            LD(x5, gback, gdoffset + 0);
                            LD(x4, wback, fixedaddress + 8);
                            SD(x5, gback, gdoffset + 8);
                            SD(x4, gback, gdoffset + 0);
                        }
                    } else {
                        if (u8 > 0) {
                            LD(x5, gback, gdoffset + 0);
                            LD(x4, wback, fixedaddress + 8);
                            LD(x3, wback, fixedaddress + 0);
                            SLLI(x5, x5, 8 * (8 - u8)); // higher of higher 64 bits
                            SRLI(x1, x4, 8 * (u8 - 0)); // lower of higher 64 bits
                            SLLI(x4, x4, 8 * (8 - u8)); // higher of lower 64 bits
                            OR(x5, x1, x5);             // higher 64 bits
                            SRLI(x3, x3, 8 * (u8 - 0)); // lower of lower 64 bits
                            SD(x5, gback, gdoffset + 8);
                            OR(x4, x4, x3); // lower 64 bits
                            SD(x4, gback, gdoffset + 0);
                        } else {
                            LD(x5, wback, fixedaddress + 8);
                            LD(x4, wback, fixedaddress + 0);
                            SD(x5, gback, gdoffset + 8);
                            SD(x4, gback, gdoffset + 0);
                        }
                    }
                    break;
                case 0x14:
                    INST_NAME("PEXTRB Ed, Gx, Ib");
                    nextop = F8;
                    GETGX();
                    if (MODREG) {
                        ed = TO_NAT((nextop & 7) + (rex.b << 3));
                        UP32_WRITE32(ed);
                        wback = 0;
                    } else {
                        addr = geted(dyn, addr, ninst, nextop, &wback, x2, x1, &fixedaddress, rex, NULL, 1, 1);
                        ed = x1;
                    }
                    u8 = F8;
                    LBU(ed, gback, gdoffset + (u8 & 15));
                    if (wback) {
                        SB(ed, wback, fixedaddress);
                        SMWRITE2();
                    }
                    break;
                case 0x15:
                    INST_NAME("PEXTRW Ew, Gx, Ib");
                    nextop = F8;
                    GETGX();
                    if (MODREG) {
                        ed = TO_NAT((nextop & 7) + (rex.b << 3));
                        UP32_WRITE32(ed);
                        wback = 0;
                    } else {
                        addr = geted(dyn, addr, ninst, nextop, &wback, x2, x1, &fixedaddress, rex, NULL, 1, 1);
                        ed = x1;
                    }
                    u8 = F8;
                    LHU(ed, gback, gdoffset + 2 * (u8 & 7));
                    if (wback) {
                        SH(ed, wback, fixedaddress);
                        SMWRITE2();
                    }
                    break;
                case 0x16:
                    if (rex.w) {
                        INST_NAME("PEXTRQ Ed, Gx, Ib");
                    } else {
                        INST_NAME("PEXTRD Ed, Gx, Ib");
                    }
                    nextop = F8;
                    GETGX();
                    if (MODREG) {
                        ed = TO_NAT((nextop & 7) + (rex.b << 3));
                        if (rex.w)
                            UP32_WRITE64(ed);
                        else
                            UP32_WRITE32(ed);
                        wback = 0;
                    } else {
                        addr = geted(dyn, addr, ninst, nextop, &wback, x2, x1, &fixedaddress, rex, NULL, 1, 1);
                        ed = x1;
                    }
                    u8 = F8;
                    if (rex.w)
                        LD(ed, gback, gdoffset + 8 * (u8 & 1));
                    else
                        LWU(ed, gback, gdoffset + 4 * (u8 & 3));
                    if (wback) {
                        SDxw(ed, wback, fixedaddress);
                        SMWRITE2();
                    }
                    break;
                case 0x17:
                    INST_NAME("EXTRACTPS Ew, Gx, Ib");
                    nextop = F8;
                    GETGX();
                    if (MODREG) {
                        ed = TO_NAT((nextop & 7) + (rex.b << 3));
                        UP32_WRITE32(ed);
                        wback = 0;
                    } else {
                        addr = geted(dyn, addr, ninst, nextop, &wback, x2, x1, &fixedaddress, rex, NULL, 1, 1);
                        ed = x1;
                    }
                    u8 = F8;
                    LWU(ed, gback, gdoffset + 4 * (u8 & 3));
                    if (wback) {
                        SW(ed, wback, fixedaddress);
                        SMWRITE2();
                    }
                    break;
                case 0x20:
                    INST_NAME("PINSRB Gx, ED, Ib");
                    nextop = F8;
                    GETGX();
                    if (MODREG) {
                        ed = TO_NAT((nextop & 7) + (rex.b << 3));
                        wback = 0;
                    } else {
                        SMREAD();
                        addr = geted(dyn, addr, ninst, nextop, &wback, x2, x1, &fixedaddress, rex, NULL, 1, 1);
                        LB(x1, wback, fixedaddress);
                        ed = x1;
                    }
                    u8 = F8;
                    SB(ed, gback, gdoffset + (u8 & 0xF));
                    break;
                case 0x21:
                    INST_NAME("INSERTPS GX, EX, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 12);
                    u8 = F8;
                    if (MODREG)
                        s8 = (u8 >> 6) & 3;
                    else
                        s8 = 0;
                    // GX->ud[(tmp8u>>4)&3] = EX->ud[tmp8s];
                    LWU(x3, wback, fixedaddress + 4 * s8);
                    SW(x3, gback, gdoffset + 4 * ((u8 >> 4) & 3));
                    for (int i = 0; i < 4; ++i) {
                        if (u8 & (1 << i))
                            // GX->ud[i] = 0;
                            SW(xZR, gback, gdoffset + 4 * i);
                    }
                    break;
                case 0x22:
                    INST_NAME("PINSRD Gx, ED, Ib");
                    nextop = F8;
                    GETGX();
                    GETED(1);
                    u8 = F8;
                    if (rex.w) {
                        SD(ed, gback, gdoffset + 8 * (u8 & 0x1));
                    } else {
                        SW(ed, gback, gdoffset + 4 * (u8 & 0x3));
                    }
                    break;
                case 0x40:
                    INST_NAME("DPPS Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 12);
                    u8 = F8;
                    d0 = fpu_get_scratch(dyn);
                    d1 = fpu_get_scratch(dyn);
                    d2 = fpu_get_scratch(dyn);
                    FMVWX(d2, xZR);
                    for (int i = 0; i < 4; ++i)
                        if (u8 & (1 << (i + 4))) {
                            FLW(d0, gback, gdoffset + i * 4);
                            FLW(d1, wback, fixedaddress + i * 4);
                            FMULS(d0, d0, d1);
                            FADDS(d2, d2, d0);
                        }
                    for (int i = 0; i < 4; ++i)
                        if (u8 & (1 << i))
                            FSW(d2, gback, gdoffset + i * 4);
                        else
                            SW(xZR, gback, gdoffset + i * 4);
                    break;
                case 0x41:
                    INST_NAME("DPPD Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 8);
                    u8 = F8;
                    d0 = fpu_get_scratch(dyn);
                    d1 = fpu_get_scratch(dyn);
                    d2 = fpu_get_scratch(dyn);
                    FMVDX(d2, xZR);
                    for (int i = 0; i < 2; ++i)
                        if (u8 & (1 << (i + 4))) {
                            FLD(d0, gback, gdoffset + i * 8);
                            FLD(d1, wback, fixedaddress + i * 8);
                            FMULD(d0, d0, d1);
                            FADDD(d2, d2, d0);
                        }
                    for (int i = 0; i < 2; ++i)
                        if (u8 & (1 << i))
                            FSD(d2, gback, gdoffset + i * 8);
                        else
                            SD(xZR, gback, gdoffset + i * 8);
                    break;
                case 0x42:
                    INST_NAME("MPSADBW Gx, Ex, Ib");
                    nextop = F8;
                    GETGX();
                    GETEX(x2, 1, 12);
                    u8 = F8;
                    ADDI(x1, wback, fixedaddress);
                    ADDI(x7, xEmu, offsetof(x64emu_t, scratch));
                    for (int i = 0; i < 11; ++i) {
                        LBU(x3, gback, gdoffset + ((u8 >> 2) & 1) * 4 + i);
                        SB(x3, x7, i);
                    }
                    for (int i = 0; i < 8; ++i) {
                        ADDI(x2, xZR, 0);
                        for (int j = 0; j < 4; ++j) {
                            LBU(x3, x7, i + j);
                            LBU(x4, x1, (u8 & 3) * 4 + j);
                            SUB(x5, x3, x4);
                            SRAI(x6, x5, 63);
                            XOR(x5, x5, x6);
                            SUB(x5, x5, x6);
                            ADD(x2, x2, x5);
                        }
                        SH(x2, x7, 16 + 2 * i);
                    }
                    for (int i = 0; i < 2; ++i) {
                        LD(x3, x7, 16 + 8 * i);
                        SD(x3, gback, gdoffset + 8 * i);
                    }
                    break;
                case 0x44:
                    INST_NAME("PCLMULQDQ Gx, Ex, Ib");
                    nextop = F8;
                    GETG;
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    MOV32w(x1, gd); // gx
                    if (MODREG) {
                        ed = (nextop & 7) + (rex.b << 3);
                        simd_forget_fp_reg(dyn, ninst, x6, ed);
                        MOV32w(x2, ed);
                        MOV32w(x3, 0); // p = NULL
                    } else {
                        MOV32w(x2, 0);
                        addr = geted(dyn, addr, ninst, nextop, &ed, x3, x5, &fixedaddress, rex, NULL, 0, 1);
                        if (ed != x3) {
                            MV(x3, ed);
                        }
                    }
                    u8 = F8;
                    MOV32w(x4, u8);
                    CALL4(const_native_pclmul, -1, x1, x2, x3, x4);
                    break;
                case 0x60:
                    INST_NAME("PCMPESTRM Gx, Ex, Ib");
                    SETFLAGS(X_ALL, SF_SET_DF, NAT_FLAGS_NOFUSION);
                    nextop = F8;
                    GETG;
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    simd_forget_fp_reg(dyn, ninst, x6, 0);
                    ADDI(x3, xEmu, XMMOFF(gd));
                    if (MODREG) {
                        ed = (nextop & 7) + (rex.b << 3);
                        simd_reflect_fp_reg(dyn, ninst, x6, ed);
                        ADDI(x1, xEmu, XMMOFF(ed));
                        ed = x1;
                    } else {
                        addr = geted(dyn, addr, ninst, nextop, &ed, x1, x2, &fixedaddress, rex, NULL, 0, 1);
                        // the address is passed as an argument to the helper, so it must not stay in a guest register
                        if (ed != x1 || fixedaddress) {
                            ADDI(x1, ed, fixedaddress);
                            ed = x1;
                        }
                    }
                    MV(x2, xRDX);
                    MV(x4, xRAX);
                    u8 = F8;
                    ADDI(x5, xZR, u8);
                    ADDI(x7, xZR, rex.w);
                    CALL6(const_sse42_compare_string_explicit_len, x1, ed, x2, x3, x4, x5, x7);
                    if (u8 & 0b1000000) {
                        switch (u8 & 1) {
                            case 0b00:
                                for (int i = 0; i < 16; ++i) {
                                    BEXTI(x3, x1, i);
                                    NEG(x3, x3);
                                    SB(x3, xEmu, XMMOFF(0) + i);
                                }
                                break;
                            case 0b01:
                                for (int i = 0; i < 8; ++i) {
                                    BEXTI(x3, x1, i);
                                    NEG(x3, x3);
                                    SH(x3, xEmu, XMMOFF(0) + i * 2);
                                }
                                break;
                        }
                    } else {
                        SW(x1, xEmu, XMMOFF(0));
                        SW(xZR, xEmu, XMMOFF(0) + 4);
                        SD(xZR, xEmu, XMMOFF(0) + 8);
                    }
                    break;
                case 0x61:
                    INST_NAME("PCMPESTRI Gx, Ex, Ib");
                    MARKREGs(xRAX);
                    MARKREGs(xRDX);
                    nextop = F8;
                    GETG;
                    SETFLAGS(X_ALL, SF_SET_DF, NAT_FLAGS_NOFUSION);
                    simd_reflect_fp_reg(dyn, ninst, x6, gd);
                    ADDI(x3, xEmu, XMMOFF(gd));
                    if (MODREG) {
                        ed = (nextop & 7) + (rex.b << 3);
                        simd_reflect_fp_reg(dyn, ninst, x6, ed);
                        ADDI(x1, xEmu, XMMOFF(ed));
                        ed = x1;
                    } else {
                        addr = geted(dyn, addr, ninst, nextop, &ed, x1, x2, &fixedaddress, rex, NULL, 0, 1);
                        // the address is passed as an argument to the helper, so it must not stay in a guest register
                        if (ed != x1 || fixedaddress) {
                            ADDI(x1, ed, fixedaddress);
                            ed = x1;
                        }
                    }
                    MV(x2, xRDX);
                    MV(x4, xRAX);
                    u8 = F8;
                    ADDI(x5, xZR, u8);
                    ADDI(x7, xZR, rex.w);
                    CALL6(const_sse42_compare_string_explicit_len, x1, ed, x2, x3, x4, x5, x7);
                    ZEROUP(x1);
                    BNEZ_MARK(x1);
                    MOV32w(xRCX, (u8 & 1) ? 8 : 16);
                    B_NEXT_nocond;
                    MARK;
                    if (u8 & 0b1000000) {
                        CLZxw(xRCX, x1, 0, x2, x3, x4);
                        ADDI(x2, xZR, 31);
                        SUB(xRCX, x2, xRCX);
                    } else {
                        CTZxw(xRCX, x1, 0, x2, x3);
                    }
                    break;
                case 0x62:
                    INST_NAME("PCMPISTRM Gx, Ex, Ib");
                    SETFLAGS(X_ALL, SF_SET_DF, NAT_FLAGS_NOFUSION);
                    nextop = F8;
                    GETG;
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    simd_forget_fp_reg(dyn, ninst, x6, 0);
                    if (MODREG) {
                        ed = (nextop & 7) + (rex.b << 3);
                        simd_reflect_fp_reg(dyn, ninst, x6, ed);
                        ADDI(x1, xEmu, XMMOFF(ed));
                        ed = x1;
                    } else {
                        addr = geted(dyn, addr, ninst, nextop, &ed, x1, x2, &fixedaddress, rex, NULL, 0, 1);
                        // the address is passed as an argument to the helper, so it must not stay in a guest register
                        if (ed != x1 || fixedaddress) {
                            ADDI(x1, ed, fixedaddress);
                            ed = x1;
                        }
                    }
                    ADDI(x2, xEmu, XMMOFF(gd));
                    u8 = F8;
                    ADDI(x3, xZR, u8);
                    CALL4(const_sse42_compare_string_implicit_len, x1, ed, x2, x3, 0);
                    if (u8 & 0b1000000) {
                        switch (u8 & 1) {
                            case 0b00:
                                for (int i = 0; i < 16; ++i) {
                                    BEXTI(x3, x1, i);
                                    NEG(x3, x3);
                                    SB(x3, xEmu, XMMOFF(0) + i);
                                }
                                break;
                            case 0b01:
                                for (int i = 0; i < 8; ++i) {
                                    BEXTI(x3, x1, i);
                                    NEG(x3, x3);
                                    SH(x3, xEmu, XMMOFF(0) + i * 2);
                                }
                                break;
                        }
                    } else {
                        SW(x1, xEmu, XMMOFF(0));
                        SW(xZR, xEmu, XMMOFF(0) + 4);
                        SD(xZR, xEmu, XMMOFF(0) + 8);
                    }
                    break;
                case 0x63:
                    INST_NAME("PCMPISTRI Gx, Ex, Ib");
                    MARKREGs(xRAX);
                    MARKREGs(xRDX);
                    SETFLAGS(X_ALL, SF_SET_DF, NAT_FLAGS_NOFUSION);
                    nextop = F8;
                    GETG;
                    simd_reflect_fp_reg(dyn, ninst, x6, gd);
                    ADDI(x2, xEmu, XMMOFF(gd));
                    if (MODREG) {
                        ed = (nextop & 7) + (rex.b << 3);
                        simd_reflect_fp_reg(dyn, ninst, x6, ed);
                        ADDI(x1, xEmu, XMMOFF(ed));
                        ed = x1;
                    } else {
                        addr = geted(dyn, addr, ninst, nextop, &ed, x1, x5, &fixedaddress, rex, NULL, 0, 1);
                    }
                    u8 = F8;
                    MOV32w(x3, u8);
                    CALL4(const_sse42_compare_string_implicit_len, x1, ed, x2, x3, 0);
                    ZEROUP(x1);
                    BNEZ_MARK(x1);
                    MOV32w(xRCX, (u8 & 1) ? 8 : 16);
                    B_NEXT_nocond;
                    MARK;
                    if (u8 & 0b1000000) {
                        CLZxw(xRCX, x1, 0, x2, x3, x4);
                        ADDI(x2, xZR, 31);
                        SUB(xRCX, x2, xRCX);
                    } else {
                        CTZxw(xRCX, x1, 0, x2, x3);
                    }
                    break;
                case 0xDF:
                    INST_NAME("AESKEYGENASSIST Gx, Ex, Ib"); // AES-NI
                    nextop = F8;
                    GETG;
                    simd_forget_fp_reg(dyn, ninst, x6, gd);
                    MOV32w(x1, gd); // gx
                    if (MODREG) {
                        ed = (nextop & 7) + (rex.b << 3);
                        simd_forget_fp_reg(dyn, ninst, x6, ed);
                        MOV32w(x2, ed);
                        MOV32w(x3, 0); // p = NULL
                    } else {
                        MOV32w(x2, 0);
                        addr = geted(dyn, addr, ninst, nextop, &ed, x3, x5, &fixedaddress, rex, NULL, 0, 1);
                        if (ed != x3) {
                            MV(x3, ed);
                        }
                    }
                    u8 = F8;
                    MOV32w(x4, u8);
                    CALL4(const_native_aeskeygenassist, -1, x1, x2, x3, x4);
                    break;
                default:
                    DEFAULT;
            }
            break;
        default:
            DEFAULT;
    }
    return addr;
}
