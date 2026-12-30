// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <errno.h>
#include <signal.h>
#include <assert.h>

#include "debug.h"
#include "box64context.h"
#include "box64cpu.h"
#include "emu/x64emu_private.h"
#include "x64emu.h"
#include "box64stack.h"
#include "callback.h"
#include "bridge.h"
#include "emu/x64run_private.h"
#include "x64trace.h"
#include "dynarec_native.h"
#include "custommem.h"

#include "rv64_printer.h"
#include "dynarec_rv64_private.h"
#include "dynarec_rv64_functions.h"
#include "../dynarec_helper.h"

uintptr_t dynarec64_00_2(dynarec_rv64_t* dyn, uintptr_t addr, uintptr_t ip, int ninst, rex_t rex, int* ok, int* need_epilog)
{
    uint8_t nextop, opcode;
    uint8_t gd, ed;
    int8_t i8;
    int32_t i32, tmp;
    int64_t i64, j64;
    uint8_t u8;
    uint8_t gb1, gb2, eb1, eb2;
    uint32_t u32;
    uint64_t u64;
    uint8_t wback, wb1, wb2, wb;
    int64_t fixedaddress;
    int lock;
    int cacheupd = 0;

    opcode = F8;
    MAYUSE(eb1);
    MAYUSE(eb2);
    MAYUSE(j64);
    MAYUSE(wb);
    MAYUSE(lock);
    MAYUSE(cacheupd);

    switch (opcode) {
        case 0x80:
            nextop = F8;
            switch ((nextop >> 3) & 7) {
                case 0: // ADD
                    INST_NAME("ADD Eb, Ib");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEB(x1, 1);
                    u8 = F8;
                    emit_add8c(dyn, ninst, x1, u8, x2, x4, x5, x6);
                    EBBACK(x5, 0);
                    break;
                case 1: // OR
                    INST_NAME("OR Eb, Ib");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    if (MODREG && !dyn->insts[ninst].x64.gen_flags && !dyn->insts[ninst].nat_flags_fusion) {
                        const int reg_index = (nextop & 7) + (rex.b << 3);
                        const int high_byte = !rex.rex && reg_index >= 4;
                        const int target = TO_NAT(high_byte ? reg_index - 4 : reg_index);
                        const int32_t mask = F8 << (high_byte ? 8 : 0);
                        if (mask && mask <= 2047) {
                            ORI(target, target, mask);
                        } else if (mask) {
                            MOV32w(x2, mask);
                            OR(target, target, x2);
                        }
                        break;
                    }
                    GETEB(x1, 1);
                    u8 = F8;
                    emit_or8c(dyn, ninst, x1, u8, x2, x4, x5);
                    EBBACK(x5, 0);
                    break;
                case 2: // ADC
                    INST_NAME("ADC Eb, Ib");
                    READFLAGS(X_CF);
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEB(x1, 1);
                    u8 = F8;
                    emit_adc8c(dyn, ninst, x1, u8, x2, x4, x5, x6);
                    EBBACK(x5, 0);
                    break;
                case 3: // SBB
                    INST_NAME("SBB Eb, Ib");
                    READFLAGS(X_CF);
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEB(x1, 1);
                    u8 = F8;
                    emit_sbb8c(dyn, ninst, x1, u8, x2, x4, x5, x6);
                    EBBACK(x5, 0);
                    break;
                case 4: // AND
                    INST_NAME("AND Eb, Ib");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    if (MODREG && !dyn->insts[ninst].x64.gen_flags && !dyn->insts[ninst].nat_flags_fusion) {
                        const int reg_index = (nextop & 7) + (rex.b << 3);
                        const int high_byte = !rex.rex && reg_index >= 4;
                        const int target = TO_NAT(high_byte ? reg_index - 4 : reg_index);
                        const int shift = high_byte ? 8 : 0;
                        const int32_t mask = ~(0xff << shift) | (F8 << shift);
                        if (mask != -1 && mask >= -2048) {
                            ANDI(target, target, mask);
                        } else if (mask != -1) {
                            MOV64x(x2, (int64_t)mask);
                            AND(target, target, x2);
                        }
                        break;
                    }
                    GETEB(x1, 1);
                    u8 = F8;
                    emit_and8c(dyn, ninst, x1, u8, x2, x4);
                    EBBACK(x5, 0);
                    break;
                case 5: // SUB
                    INST_NAME("SUB Eb, Ib");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEB(x1, 1);
                    u8 = F8;
                    emit_sub8c(dyn, ninst, x1, u8, x2, x4, x5, x6);
                    EBBACK(x5, 0);
                    break;
                case 6: // XOR
                    INST_NAME("XOR Eb, Ib");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    if (MODREG && !dyn->insts[ninst].x64.gen_flags && !dyn->insts[ninst].nat_flags_fusion) {
                        const int reg_index = (nextop & 7) + (rex.b << 3);
                        const int high_byte = !rex.rex && reg_index >= 4;
                        const int target = TO_NAT(high_byte ? reg_index - 4 : reg_index);
                        const int32_t mask = F8 << (high_byte ? 8 : 0);
                        if (mask && mask <= 2047) {
                            XORI(target, target, mask);
                        } else if (mask) {
                            MOV32w(x2, mask);
                            XOR(target, target, x2);
                        }
                        break;
                    }
                    GETEB(x1, 1);
                    u8 = F8;
                    emit_xor8c(dyn, ninst, x1, u8, x2, x4);
                    EBBACK(x5, 0);
                    break;
                case 7: // CMP
                    INST_NAME("CMP Eb, Ib");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEB(x1, 1);
                    u8 = F8;
                    if (u8) {
                        ADDI(x2, xZR, u8);
                        emit_cmp8(dyn, ninst, x1, x2, x7, x4, x5, x6);
                    } else {
                        emit_cmp8_0(dyn, ninst, x1, x3, x4);
                    }
                    break;
                default:
                    DEFAULT;
            }
            break;
        case 0x81:
        case 0x83:
            nextop = F8;
            switch ((nextop >> 3) & 7) {
                case 0: // ADD
                    if (opcode == 0x81) {
                        INST_NAME("ADD Ed, Id");
                    } else {
                        INST_NAME("ADD Ed, Ib");
                    }
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEDsd((opcode == 0x81) ? 4 : 1);
                    if (opcode == 0x81)
                        i64 = F32S;
                    else
                        i64 = F8S;
#if STEP == 0
                    if (MODREG && rex.w && !rex.is32bits && ed == xRSP) {
                        dyn->insts[ninst].rsp_const_adj = 1;
                        dyn->insts[ninst].rsp_const_delta = (int32_t)i64;
                    }
#endif
                    emit_add32c(dyn, ninst, rex, ed, i64, x3, x4, x5, x6);
                    WBACK;
                    break;
                case 1: // OR
                    if (opcode == 0x81) {
                        INST_NAME("OR Ed, Id");
                    } else {
                        INST_NAME("OR Ed, Ib");
                    }
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEDsd((opcode == 0x81) ? 4 : 1);
                    if (opcode == 0x81)
                        i64 = F32S;
                    else
                        i64 = F8S;
                    emit_or32c(dyn, ninst, rex, ed, i64, x3, x4);
                    WBACK;
                    break;
                case 2: // ADC
                    if (opcode == 0x81) {
                        INST_NAME("ADC Ed, Id");
                    } else {
                        INST_NAME("ADC Ed, Ib");
                    }
                    READFLAGS(X_CF);
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEDsd((opcode == 0x81) ? 4 : 1);
                    if (opcode == 0x81)
                        i64 = F32S;
                    else
                        i64 = F8S;
                    MOV64xw(x5, i64);
                    emit_adc32(dyn, ninst, rex, ed, x5, x3, x4, x6, x7);
                    WBACK;
                    break;
                case 3: // SBB
                    if (opcode == 0x81) {
                        INST_NAME("SBB Ed, Id");
                    } else {
                        INST_NAME("SBB Ed, Ib");
                    }
                    READFLAGS(X_CF);
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEDsd((opcode == 0x81) ? 4 : 1);
                    if (opcode == 0x81)
                        i64 = F32S;
                    else
                        i64 = F8S;
                    MOV64xw(x5, i64);
                    emit_sbb32(dyn, ninst, rex, ed, x5, x3, x4, x6);
                    WBACK;
                    break;
                case 4: // AND
                    if (opcode == 0x81) {
                        INST_NAME("AND Ed, Id");
                    } else {
                        INST_NAME("AND Ed, Ib");
                    }
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEDsd((opcode == 0x81) ? 4 : 1);
                    if (opcode == 0x81)
                        i64 = F32S;
                    else
                        i64 = F8S;
                    emit_and32c(dyn, ninst, rex, ed, i64, x3, x4);
                    WBACK;
                    break;
                case 5: // SUB
                    if (opcode == 0x81) {
                        INST_NAME("SUB Ed, Id");
                    } else {
                        INST_NAME("SUB Ed, Ib");
                    }
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEDsd((opcode == 0x81) ? 4 : 1);
                    if (opcode == 0x81)
                        i64 = F32S;
                    else
                        i64 = F8S;
#if STEP == 0
                    if (MODREG && rex.w && !rex.is32bits && ed == xRSP && i64 != INT32_MIN) {
                        dyn->insts[ninst].rsp_const_adj = 1;
                        dyn->insts[ninst].rsp_const_delta = -(int32_t)i64;
                    }
#endif
                    emit_sub32c(dyn, ninst, rex, ed, i64, x3, x4, x5, x6);
                    WBACK;
                    break;
                case 6: // XOR
                    if (opcode == 0x81) {
                        INST_NAME("XOR Ed, Id");
                    } else {
                        INST_NAME("XOR Ed, Ib");
                    }
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETEDsd((opcode == 0x81) ? 4 : 1);
                    if (opcode == 0x81)
                        i64 = F32S;
                    else
                        i64 = F8S;
                    emit_xor32c(dyn, ninst, rex, ed, i64, x3, x4);
                    WBACK;
                    break;
                case 7: // CMP
                    if (opcode == 0x81) {
                        INST_NAME("CMP Ed, Id");
                    } else {
                        INST_NAME("CMP Ed, Ib");
                    }
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
                    GETED((opcode == 0x81) ? 4 : 1);
                    if (opcode == 0x81)
                        i64 = F32S;
                    else
                        i64 = F8S;
                    if (i64) {
                        MOV64x(x2, i64);
                        emit_cmp32(dyn, ninst, rex, ed, x2, x3, x4, x5, x6);
                    } else
                        emit_cmp32_0(dyn, ninst, rex, nextop, ed, x3, x4, x5);
                    break;
            }
            break;
        case 0x84:
            INST_NAME("TEST Eb, Gb");
            SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
            nextop = F8;
            GETEB(x1, 0);
            if (GB_EQ_EB())
                u8 = x1;
            else {
                GETGB(x2);
                u8 = x2;
            }
            emit_test8(dyn, ninst, x1, u8, x6, x4, x5);
            break;
        case 0x85:
            INST_NAME("TEST Ed, Gd");
            SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
            nextop = F8;
            GETGD;
            GETED(0);
            emit_test32(dyn, ninst, rex, ed, gd, x3, x4, x5);
            break;
        case 0x86:
            INST_NAME("(LOCK) XCHG Eb, Gb");
            nextop = F8;
            if (MODREG) {
                GETGB(x1);
                GETEB(x2, 0);
                MV(x4, gd);
                MV(gd, ed);
                MV(ed, x4);
                GBBACK(x4);
                EBBACK(x4, 0);
            } else {
                GETGB(x3);
                addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, LOCK_LOCK, 0, 0);

                // calculate shift amount
                ANDI(x1, ed, 0x3);
                SLLI(x1, x1, 3);

                // align address to 4-bytes to use ll.w/sc.w
                ANDI(x6, ed, ~3);

                // prepare mask
                ADDI(x4, xZR, 0xff);
                SLL(x4, x4, x1);
                NOT(x4, x4);
                SLL(x7, gd, x1);

                // do aligned ll/sc sequence, reusing x2 (ed might be x2 but is no longer needed)
                MARKLOCK;
                LR_W(x2, x6, 1, 1);
                AND(x5, x2, x4);
                OR(x5, x5, x7);
                SC_W(x5, x5, x6, 1, 1);
                BNEZ_MARKLOCK(x5);

                // extract loaded byte
                SRL(gd, x2, x1);
                ANDI(gd, gd, 0xff);

                GBBACK(x5);
            }
            break;
        case 0x87:
            INST_NAME("(LOCK) XCHG Ed, Gd");
            nextop = F8;
            if (MODREG) {
                GETGDsd;
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
                MARKREGsd(ed);
                if (gd == ed) {
                    if (NEED_ZEROUP(gd)) ZEROUP_RESULT(gd);
                } else {
                    MV(x3, gd);
                    if (NEED_ZEROUP(gd)) {
                        ZEXTW2(gd, ed);
                        UP32_ZERO(gd);
                    } else {
                        MV(gd, ed);
                    }
                    if (NEED_ZEROUP(ed)) {
                        ZEXTW2(ed, x3);
                        UP32_ZERO(ed);
                    } else {
                        MV(ed, x3);
                    }
                }
            } else {
                GETGD;
                addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, LOCK_LOCK, 0, 0);
                ANDI(x3, ed, (1 << (2 + rex.w)) - 1);
                BNE_MARK(x3, xZR);
                AMOSWAPxw(gd, gd, ed, 1, 1);
                if (!rex.w) ZEROUP(gd);
                B_NEXT_nocond;
                MARK;
                // Unaligned
                ANDI(x5, ed, -(1 << (rex.w + 2)));
                MARKLOCK;
                LDxw(x1, ed, 0);
                LRxw(x3, x5, 1, 1);
                SCxw(x4, x3, x5, 1, 1);
                BNEZ_MARKLOCK(x4);
                SDxw(gd, ed, 0);
                MVxw(gd, x1);
                SMDMB();
            }
            break;
        case 0x88:
            INST_NAME("MOV Eb, Gb");
            nextop = F8;
            gd = ((nextop & 0x38) >> 3) + (rex.r << 3);
            if (rex.rex) {
                gb2 = 0;
                gb1 = TO_NAT(gd);
            } else {
                gb2 = ((gd & 4) >> 2);
                gb1 = TO_NAT(gd & 3);
            }
            gd = x4;
            if (gb2) {
                SRLI(x4, gb1, 8);
                gb1 = x4;
            }
            if (MODREG) {
                ed = (nextop & 7) + (rex.b << 3);
                if (rex.rex) {
                    eb1 = TO_NAT(ed);
                    eb2 = 0;
                } else {
                    eb1 = TO_NAT(ed & 3);  // Ax, Cx, Dx or Bx
                    eb2 = ((ed & 4) >> 2); // L or H
                }
                ANDI(gd, gb1, 0xff);
                if (eb2) {
                    MOV64x(x1, 0xffffffffffff00ffLL);
                    AND(x1, eb1, x1);
                    SLLI(gd, gd, 8);
                    OR(eb1, x1, gd);
                } else {
                    ANDI(x1, eb1, ~0xff);
                    OR(eb1, x1, gd);
                }
            } else {
                addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, &lock, 1, 0);
                SB(gb1, ed, fixedaddress);
                SMWRITELOCK(lock);
            }
            break;
        case 0x89:
            INST_NAME("MOV Ed, Gd");
            nextop = F8;
            GETGD;
            if (MODREG) { // reg <= reg
                SCRATCH_USAGE(0);
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
                MARKREGd(ed);
                MVxw(ed, gd);
            } else { // mem <= reg
                IF_UNALIGNED(ip) {
                    addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, &lock, (1 << (2 + rex.w)) - 1, 0);
                    for (int i = 0; i < (1 << (2 + rex.w)); i++) {
                        if (i == 0) {
                            SB(gd, ed, fixedaddress);
                        } else {
                            SRLI(x3, gd, i * 8);
                            SB(x3, ed, fixedaddress + i);
                        }
                    }
                } else {
                    SCRATCH_USAGE(0);
                    addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, &lock, 1, 0);
                    if(!lock && VolatileFenceNeedsUnityFence(ip, fixedaddress)) {
                        DMB_ISH();
                        lock = 1;
                    }
                    SDxw(gd, ed, fixedaddress);
                }
                SMWRITELOCK(lock);
            }
            break;
        case 0x8A:
            INST_NAME("MOV Gb, Eb");
            nextop = F8;
            gd = ((nextop & 0x38) >> 3) + (rex.r << 3);
            if (rex.rex) {
                gb2 = 0;
                gb1 = TO_NAT(gd);
            } else {
                gb2 = ((gd & 4) >> 2);
                gb1 = TO_NAT(gd & 3);
            }
            if (MODREG) {
                ed = (nextop & 7) + (rex.b << 3);
                if (rex.rex) {
                    eb1 = TO_NAT(ed);
                    eb2 = 0;
                } else {
                    eb1 = TO_NAT(ed & 3);  // Ax, Cx, Dx or Bx
                    eb2 = ((ed & 4) >> 2); // L or H
                }
                if (eb2) {
                    SRLI(x1, eb1, 8);
                    ANDI(x1, x1, 0xff);
                } else {
                    ANDI(x1, eb1, 0xff);
                }
            } else {
                addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, &lock, 1, 0);
                SMREADLOCK(lock);
                LBU(x1, ed, fixedaddress);
            }
            if (gb2) {
                MOV64x(x4, ~0xff00);
                AND(gb1, gb1, x4);
                SLLI(x1, x1, 8);
            } else {
                ANDI(gb1, gb1, ~0xff);
            }
            OR(gb1, gb1, x1);
            break;
        case 0x8B:
            INST_NAME("MOV Gd, Ed");
            nextop = F8;
            GETGDd;
            if (!rex.w) UP32_ZERO(gd);
            SCRATCH_USAGE(0);
            if (MODREG) {
                MVxw(gd, TO_NAT((nextop & 7) + (rex.b << 3)));
            } else {
                addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, &lock, 1, 0);
                if(!lock && VolatileFenceNeedsUnityFence(ip, fixedaddress)) {
                    lock = 1;
                }
                SMREADLOCK(lock);
                LDxw(gd, ed, fixedaddress);
            }
            break;
        case 0x8C:
            INST_NAME("MOV Ed, Seg");
            nextop = F8;
            if (MODREG) {
                SCRATCH_USAGE(0);
                LHU(TO_NAT((nextop & 7) + (rex.b << 3)), xEmu, offsetof(x64emu_t, segs[(nextop & 0x38) >> 3]));
            } else {
                addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, NULL, 1, 0);
                LHU(x3, xEmu, offsetof(x64emu_t, segs[(nextop & 0x38) >> 3]));
                SH(x3, ed, fixedaddress);
                SMWRITE2();
            }
            break;
        case 0x8D:
            INST_NAME("LEA Gd, Ed");
            nextop = F8;
            GETGDd;
            if (MODREG) { // reg <= reg? that's an invalid operation
                DEFAULT;
            } else { // mem <= reg
                rex.seg = 0; // to be safe
                SCRATCH_USAGE(0);
                addr = geted(dyn, addr, ninst, nextop, &ed, gd, x1, &fixedaddress, rex, NULL, 0, 0);
#if STEP == 0
                if (dyn->insts[ninst].rsp_used_in_geted) {
                    if (gd == xRSP && dyn->insts[ninst].stack_acc == STACK_ACC_PURE_RSP
                        && rex.w && !rex.is32bits && !rex.is67) {
                        dyn->insts[ninst].rsp_const_adj = 1;
                        dyn->insts[ninst].rsp_const_delta = dyn->insts[ninst].stack_off;
                    } else if (gd == xRBP && dyn->insts[ninst].stack_acc == STACK_ACC_PURE_RSP
                        && rex.w && !rex.is32bits && !rex.is67) {
                        dyn->insts[ninst].rbp_from_rsp = 1;
                        dyn->insts[ninst].rbp_from_rsp_off = dyn->insts[ninst].stack_off;
                    } else {
                        dyn->insts[ninst].rsp_escape = 1;
                    }
                }
                if (dyn->insts[ninst].rbp_used_in_geted) {
                    if (gd == xRSP && dyn->insts[ninst].stack_acc == STACK_ACC_PURE_RBP
                        && rex.w && !rex.is32bits && !rex.is67) {
                        dyn->insts[ninst].rsp_from_rbp = 1;
                        dyn->insts[ninst].rsp_const_delta = dyn->insts[ninst].stack_off;
                    } else if (gd != xRBP) {
                        dyn->insts[ninst].rbp_escape = 1;
                    }
                }
                dyn->insts[ninst].stack_acc = STACK_ACC_OTHER;
#endif
                if (gd != ed) {
                    if (rex.w && rex.is67)
                        ZEXTW2(gd, ed);
                    else
                        MVxw(gd, ed);
                    if (!rex.w) UP32_ZERO(gd);
                } else if (!rex.w && !rex.is32bits) {
                    ZEROUP_RESULT(gd); // truncate the upper 32 bits as requested
                }
            }
            break;
        case 0x8E:
            INST_NAME("MOV Seg,Ew");
            nextop = F8;
            u8 = (nextop & 0x38) >> 3;
            if (MODREG) {
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
            } else {
                SMREAD();
                addr = geted(dyn, addr, ninst, nextop, &ed, x2, x1, &fixedaddress, rex, NULL, 1, 0);
                LHU(x1, ed, fixedaddress);
                ed = x1;
            }
            SH(ed, xEmu, offsetof(x64emu_t, segs[u8]));
            if((u8==_FS) || (u8==_GS)) {
                // refresh offset if needed
                CBZ_NEXT(ed);
                MOV32w(x1, u8);
                CALL(const_getsegmentbase, -1, x1, x2);
            }
            break;
        case 0x8F:
            INST_NAME("POP Ed");
            nextop = F8;
            SMREAD();
            MARKREGsdz(xRSP);
            if (MODREG) {
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
                MARKREGdz(ed);
                POP1z(ed);
            } else {
                const int size = rex.is32bits ? 4 : 8;
                LDz(x2, xRSP, 0);
                addr = geted_pop(dyn, addr, ninst, nextop, &ed, &fixedaddress, rex, size);
                SDz(x2, ed, fixedaddress);
                ADDIz(xRSP, xRSP, size);
                SMWRITE();
            }
            break;
        case 0x90:
        case 0x91:
        case 0x92:
        case 0x93:
        case 0x94:
        case 0x95:
        case 0x96:
        case 0x97:
            gd = TO_NAT((opcode & 0x07) + (rex.b << 3));
            if (gd == xRAX) {
                INST_NAME("NOP");
            } else {
                INST_NAME("XCHG EAX, Reg");
                MARKREGsd(gd);
                MARKREGsd(xRAX);
                MV(x2, xRAX);
                if (NEED_ZEROUP(xRAX)) {
                    ZEXTW2(xRAX, gd);
                    UP32_ZERO(xRAX);
                } else {
                    MV(xRAX, gd);
                }
                if (NEED_ZEROUP(gd)) {
                    ZEXTW2(gd, x2);
                    UP32_ZERO(gd);
                } else {
                    MV(gd, x2);
                }
            }
            break;
        case 0x98:
            INST_NAME("CWDE");
            if (rex.w) {
                MARKREGd(xRAX);
                SEXT_W(xRAX, xRAX);
            } else {
                MARKREGd(xRAX);
                SEXTH(xRAX, xRAX);
                if (NEED_ZEROUP(xRAX)) ZEROUP_RESULT(xRAX);
            }
            break;
        case 0x99:
            INST_NAME("CDQ");
            MARKREGd(xRDX);
            MARKREGs(xRAX);
            if (rex.w) {
                SRAI(xRDX, xRAX, 63);
            } else {
                SRAIW(xRDX, xRAX, 31);
                if (NEED_ZEROUP(xRDX)) {
                    SRLI(xRDX, xRDX, 32);
                    UP32_ZERO(xRDX);
                }
            }
            break;
        case 0x9B:
            INST_NAME("FWAIT");
            break;
        case 0x9C:
            INST_NAME("PUSHF");
            READFLAGS(X_ALL);
            if (!rex.is32bits) UP32_READ(xRSP);
            FLAGS_ADJUST_TO11(x3, xFlags, x2);
            PUSH1z(x3);
            break;
        case 0x9D:
            INST_NAME("POPF");
            SETFLAGS(X_ALL, SF_SET_NODF, NAT_FLAGS_NOFUSION);
            if (!rex.is32bits) UP32_READ(xRSP);
            POP1z(xFlags);
            FLAGS_ADJUST_FROM11(xFlags, xFlags, x2);
            MOV32w(x1, 0x3E7FF7);
            AND(xFlags, xFlags, x1);
            ORI(xFlags, xFlags, 0x202);
            SET_DFNONE();
            if (box64_wine) { // should this be done all the time?
                ANDI(x1, xFlags, 1 << F_TF);
                CBZ_NEXT(x1);
                // go to epilog, TF should trigger at end of next opcode, so using Interpreter only
                LWU(x4, xEmu, offsetof(x64emu_t, flags));
                ORI(x4, x4, 1<<FLAGS_NO_TF);
                SW(x4, xEmu, offsetof(x64emu_t, flags));
                jump_to_epilog(dyn, addr, 0, ninst);
            }
            break;
        case 0x9E:
            INST_NAME("SAHF");
            SETFLAGS(X_CF | X_PF | X_AF | X_ZF | X_SF, SF_SUBSET, NAT_FLAGS_NOFUSION);
            ADDI(x1, xZR, ~0b11010101);
            AND(xFlags, xFlags, x1);
            NOT(x1, x1);
            SRLI(x2, xRAX, 8);
            AND(x1, x1, x2);
            OR(xFlags, xFlags, x1);
            SET_DFNONE();
            break;
        case 0x9F:
            INST_NAME("LAHF");
            READFLAGS(X_CF | X_PF | X_AF | X_ZF | X_SF);
            ANDI(x1, xFlags, 0b11010111); // leave reserved bits out (we are using one as OF2)
            SLLI(x1, x1, 8);
            MOV64x(x2, 0xffffffffffff00ffLL);
            AND(xRAX, xRAX, x2);
            OR(xRAX, xRAX, x1);
            break;
        case 0xA0:
            INST_NAME("MOV AL, Ob");
            if (rex.is32bits && rex.is67)
                u64 = F16S;
            else if (rex.is32bits || rex.is67)
                u64 = F32S;
            else
                u64 = F64;
            MOV64y(x1, u64);
            if (rex.seg) {
                grab_segdata(dyn, addr, ninst, x3, rex.seg);
                ADDxREGy(x1, x3, x1, x1);
            }
            lock = (rex.seg) ? 0 : isLockAddress(u64);
            SMREADLOCK(lock);
            LBU(x1, x1, 0);
            ANDI(xRAX, xRAX, ~0xff);
            OR(xRAX, xRAX, x1);
            break;
        case 0xA1:
            INST_NAME("MOV EAX, Od");
            MARKREGd(xRAX);
            if (rex.is32bits && rex.is67)
                u64 = F16S;
            else if (rex.is32bits || rex.is67)
                u64 = F32S;
            else
                u64 = F64;
            MOV64y(x1, u64);
            if (rex.seg) {
                grab_segdata(dyn, addr, ninst, x3, rex.seg);
                ADDxREGy(x1, x3, x1, x1);
            }
            lock = (rex.seg) ? 0 : isLockAddress(u64);
            SMREADLOCK(lock);
            LDxw(xRAX, x1, 0);
            break;
        case 0xA2:
            INST_NAME("MOV Ob, AL");
            if (rex.is32bits && rex.is67)
                u64 = F16S;
            else if (rex.is32bits || rex.is67)
                u64 = F32S;
            else
                u64 = F64;
            MOV64y(x1, u64);
            if (rex.seg) {
                grab_segdata(dyn, addr, ninst, x3, rex.seg);
                ADDxREGy(x1, x3, x1, x1);
            }
            lock = (rex.seg) ? 0 : isLockAddress(u64);
            SB(xRAX, x1, 0);
            SMWRITELOCK(lock);
            break;
        case 0xA3:
            INST_NAME("MOV Od, EAX");
            MARKREGs(xRAX);
            if (rex.is32bits && rex.is67)
                u64 = F16S;
            else if (rex.is32bits || rex.is67)
                u64 = F32S;
            else
                u64 = F64;
            MOV64y(x1, u64);
            if (rex.seg) {
                grab_segdata(dyn, addr, ninst, x3, rex.seg);
                ADDxREGy(x1, x3, x1, x1);
            }
            lock = (rex.seg) ? 0 : isLockAddress(u64);
            SDxw(xRAX, x1, 0);
            SMWRITELOCK(lock);
            break;
        case 0xA4:
            UP32_READ(xRSI);
            UP32_READ(xRDI);
            if (rex.rep) {
                INST_NAME("REP MOVSB");
                UP32_READ(xRCX);
                CBZ_NEXT(xRCX);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRSI);
                    ZEROUP(xRDI);
                }
                ANDI(x1, xFlags, 1 << F_DF);
                BNEZ_MARK2(x1);
                const int wide_address = !rex.is32bits && !rex.is67;
                ADDI(x5, xZR, 8);
                BLTU_MARK(xRCX, x5);
                if (wide_address) {
                    ANDI(x2, xRSI, 7);
                    ANDI(x1, xRDI, 7);
                    Bxx_gen(NE, MARK, x2, x1);
                    BEQ_MARKi(x2, xZR, 5);
                    ADDI(x6, xZR, 64);
                    BLTU_MARK(xRCX, x6);
                    MARKi(4);
                    LBU(x1, xRSI, 0);
                    SB(x1, xRDI, 0);
                    ADDI(xRSI, xRSI, 1);
                    ADDI(xRDI, xRDI, 1);
                    SUBI(xRCX, xRCX, 1);
                    ANDI(x2, xRSI, 7);
                    BNE_MARKi(x2, xZR, 4);
                    MARKi(5);
                    ADDI(x6, xZR, 32);
                    Bxx_gen(LTU, MARK3, xRCX, x6);
                    MARK4;
                    for (int copy = 0; copy < 4; ++copy) {
                        LD(x1, xRSI, 0);
                        SD(x1, xRDI, 0);
                        ADDI(xRSI, xRSI, 8);
                        ADDI(xRDI, xRDI, 8);
                        SUBI(xRCX, xRCX, 8);
                    }
                    Bxx_gen(GEU, MARK4, xRCX, x6);
                    BEQZ_MARKLOCK(xRCX);
                    BLTU_MARK(xRCX, x5);
                } else {
                    OR(x1, xRSI, xRDI);
                    ANDI(x1, x1, 7);
                    BNEZ_MARK(x1);
                }
                MARK3;
                LD(x1, xRSI, 0);
                SD(x1, xRDI, 0);
                ADDI(xRSI, xRSI, 8);
                ADDI(xRDI, xRDI, 8);
                SUBI(xRCX, xRCX, 8);
                BGEU_MARK3(xRCX, x5);
                BEQZ_MARKLOCK(xRCX);
                MARK; // Part with DF==0
                LBU(x1, xRSI, 0);
                SB(x1, xRDI, 0);
                ADDI(xRSI, xRSI, 1);
                ADDI(xRDI, xRDI, 1);
                SUBI(xRCX, xRCX, 1);
                BNEZ_MARK(xRCX);
                B_MARKLOCK_nocond;
                MARK2; // Part with DF==1
                if (wide_address) {
                    ADDI(x5, xZR, 2);
                    Bxx_gen(LTU, MARKLOCK2, xRCX, x5);
                    MARKSEG;
                    for (int copy = 0; copy < 2; ++copy) {
                        LBU(x1, xRSI, 0);
                        SB(x1, xRDI, 0);
                        SUBI(xRSI, xRSI, 1);
                        SUBI(xRDI, xRDI, 1);
                        SUBI(xRCX, xRCX, 1);
                    }
                    Bxx_gen(GEU, MARKSEG, xRCX, x5);
                    BEQZ_MARKLOCK(xRCX);
                    MARKLOCK2;
                }
                LBU(x1, xRSI, 0);
                SB(x1, xRDI, 0);
                SUBI(xRSI, xRSI, 1);
                SUBI(xRDI, xRDI, 1);
                SUBI(xRCX, xRCX, 1);
                BNEZ_MARK2(xRCX);
                MARKLOCK;
                // done
            } else {
                INST_NAME("MOVSB");
                GETDIR(x3, x1, 1);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRSI);
                    ZEROUP(xRDI);
                }
                LBU(x1, xRSI, 0);
                SB(x1, xRDI, 0);
                ADD(xRSI, xRSI, x3);
                ADD(xRDI, xRDI, x3);
            }
            SMWRITE();
            break;
        case 0xA5:
            UP32_READ(xRSI);
            UP32_READ(xRDI);
            if (rex.rep) {
                INST_NAME("REP MOVSD");
                UP32_READ(xRCX);
                CBZ_NEXT(xRCX);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRSI);
                    ZEROUP(xRDI);
                }
                const int vector_copy = cpuext.vector && cpuext.vlen >= 16 && !rex.is32bits && !rex.is67;
                const int sew = rex.w ? VECTOR_SEW64 : VECTOR_SEW32;
                const int element_bytes = 1 << sew;
                const int chunk_bytes = cpuext.vlen >= 32 ? 64 : 32;
                const int chunk_elements = chunk_bytes >> sew;
                const int page_shift = 12;
                ANDI(x1, xFlags, 1 << F_DF);
                BNEZ_MARK2(x1);
                if (vector_copy) {
                    ADDI(x2, xZR, 2 * chunk_elements);
                    Bxx_gen(GEU, MARK4, xRCX, x2);
                }
                MARK; // Part with DF==0
                LDxw(x1, xRSI, 0);
                SDxw(x1, xRDI, 0);
                ADDI(xRSI, xRSI, element_bytes);
                ADDI(xRDI, xRDI, element_bytes);
                SUBI(xRCX, xRCX, 1);
                BNEZ_MARK(xRCX);
                B_MARKLOCK_nocond;
                MARK2; // Part with DF==1
                LDxw(x1, xRSI, 0);
                SDxw(x1, xRDI, 0);
                SUBI(xRSI, xRSI, element_bytes);
                SUBI(xRDI, xRDI, element_bytes);
                SUBI(xRCX, xRCX, 1);
                BNEZ_MARK2(xRCX);
                if (vector_copy) {
                    B_MARKLOCK_nocond;
                    MARK4;
                    XOR(x3, xRSI, xRDI);
                    ANDI(x3, x3, chunk_bytes - 1);
                    BNEZ_MARK(x3);
                    ANDI(x3, xRSI, chunk_bytes - 1);
                    BEQ_MARKi(x3, xZR, 5);
                    ANDI(x3, x3, element_bytes - 1);
                    BNEZ_MARK(x3);
                    MARKi(4);
                    LDxw(x1, xRSI, 0);
                    SDxw(x1, xRDI, 0);
                    ADDI(xRSI, xRSI, element_bytes);
                    ADDI(xRDI, xRDI, element_bytes);
                    SUBI(xRCX, xRCX, 1);
                    ANDI(x3, xRSI, chunk_bytes - 1);
                    BNE_MARKi(x3, xZR, 4);
                    MARKi(5);
                    ADDI(x2, xZR, chunk_elements);
                    const int grouping = cpuext.vlen < chunk_bytes ? VECTOR_LMUL2 : VECTOR_LMUL1;
                    const int data = vpu_get_scratch_lmul(dyn, grouping);
                    MARK3;
                    LDxw(x1, xRSI, 0);
                    SDxw(x1, xRDI, 0);
                    SLLI(x4, xRSI, 64 - page_shift);
                    SLLI(x5, xRDI, 64 - page_shift);
                    BGEU(x4, x5, 8);
                    MV(x4, x5);
                    NOT(x4, x4);
                    SRLI(x4, x4, 64 - page_shift);
                    ADDI(x4, x4, 1);
                    ADD(x5, xRSI, x4);
                    ADDI(xRSI, xRSI, element_bytes);
                    ADDI(xRDI, xRDI, element_bytes);
                    SUBI(xRCX, xRCX, 1);
                    dyn->rvv.bits = 0;
                    rvv_set_config(dyn, ninst, x3, sew, grouping, chunk_elements - 1);
                    VLE_V(data, xRSI, sew, VECTOR_UNMASKED, VECTOR_NFIELD1);
                    VSE_V(data, xRDI, sew, VECTOR_UNMASKED, VECTOR_NFIELD1);
                    ADDI(xRSI, xRSI, chunk_bytes - element_bytes);
                    ADDI(xRDI, xRDI, chunk_bytes - element_bytes);
                    SUBI(xRCX, xRCX, chunk_elements - 1);
                    BEQZ_MARKLOCK(xRCX);
                    BLTU_MARK(xRCX, x2);
                    BEQ_MARK3(xRSI, x5);
                    rvv_set_config(dyn, ninst, x3, sew, grouping, chunk_elements);
                    MARKSEG;
                    VLE_V(data, xRSI, sew, VECTOR_UNMASKED, VECTOR_NFIELD1);
                    VSE_V(data, xRDI, sew, VECTOR_UNMASKED, VECTOR_NFIELD1);
                    ADDI(xRSI, xRSI, chunk_bytes);
                    ADDI(xRDI, xRDI, chunk_bytes);
                    SUBI(xRCX, xRCX, chunk_elements);
                    BEQZ_MARKLOCK(xRCX);
                    BLTU_MARK(xRCX, x2);
                    Bxx_gen(NE, MARKSEG, xRSI, x5);
                    B_MARK3_nocond;
                    dyn->rvv.bits = 0;
                }
                MARKLOCK;
                // done
            } else {
                INST_NAME("MOVSD");
                GETDIR(x3, x1, rex.w ? 8 : 4);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRSI);
                    ZEROUP(xRDI);
                }
                LDxw(x1, xRSI, 0);
                SDxw(x1, xRDI, 0);
                ADD(xRSI, xRSI, x3);
                ADD(xRDI, xRDI, x3);
            }
            SMWRITE();
            break;
        case 0xA6:
            UP32_READ(xRSI);
            UP32_READ(xRDI);
            switch (rex.rep) {
                case 1:
                case 2: {
                    const int compare_words = rex.rep == 2 && !rex.is32bits && !rex.is67;
                    UP32_READ(xRCX);
                    if (rex.rep == 1) {
                        INST_NAME("REPNZ CMPSB");
                    } else {
                        INST_NAME("REPZ CMPSB");
                    }
                    if (BOX64DRENV(dynarec_safeflags) > 1) {
                        READFLAGS(X_ALL);
                        SETFLAGS(X_ALL, SF_SET_NODF, NAT_FLAGS_NOFUSION);
                    } else
                        SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_NOFUSION);
                    CBZ_NEXT(xRCX);
                    if (rex.is67 && !rex.is32bits) {
                        ZEROUP(xRSI);
                        ZEROUP(xRDI);
                    }
                    ANDI(x1, xFlags, 1 << F_DF);
                    BNEZ_MARK2(x1);
                    if (compare_words) {
                        LBU(x1, xRSI, 0);
                        LBU(x2, xRDI, 0);
                        ADDI(xRSI, xRSI, 1);
                        ADDI(xRDI, xRDI, 1);
                        SUBI(xRCX, xRCX, 1);
                        BNE_MARK3(x1, x2);
                        BEQZ_MARK3(xRCX);
                        ADDI(x5, xZR, 15);
                        Bxx_gen(GEU, MARK4, xRCX, x5);
                    }
                    MARK; // Part with DF==0
                    for (int byte = 0; byte < (compare_words ? 2 : 1); ++byte) {
                        if (byte) {
                            BEQZ_MARK3(xRCX);
                        }
                        LBU(x1, xRSI, 0);
                        LBU(x2, xRDI, 0);
                        ADDI(xRSI, xRSI, 1);
                        ADDI(xRDI, xRDI, 1);
                        SUBI(xRCX, xRCX, 1);
                        if (rex.rep == 1) {
                            BEQ_MARK3(x1, x2);
                        } else {
                            BNE_MARK3(x1, x2);
                        }
                    }
                    BNEZ_MARK(xRCX);
                    B_MARK3_nocond;
                    MARK2; // Part with DF==1
                    for (int byte = 0; byte < (compare_words ? 2 : 1); ++byte) {
                        if (byte) {
                            BEQZ_MARK3(xRCX);
                        }
                        LBU(x1, xRSI, 0);
                        LBU(x2, xRDI, 0);
                        SUBI(xRSI, xRSI, 1);
                        SUBI(xRDI, xRDI, 1);
                        SUBI(xRCX, xRCX, 1);
                        if (rex.rep == 1) {
                            BEQ_MARK3(x1, x2);
                        } else {
                            BNE_MARK3(x1, x2);
                        }
                    }
                    BNEZ_MARK2(xRCX);
                    if (compare_words) {
                        B_MARK3_nocond;
                        MARK4;
                        XOR(x4, xRSI, xRDI);
                        ANDI(x4, x4, 7);
                        BNE_MARK(x4, xZR);
                        NEG(x4, xRSI);
                        ANDI(x4, x4, 7);
                        BEQ_MARKi(x4, xZR, 5);
                        MARKi(4);
                        LBU(x1, xRSI, 0);
                        LBU(x2, xRDI, 0);
                        ADDI(xRSI, xRSI, 1);
                        ADDI(xRDI, xRDI, 1);
                        SUBI(xRCX, xRCX, 1);
                        BNE_MARK3(x1, x2);
                        SUBI(x4, x4, 1);
                        BNE_MARKi(x4, xZR, 4);
                        MARKi(5);
                        ADDI(x5, xZR, 8);
                        MARKLOCK;
                        LD(x1, xRSI, 0);
                        LD(x2, xRDI, 0);
                        BNE_MARK(x1, x2);
                        ADDI(xRSI, xRSI, 8);
                        ADDI(xRDI, xRDI, 8);
                        SUBI(xRCX, xRCX, 8);
                        Bxx_gen(GEU, MARKLOCK, xRCX, x5);
                        BNEZ_MARK(xRCX);
                        SRLI(x1, x1, 56);
                        SRLI(x2, x2, 56);
                    }
                    MARK3; // end
                    emit_cmp8(dyn, ninst, x1, x2, x3, x4, x5, x6);
                    break;
                }
                default:
                    INST_NAME("CMPSB");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_NOFUSION);
                    GETDIR(x3, x1, 1);
                    if (rex.is67 && !rex.is32bits) {
                        ZEROUP(xRSI);
                        ZEROUP(xRDI);
                    }
                    LBU(x1, xRSI, 0);
                    LBU(x2, xRDI, 0);
                    ADD(xRSI, xRSI, x3);
                    ADD(xRDI, xRDI, x3);
                    emit_cmp8(dyn, ninst, x1, x2, x3, x4, x5, x6);
                    break;
            }
            break;
        case 0xA7:
            UP32_READ(xRSI);
            UP32_READ(xRDI);
            switch (rex.rep) {
                case 1:
                case 2:
                    UP32_READ(xRCX);
                    if (rex.rep == 1) {
                        INST_NAME("REPNZ CMPSD");
                    } else {
                        INST_NAME("REPZ CMPSD");
                    }
                    if (BOX64DRENV(dynarec_safeflags) > 1) {
                        READFLAGS(X_ALL);
                        SETFLAGS(X_ALL, SF_SET_NODF, NAT_FLAGS_NOFUSION);
                    } else
                        SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_NOFUSION);
                    CBZ_NEXT(xRCX);
                    if (rex.is67 && !rex.is32bits) {
                        ZEROUP(xRSI);
                        ZEROUP(xRDI);
                    }
                    ANDI(x1, xFlags, 1 << F_DF);
                    BNEZ_MARK2(x1);
                    MARK; // Part with DF==0
                    LDxw(x1, xRSI, 0);
                    LDxw(x2, xRDI, 0);
                    ADDI(xRSI, xRSI, rex.w ? 8 : 4);
                    ADDI(xRDI, xRDI, rex.w ? 8 : 4);
                    SUBI(xRCX, xRCX, 1);
                    if (rex.rep == 1) {
                        BEQ_MARK3(x1, x2);
                    } else {
                        BNE_MARK3(x1, x2);
                    }
                    BNEZ_MARK(xRCX);
                    B_MARK3_nocond;
                    MARK2; // Part with DF==1
                    LDxw(x1, xRSI, 0);
                    LDxw(x2, xRDI, 0);
                    SUBI(xRSI, xRSI, rex.w ? 8 : 4);
                    SUBI(xRDI, xRDI, rex.w ? 8 : 4);
                    SUBI(xRCX, xRCX, 1);
                    if (rex.rep == 1) {
                        BEQ_MARK3(x1, x2);
                    } else {
                        BNE_MARK3(x1, x2);
                    }
                    BNEZ_MARK2(xRCX);
                    MARK3; // end
                    emit_cmp32(dyn, ninst, rex, x1, x2, x3, x4, x5, x6);
                    break;
                default:
                    INST_NAME("CMPSD");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_NOFUSION);
                    GETDIR(x3, x1, rex.w ? 8 : 4);
                    if (rex.is67 && !rex.is32bits) {
                        ZEROUP(xRSI);
                        ZEROUP(xRDI);
                    }
                    LDxw(x1, xRSI, 0);
                    LDxw(x2, xRDI, 0);
                    ADD(xRSI, xRSI, x3);
                    ADD(xRDI, xRDI, x3);
                    emit_cmp32(dyn, ninst, rex, x1, x2, x3, x4, x5, x6);
                    break;
            }
            break;
        case 0xA8:
            INST_NAME("TEST AL, Ib");
            SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
            u8 = F8;
            ADDI(x2, xZR, u8);
            emit_test8(dyn, ninst, x2, xRAX, x3, x4, x5);
            break;
        case 0xA9:
            INST_NAME("TEST EAX, Id");
            SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_FUSION);
            i64 = F32S;
            MARKREGs(xRAX);
            emit_test32c(dyn, ninst, rex, xRAX, i64, x3, x4, x5);
            break;
        case 0xAA:
            UP32_READ(xRDI);
            UP32_READ(xRAX);
            if (rex.rep) {
                INST_NAME("REP STOSB");
                UP32_READ(xRCX);
                CBZ_NEXT(xRCX);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRDI);
                }
                ANDI(x1, xFlags, 1 << F_DF);
                BNEZ_MARK2(x1);
                const int wide_address = !rex.is32bits && !rex.is67;
                ADDI(x5, xZR, 8);
                BLTU_MARK(xRCX, x5);
                ANDI(x2, xRDI, 7);
                if (wide_address) {
                    BEQ_MARKi(x2, xZR, 5);
                    ADDI(x6, xZR, 64);
                    BLTU_MARK(xRCX, x6);
                    MARKi(4);
                    SB(xRAX, xRDI, 0);
                    ADDI(xRDI, xRDI, 1);
                    SUBI(xRCX, xRCX, 1);
                    ANDI(x2, xRDI, 7);
                    BNE_MARKi(x2, xZR, 4);
                    MARKi(5);
                } else {
                    BNEZ_MARK(x2);
                }
                TABLE64_(x2, 0x0101010101010101ULL);
                ANDI(x1, xRAX, 0xff);
                MUL(x1, x1, x2);
                if (wide_address) {
                    ADDI(x6, xZR, 32);
                    Bxx_gen(LTU, MARK3, xRCX, x6);
                    MARK4;
                    for (int store = 0; store < 4; ++store) {
                        SD(x1, xRDI, 0);
                        ADDI(xRDI, xRDI, 8);
                        SUBI(xRCX, xRCX, 8);
                    }
                    Bxx_gen(GEU, MARK4, xRCX, x6);
                    BEQZ_MARKLOCK(xRCX);
                    BLTU_MARK(xRCX, x5);
                }
                MARK3;
                SD(x1, xRDI, 0);
                ADDI(xRDI, xRDI, 8);
                SUBI(xRCX, xRCX, 8);
                BGEU_MARK3(xRCX, x5);
                BEQZ_MARKLOCK(xRCX);
                MARK; // Part with DF==0
                SB(xRAX, xRDI, 0);
                ADDI(xRDI, xRDI, 1);
                ADDI(xRCX, xRCX, -1);
                BNEZ_MARK(xRCX);
                B_MARKLOCK_nocond;
                MARK2; // Part with DF==1
                SB(xRAX, xRDI, 0);
                ADDI(xRDI, xRDI, -1);
                ADDI(xRCX, xRCX, -1);
                BNEZ_MARK2(xRCX);
                MARKLOCK;
                // done
            } else {
                INST_NAME("STOSB");
                GETDIR(x3, x1, 1);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRDI);
                }
                SB(xRAX, xRDI, 0);
                ADD(xRDI, xRDI, x3);
            }
            SMWRITE();
            break;
        case 0xAB:
            UP32_READ(xRDI);
            UP32_READ(xRAX);
            if (rex.rep) {
                INST_NAME("REP STOSD");
                UP32_READ(xRCX);
                CBZ_NEXT(xRCX);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRDI);
                }
                const int vector_fill = cpuext.vector && cpuext.vlen >= 16 && !rex.is32bits && !rex.is67;
                const int sew = rex.w ? VECTOR_SEW64 : VECTOR_SEW32;
                const int element_bytes = 1 << sew;
                const int chunk_bytes = cpuext.vlen >= 32 ? 64 : 32;
                const int chunk_elements = chunk_bytes >> sew;
                const int page_shift = 12;
                ANDI(x1, xFlags, 1 << F_DF);
                BNEZ_MARK2(x1);
                if (vector_fill) {
                    ADDI(x2, xZR, chunk_elements);
                    Bxx_gen(GEU, MARK4, xRCX, x2);
                }
                MARK; // Part with DF==0
                SDxw(xRAX, xRDI, 0);
                ADDI(xRDI, xRDI, element_bytes);
                SUBI(xRCX, xRCX, 1);
                BNEZ_MARK(xRCX);
                if (vector_fill) {
                    B_MARKLOCK_nocond;
                } else {
                    B_NEXT_nocond;
                }
                MARK2; // Part with DF==1
                if (vector_fill) {
                    ADDI(x2, xZR, 4);
                    Bxx_gen(LTU, MARKFNAN, xRCX, x2);
                    MARKLOCK2;
                    for (int store = 0; store < 4; ++store) {
                        SDxw(xRAX, xRDI, 0);
                        SUBI(xRDI, xRDI, element_bytes);
                        SUBI(xRCX, xRCX, 1);
                    }
                    Bxx_gen(GEU, MARKLOCK2, xRCX, x2);
                    BEQZ_MARKLOCK(xRCX);
                    MARKFNAN;
                }
                SDxw(xRAX, xRDI, 0);
                SUBI(xRDI, xRDI, element_bytes);
                SUBI(xRCX, xRCX, 1);
                if (vector_fill) {
                    Bxx_gen(NE, MARKFNAN, xRCX, xZR);
                } else {
                    BNEZ_MARK2(xRCX);
                }
                if (vector_fill) {
                    B_MARKLOCK_nocond;
                    MARK4;
                    ANDI(x3, xRDI, chunk_bytes - 1);
                    BEQ_MARKi(x3, xZR, 5);
                    ANDI(x3, x3, element_bytes - 1);
                    BNEZ_MARK(x3);
                    ADDI(x3, xZR, 2 * chunk_elements);
                    BLTU_MARK(xRCX, x3);
                    MARKi(4);
                    SDxw(xRAX, xRDI, 0);
                    ADDI(xRDI, xRDI, element_bytes);
                    SUBI(xRCX, xRCX, 1);
                    ANDI(x3, xRDI, chunk_bytes - 1);
                    BNE_MARKi(x3, xZR, 4);
                    MARKi(5);
                    const int grouping = cpuext.vlen < chunk_bytes ? VECTOR_LMUL2 : VECTOR_LMUL1;
                    const int pattern = vpu_get_scratch_lmul(dyn, grouping);
                    MARK3;
                    SDxw(xRAX, xRDI, 0);
                    SRLI(x5, xRDI, page_shift);
                    ADDI(x5, x5, 1);
                    SLLI(x5, x5, page_shift);
                    ADDI(xRDI, xRDI, element_bytes);
                    SUBI(xRCX, xRCX, 1);
                    dyn->rvv.bits = 0;
                    rvv_set_config(dyn, ninst, x3, sew, grouping, chunk_elements - 1);
                    VMV_V_X(pattern, xRAX);
                    VSE_V(pattern, xRDI, sew, VECTOR_UNMASKED, VECTOR_NFIELD1);
                    ADDI(xRDI, xRDI, chunk_bytes - element_bytes);
                    SUBI(xRCX, xRCX, chunk_elements - 1);
                    BEQZ_MARKLOCK(xRCX);
                    Bxx_gen(LTU, MARK, xRCX, x2);
                    BEQ_MARK3(xRDI, x5);
                    rvv_set_config(dyn, ninst, x3, sew, grouping, chunk_elements);
                    VMV_V_X(pattern, xRAX);
                    MARKSEG;
                    VSE_V(pattern, xRDI, sew, VECTOR_UNMASKED, VECTOR_NFIELD1);
                    ADDI(xRDI, xRDI, chunk_bytes);
                    SUBI(xRCX, xRCX, chunk_elements);
                    BEQZ_MARKLOCK(xRCX);
                    Bxx_gen(LTU, MARK, xRCX, x2);
                    Bxx_gen(NE, MARKSEG, xRDI, x5);
                    B_MARK3_nocond;
                    dyn->rvv.bits = 0;
                }
                MARKLOCK;
                // done
            } else {
                INST_NAME("STOSD");
                GETDIR(x3, x1, rex.w ? 8 : 4);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRDI);
                }
                SDxw(xRAX, xRDI, 0);
                ADD(xRDI, xRDI, x3);
            }
            SMWRITE();
            break;
        case 0xAC:
            UP32_READ(xRSI);
            UP32_READ(xRAX);
            if (rex.rep) {
                const int load_words = !rex.is32bits && !rex.is67;
                INST_NAME("REP LODSB");
                UP32_READ(xRCX);
                CBZ_NEXT(xRCX);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRSI);
                }
                ANDI(x4, xRAX, ~0xff);
                ANDI(x1, xFlags, 1 << F_DF);
                if (load_words) {
                    ADDI(x3, xZR, 16);
                }
                BNEZ_MARK2(x1);
                if (load_words) {
                    Bxx_gen(GEU, MARK3, xRCX, x3);
                }
                MARK; // Part with DF==0
                LBU(x2, xRSI, 0);
                OR(xRAX, x4, x2);
                ADDI(xRSI, xRSI, 1);
                SUBI(xRCX, xRCX, 1);
                BNEZ_MARK(xRCX);
                B_MARKLOCK_nocond;
                MARK2; // Part with DF==1
                MARKSEG;
                LBU(x2, xRSI, 0);
                OR(xRAX, x4, x2);
                SUBI(xRSI, xRSI, 1);
                SUBI(xRCX, xRCX, 1);
                Bxx_gen(NE, MARKSEG, xRCX, xZR);
                B_MARKLOCK_nocond;
                if (load_words) {
                    MARK3;
                    NEG(x5, xRSI);
                    ANDI(x5, x5, 7);
                    for (int byte = 0; byte < 7; ++byte) {
                        Bxx_gen(EQ, MARKLOCK2, x5, xZR);
                        LBU(x1, xRSI, 0);
                        OR(xRAX, x4, x1);
                        ADDI(xRSI, xRSI, 1);
                        SUBI(xRCX, xRCX, 1);
                        SUBI(x5, x5, 1);
                    }
                    MARKLOCK2;
                    ADDI(x3, xZR, 8);
                    LD(x2, xRSI, 0);
                    SRLI(x2, x2, 56);
                    OR(xRAX, x4, x2);
                    ADDI(xRSI, xRSI, 8);
                    SUBI(xRCX, xRCX, 8);
                    Bxx_gen(GEU, MARKLOCK2, xRCX, x3);
                    BNEZ_MARK(xRCX);
                    B_MARKLOCK_nocond;
                }
                MARKLOCK;
            } else {
                INST_NAME("LODSB");
                GETDIR(x1, x2, 1);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRSI);
                }
                LBU(x2, xRSI, 0);
                ADD(xRSI, xRSI, x1);
                ANDI(xRAX, xRAX, ~0xff);
                OR(xRAX, xRAX, x2);
            }
            break;
        case 0xAD:
            UP32_READ(xRSI);
            if (rex.rep) {
                INST_NAME("REP LODSD");
                UP32_READ(xRCX);
                CBZ_NEXT(xRCX);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRSI);
                }
                ANDI(x1, xFlags, 1 << F_DF);
                BNEZ_MARK2(x1);
                MARK; // Part with DF==0
                LDxw(xRAX, xRSI, 0);
                ADDI(xRSI, xRSI, rex.w ? 8 : 4);
                SUBI(xRCX, xRCX, 1);
                BNEZ_MARK(xRCX);
                B_MARKLOCK_nocond;
                MARK2; // Part with DF==1
                LDxw(xRAX, xRSI, 0);
                SUBI(xRSI, xRSI, rex.w ? 8 : 4);
                SUBI(xRCX, xRCX, 1);
                BNEZ_MARK2(xRCX);
                MARKLOCK;
            } else {
                INST_NAME("LODSD");
                GETDIR(x1, x2, rex.w ? 8 : 4);
                if (rex.is67 && !rex.is32bits) {
                    ZEROUP(xRSI);
                }
                LDxw(xRAX, xRSI, 0);
                ADD(xRSI, xRSI, x1);
            }
            break;
        case 0xAE:
            UP32_READ(xRDI);
            UP32_READ(xRAX);
            switch (rex.rep) {
                case 1:
                case 2: {
                    const int has_byte_search = cpuext.zbb || cpuext.xtheadbb;
                    const int scan_words = !rex.is32bits && !rex.is67 && (rex.rep == 2 || has_byte_search);
                    UP32_READ(xRCX);
                    if (rex.rep == 1) {
                        INST_NAME("REPNZ SCASB");
                    } else {
                        INST_NAME("REPZ SCASB");
                    }
                    if (BOX64DRENV(dynarec_safeflags) > 1) {
                        READFLAGS(X_ALL);
                        SETFLAGS(X_ALL, SF_SET_NODF, NAT_FLAGS_NOFUSION);
                    } else
                        SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_NOFUSION);
                    CBZ_NEXT(xRCX);
                    ANDI(x1, xRAX, 0xff);
                    if (rex.is67 && !rex.is32bits) {
                        ZEROUP(xRDI);
                    }
                    ANDI(x2, xFlags, 1 << F_DF);
                    BNEZ_MARK2(x2);
                    if (scan_words) {
                        ADDI(x5, xZR, 32);
                        Bxx_gen(GEU, MARK4, xRCX, x5);
                    }
                    MARK; // Part with DF==0
                    for (int byte = 0; byte < (scan_words ? 2 : 1); ++byte) {
                        if (byte) {
                            BEQZ_MARK3(xRCX);
                        }
                        LBU(x2, xRDI, 0);
                        ADDI(xRDI, xRDI, 1);
                        SUBI(xRCX, xRCX, 1);
                        if (rex.rep == 1) {
                            BEQ_MARK3(x1, x2);
                        } else {
                            BNE_MARK3(x1, x2);
                        }
                    }
                    BNE_MARK(xRCX, xZR);
                    B_MARK3_nocond;
                    MARK2; // Part with DF==1
                    for (int byte = 0; byte < (scan_words ? 2 : 1); ++byte) {
                        if (byte) {
                            BEQZ_MARK3(xRCX);
                        }
                        LBU(x2, xRDI, 0);
                        SUBI(xRDI, xRDI, 1);
                        SUBI(xRCX, xRCX, 1);
                        if (rex.rep == 1) {
                            BEQ_MARK3(x1, x2);
                        } else {
                            BNE_MARK3(x1, x2);
                        }
                    }
                    BNE_MARK2(xRCX, xZR);
                    if (scan_words) {
                        B_MARK3_nocond;
                        MARK4;
                        NEG(x4, xRDI);
                        ANDI(x4, x4, 7);
                        BEQ_MARKi(x4, xZR, 5);
                        MARKi(4);
                        LBU(x2, xRDI, 0);
                        ADDI(xRDI, xRDI, 1);
                        SUBI(xRCX, xRCX, 1);
                        if (rex.rep == 1) {
                            BEQ_MARK3(x1, x2);
                        } else {
                            BNE_MARK3(x1, x2);
                        }
                        SUBI(x4, x4, 1);
                        BNE_MARKi(x4, xZR, 4);
                        MARKi(5);
                        TABLE64_(x6, 0x0101010101010101ULL);
                        MUL(x6, x6, x1);
                        ADDI(x5, xZR, 8);
                        if (rex.rep == 1 && cpuext.zbb) {
                            ADDI(x3, xZR, -1);
                        }
                        MARKLOCK;
                        LD(x2, xRDI, 0);
                        XOR(x4, x2, x6);
                        if (rex.rep == 1 && cpuext.zbb) {
                            ORCB(x4, x4);
                            BNE_MARKLOCK2(x4, x3);
                        } else if (has_byte_search) {
                            if (rex.rep == 1) {
                                TH_TSTNBZ(x4, x4);
                            }
                            BNEZ_MARKLOCK2(x4);
                        } else {
                            BNEZ_MARK(x4);
                        }
                        ADDI(xRDI, xRDI, 8);
                        SUBI(xRCX, xRCX, 8);
                        Bxx_gen(GEU, MARKLOCK, xRCX, x5);
                        BNEZ_MARK(xRCX);
                        SRLI(x2, x2, 56);
                        if (has_byte_search) {
                            B_MARK3_nocond;
                            MARKLOCK2;
                            if (cpuext.zbb) {
                                if (rex.rep == 1) {
                                    NOT(x4, x4);
                                }
                                CTZ(x4, x4);
                            } else {
                                TH_REV(x4, x4);
                                TH_FF1(x4, x4);
                            }
                            if (rex.rep == 1) {
                                MV(x2, x1);
                            } else {
                                ANDI(x5, x4, -8);
                                SRL(x2, x2, x5);
                                ANDI(x2, x2, 0xff);
                            }
                            SRLI(x4, x4, 3);
                            ADDI(x4, x4, 1);
                            ADD(xRDI, xRDI, x4);
                            SUB(xRCX, xRCX, x4);
                        }
                    }
                    MARK3; // end
                    emit_cmp8(dyn, ninst, x1, x2, x3, x4, x5, x6);
                    break;
                }
                default:
                    INST_NAME("SCASB");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_NOFUSION);
                    GETDIR(x3, x1, 1);
                    ANDI(x1, xRAX, 0xff);
                    if (rex.is67 && !rex.is32bits) {
                        ZEROUP(xRDI);
                    }
                    LBU(x2, xRDI, 0);
                    ADD(xRDI, xRDI, x3);
                    emit_cmp8(dyn, ninst, x1, x2, x3, x4, x5, x6);
                    break;
            }
            break;
        case 0xAF:
            UP32_READ(xRDI);
            UP32_READ(xRAX);
            switch (rex.rep) {
                case 1:
                case 2:
                    UP32_READ(xRCX);
                    if (rex.rep == 1) {
                        INST_NAME("REPNZ SCASD");
                    } else {
                        INST_NAME("REPZ SCASD");
                    }
                    if (BOX64DRENV(dynarec_safeflags) > 1) {
                        READFLAGS(X_ALL);
                        SETFLAGS(X_ALL, SF_SET_NODF, NAT_FLAGS_NOFUSION);
                    } else
                        SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_NOFUSION);
                    CBZ_NEXT(xRCX);
                    if (rex.w) {
                        MV(x1, xRAX);
                    } else {
                        ZEXTW2(x1, xRAX);
                    }
                    if (rex.is67 && !rex.is32bits) {
                        ZEROUP(xRDI);
                    }
                    ANDI(x2, xFlags, 1 << F_DF);
                    BNEZ_MARK2(x2);
                    MARK; // Part with DF==0
                    LDxw(x2, xRDI, 0);
                    ADDI(xRDI, xRDI, rex.w ? 8 : 4);
                    SUBI(xRCX, xRCX, 1);
                    if (rex.rep == 1) {
                        BEQ_MARK3(x1, x2);
                    } else {
                        BNE_MARK3(x1, x2);
                    }
                    BNE_MARK(xRCX, xZR);
                    B_MARK3_nocond;
                    MARK2; // Part with DF==1
                    LDxw(x2, xRDI, 0);
                    SUBI(xRDI, xRDI, rex.w ? 8 : 4);
                    SUBI(xRCX, xRCX, 1);
                    if (rex.rep == 1) {
                        BEQ_MARK3(x1, x2);
                    } else {
                        BNE_MARK3(x1, x2);
                    }
                    BNE_MARK2(xRCX, xZR);
                    MARK3; // end
                    emit_cmp32(dyn, ninst, rex, x1, x2, x3, x4, x5, x6);
                    break;
                default:
                    INST_NAME("SCASD");
                    SETFLAGS(X_ALL, SF_SET_PENDING, NAT_FLAGS_NOFUSION);
                    GETDIR(x3, x1, rex.w ? 8 : 4);
                    if (rex.is67 && !rex.is32bits) {
                        ZEROUP(xRDI);
                    }
                    LDxw(x2, xRDI, 0);
                    ADD(xRDI, xRDI, x3);
                    emit_cmp32(dyn, ninst, rex, xRAX, x2, x3, x4, x5, x6);
                    break;
            }
            break;
        case 0xB0:
        case 0xB1:
        case 0xB2:
        case 0xB3:
            INST_NAME("MOV xL, Ib");
            u8 = F8;
            SCRATCH_USAGE(0);
            if (rex.rex)
                gb1 = TO_NAT((opcode & 7) + (rex.b << 3));
            else
                gb1 = TO_NAT(opcode & 3);
            ANDI(gb1, gb1, ~0xff);
            ORI(gb1, gb1, u8);
            break;
        case 0xB4:
        case 0xB5:
        case 0xB6:
        case 0xB7:
            INST_NAME("MOV xH, Ib");
            u8 = F8;
            if (rex.rex) {
                gb1 = TO_NAT((opcode & 7) + (rex.b << 3));
                ANDI(gb1, gb1, ~0xff);
                ORI(gb1, gb1, u8);
            } else {
                MOV32w(x1, u8);
                gb1 = TO_NAT(opcode & 3);
                MOV64x(x2, 0xffffffffffff00ffLL);
                AND(gb1, gb1, x2);
                SLLI(x1, x1, 8);
                OR(gb1, gb1, x1);
            }
            break;
        case 0xB8:
        case 0xB9:
        case 0xBA:
        case 0xBB:
        case 0xBC:
        case 0xBD:
        case 0xBE:
        case 0xBF:
            INST_NAME("MOV Reg, Id");
            gd = TO_NAT((opcode & 7) + (rex.b << 3));
            MARKREGd(gd);
            if (rex.w) {
                u64 = F64;
                MOV64xss(gd, u64, x1, x2);
            } else {
                SCRATCH_USAGE(0);
                u32 = F32;
                MOV32w(gd, u32);
                UP32_ZERO(gd);
            }
            break;
        default:
            DEFAULT;
    }

    return addr;
}
