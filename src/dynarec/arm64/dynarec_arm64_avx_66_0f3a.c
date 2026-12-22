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
#include "my_cpuid.h"
#include "emu/x87emu_private.h"
#include "emu/x64shaext.h"

#include "arm64_printer.h"
#include "dynarec_arm64_private.h"
#include "dynarec_arm64_functions.h"
#include "../dynarec_helper.h"

uintptr_t dynarec64_AVX_66_0F3A(dynarec_arm_t* dyn, uintptr_t addr, uintptr_t ip, int ninst, vex_t vex, int* ok, int* need_epilog)
{
    (void)ip; (void)need_epilog;

    uint8_t opcode = F8;
    uint8_t nextop, u8;
    uint8_t gd, ed;
    uint8_t wback, wb1, wb2;
    uint8_t eb1, eb2, gb1, gb2;
    int32_t i32, i32_;
    int cacheupd = 0;
    int v0, v1, v2;
    int q0, q1, q2;
    int d0, d1, d2;
    int s0;
    uint64_t tmp64u;
    int64_t j64;
    int64_t fixedaddress;
    int unscaled;
    MAYUSE(wb1);
    MAYUSE(wb2);
    MAYUSE(eb1);
    MAYUSE(eb2);
    MAYUSE(gb1);
    MAYUSE(gb2);
    MAYUSE(q0);
    MAYUSE(q1);
    MAYUSE(d0);
    MAYUSE(d1);
    MAYUSE(s0);
    MAYUSE(j64);
    MAYUSE(cacheupd);
    #if STEP > 1
    static const int8_t round_round[] = { 0, 2, 1, 3};
    #endif

    rex_t rex = vex.rex;

    switch(opcode) {
        case 0x00:
        case 0x01: {
            if(opcode) {INST_NAME("VPERMPD Gx, Ex, Imm8");} else {INST_NAME("VPERMQ Gx, Ex, Imm8");}
            nextop = F8;
            GETGX_empty_EX(v0, q0, 1);
            u8 = F8;
            const unsigned lower = u8 & 15;
            const unsigned upper = u8 >> 4;
            const int upper_uses_low_source = !(upper & 2) || !(upper & 8);
            const int delay_low = v0 == q0 && lower != 4 && upper_uses_low_source && lower != upper;
            int result_low = delay_low ? fpu_get_scratch(dyn, ninst) : v0;
            if (!MODREG) q1 = fpu_get_scratch(dyn, ninst);
            GETGY_empty_EY(v1, q1);
            for (int half = 0; half < 2; ++half) {
                if (half && lower == upper) {
                    VMOVQ(v1, v0);
                    break;
                }
                unsigned selector = half ? upper : lower;
                unsigned first = selector & 3;
                unsigned second = selector >> 2;
                int first_source = (first & 2) ? q1 : q0;
                int second_source = (second & 2) ? q1 : q0;
                int dest = half ? v1 : result_low;
                if (first == second) {
                    VDUPQ_64(dest, first_source, first & 1);
                } else if (first_source == second_source) {
                    if (first & 1) VEXTQ_8(dest, first_source, first_source, 8);
                    else if (dest != first_source) VMOVQ(dest, first_source);
                } else if ((first & 1) == (second & 1)) {
                    if (first & 1) VZIP2Q_64(dest, first_source, second_source);
                    else VZIP1Q_64(dest, first_source, second_source);
                } else if (first & 1) {
                    VEXTQ_8(dest, first_source, second_source, 8);
                } else if (dest == second_source) {
                    VMOVeD(dest, 0, first_source, 0);
                } else {
                    if (dest != first_source) VMOVQ(dest, first_source);
                    VMOVeD(dest, 1, second_source, 1);
                }
            }
            if (delay_low) VMOVQ(v0, result_low);
            break;
        }
        case 0x02:
        case 0x0C:
            if (opcode == 0x02) { INST_NAME("VPBLENDD Gx, Vx, Ex, u8"); }
            else { INST_NAME("VBLENDPS Gx, Vx, Ex, Ib"); }
            nextop = F8;
            for (int l = 0; l < 1 + vex.l; ++l) {
                if (!l) {
                    GETGX_empty_VXEX(v0, v2, v1, 1);
                    u8 = F8;
                    if ((u8 & 15) == 5 || (u8 & 15) == 10 || (vex.l && (u8 >> 4 == 5 || u8 >> 4 == 10)))
                        q0 = fpu_get_scratch(dyn, ninst);
                } else {
                    GETGY_empty_VYEY(v0, v2, v1);
                }
                unsigned lanes = (u8 >> (4 * l)) & 15;
                if (v2 == v1 || !lanes || lanes == 15) {
                    int source = lanes == 15 ? v1 : v2;
                    if (v0 != source) VMOVQ(v0, source);
                } else if (lanes == 5 || lanes == 10) {
                    VREV64Q_32(q0, v1);
                    if (lanes == 5) VTRNQ2_32(v0, q0, v2);
                    else VTRNQ1_32(v0, v2, q0);
                } else {
                    int base = v2;
                    int source = v1;
                    if (v0 == v1 || (v0 != v2 && __builtin_popcount(lanes) > 2)) {
                        base = v1;
                        source = v2;
                        lanes ^= 15;
                    }
                    if (v0 != base) VMOVQ(v0, base);
                    if ((lanes & 3) == 3) {
                        VMOVeD(v0, 0, source, 0);
                        lanes &= ~3;
                    }
                    if ((lanes & 12) == 12) {
                        VMOVeD(v0, 1, source, 1);
                        lanes &= ~12;
                    }
                    for (int lane = 0; lane < 4; ++lane) {
                        if (lanes & (1 << lane)) VMOVeS(v0, lane, source, lane);
                    }
                }
            }
            if(!vex.l) YMM0(gd);
            break;

        case 0x04:
            INST_NAME("VPERMILPS Gx, Ex, Imm8");
            nextop = F8;
            for (int half = 0; half < 1 + vex.l; ++half) {
                if (!half) {
                    GETGX_empty_EX(v0, v1, 1);
                    u8 = F8;
                } else {
                    GETGY_empty_EY(v0, v1);
                }
                switch (u8) {
                    case 0x00:
                    case 0x55:
                    case 0xAA:
                    case 0xFF:
                        VDUPQ_32(v0, v1, u8 & 3);
                        break;
                    case 0x44:
                    case 0xEE:
                        VDUPQ_64(v0, v1, u8 >> 7);
                        break;
                    case 0x50:
                        VZIP1Q_32(v0, v1, v1);
                        break;
                    case 0xFA:
                        VZIP2Q_32(v0, v1, v1);
                        break;
                    case 0xA0:
                        VTRNQ1_32(v0, v1, v1);
                        break;
                    case 0xF5:
                        VTRNQ2_32(v0, v1, v1);
                        break;
                    case 0xB1:
                        VREV64Q_32(v0, v1);
                        break;
                    case 0x39:
                        VEXTQ_8(v0, v1, v1, 4);
                        break;
                    case 0x4E:
                        VEXTQ_8(v0, v1, v1, 8);
                        break;
                    case 0x93:
                        VEXTQ_8(v0, v1, v1, 12);
                        break;
                    case 0xE4:
                        if (v0 != v1) VMOVQ(v0, v1);
                        break;
                    default:
                        if (!half) {
                            const uint64_t lane_bytes[] = {0x03020100, 0x07060504, 0x0b0a0908, 0x0f0e0d0c};
                            uint64_t mask_low = lane_bytes[u8 & 3] | (lane_bytes[(u8 >> 2) & 3] << 32);
                            uint64_t mask_high = lane_bytes[(u8 >> 4) & 3] | (lane_bytes[u8 >> 6] << 32);
                            q1 = fpu_get_scratch(dyn, ninst);
                            TABLE64_(x1, mask_low);
                            FMOVDx(q1, x1);
                            if (mask_low == mask_high) {
                                VDUPQ_64(q1, q1, 0);
                            } else {
                                TABLE64_(x1, mask_high);
                                VMOVQDfrom(q1, 1, x1);
                            }
                        }
                        VTBLQ1_8(v0, v1, q1);
                        break;
                }
            }
            if (!vex.l) YMM0(gd);
            break;
        case 0x05:
            INST_NAME("VPERMILD Gx, Ex, Imm8");
            nextop = F8;
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) {
                    GETGX_empty_EX(v0, v1, 1);
                    u8 = F8;
                } else {
                    GETGY_empty_EY(v0, v1);
                }
                switch(((u8>>(l*2))&3)) {
                    case 0b00:
                    case 0b11:
                        VDUPQ_64(v0, v1, ((u8>>(l*2))&1));
                        break;
                    case 0b10:
                        if(v0!=v1) VMOVQ(v0, v1);
                        break;
                    case 0b01:
                       VEXTQ_8(v0, v1, v1, 8); // invert 64bits values
                       break;
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        case 0x06:
        case 0x46:
            if(opcode==0x06) { INST_NAME("VPERM2F128 Gx, Vx, Ex, Imm8"); } else { INST_NAME("VPERM2I128 Gx, Vx, Ex, Imm8"); }
            nextop = F8;
            if(!vex.l) UDF(0);
            if(MODREG) {
                s0 = (nextop&7)+(rex.b<<3);
                v1 = sse_get_reg(dyn, ninst, x1, s0, 0);
            } else {
                s0 = -1;
                v1 = fpu_get_scratch(dyn, ninst);
                addr = geted(dyn, addr, ninst, nextop, &ed, x3, &fixedaddress, NULL, 0xffe<<4, 15, rex, NULL, 0, 1);
            }
            u8 = F8;
            GETVX(v2, 0);
            GETGX_empty(v0);
            if((v0==v2) && ((u8&0b10110000)==0)) {
                q0 = fpu_get_scratch(dyn, ninst);
                VMOVQ(q0, v2);
                v2 = q0;
            }
            if((v0==v1) && ((u8&0b10110000)==0x20)) {
                q1 = fpu_get_scratch(dyn, ninst);
                VMOVQ(q1, v1);
                v1 = q1;
            }
            switch(u8&0b1011) {
                case 0: if(v0!=v2) VMOVQ(v0, v2); break;
                case 1: d2 = ymm_get_reg(dyn, ninst, x1, vex.v, 0, gd, s0, -1); VMOVQ(v0, d2); break;
                case 2: if(MODREG) { if(v0!=v1) VMOVQ(v0, v1); } else { VLDR128_U12(v0, ed, fixedaddress); } break;
                case 3: if(MODREG) { d1 = ymm_get_reg(dyn, ninst, x1, s0, 0, gd, vex.v, -1); VMOVQ(v0, d1); } else { VLDR128_U12(v0, ed, fixedaddress+16); } break;
                default: VEORQ(v0, v0, v0);
            }
            if((u8&0b10110000)==0x10) { if((u8&0b1011)!=1) d2 = ymm_get_reg(dyn, ninst, x1, vex.v, 0, gd, s0, -1); }
            if(MODREG && ((u8&0b10110000)==0x30)) { if((u8&0b1011)!=3) d1 = ymm_get_reg(dyn, ninst, x1, s0, 0, gd, vex.v, -1); }
            v0 = ymm_get_reg_empty(dyn, ninst, x1, gd, vex.v, s0, -1);
            switch((u8>>4)&0b1011) {
                case 0: VMOVQ(v0, v2); break;
                case 1: if(v0!=d2) VMOVQ(v0, d2); break;
                case 2: if(MODREG) { if(v0!=v1) VMOVQ(v0, v1); } else { VLDR128_U12(v0, ed, fixedaddress); } break;
                case 3: if(MODREG) { if(v0!=d1) VMOVQ(v0, d1); } else { VLDR128_U12(v0, ed, fixedaddress+16); } break;
                default: VEORQ(v0, v0, v0);
            }
            break;

        case 0x08:
            INST_NAME("VROUNDPS Gx, Ex, Ib");
            nextop = F8;
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) { GETGX_empty_EX(v0, v1, 1); u8 = F8; } else { GETGY_empty_EY(v0, v1); }
                if(u8&4) {
                    VFRINTISQ(v0, v1);
                } else {
                    VFRINTRSQ(v0, v1, round_round[u8&3]);
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        case 0x09:
            INST_NAME("VROUNDPD Gx, Ex, Ib");
            nextop = F8;
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) { GETGX_empty_EX(v0, v1, 1); u8 = F8; } else { GETGY_empty_EY(v0, v1); }
                if(u8&4) {
                    VFRINTIDQ(v0, v1);
                } else {
                    VFRINTRDQ(v0, v1, round_round[u8&3]);
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        case 0x0A:
            INST_NAME("VROUNDSS Gx, Vx, Ex, Ib");
            nextop = F8;
            GETEXSS(v1, 0, 1);
            GETGX_empty_VX(v0, v2);
            u8 = F8;
            d1 = fpu_get_scratch(dyn, ninst);
            if(u8&4) {
                FRINTXS(d1, v1);
            } else {
                FRINTRRS(d1, v1, round_round[u8&3]);
            }
            if(v0!=v2) VMOVQ(v0, v2);
            VMOVeS(v0, 0, d1, 0);
            YMM0(gd);
            break;
        case 0x0B:
            INST_NAME("VROUNDSD Gx, Vx, Ex, Ib");
            nextop = F8;
            GETEXSD(v1, 0, 1);
            GETGX_empty_VX(v0, v2);
            u8 = F8;
            d1 = v0 == v2 ? fpu_get_scratch(dyn, ninst) : v0;
            if(u8&4) {
                FRINTXD(d1, v1);
            } else {
                FRINTRRD(d1, v1, round_round[u8&3]);
            }
            if (v0 == v2) VMOVeD(v0, 0, d1, 0);
            else VMOVeD(v0, 1, v2, 1);
            YMM0(gd);
            break;
        case 0x0D:
            INST_NAME("VBLENDPD Gx, Vx, Ex, Ib");
            nextop = F8;
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) { GETGX_empty_VXEX(q0, q2, q1, 1); u8 = F8; } else { GETGY_empty_VYEY(q0, q2, q1); }
                switch((u8>>(l*2))&3) {
                    case 0b00: if(q0!=q2) VMOVQ(q0, q2); break;    //  VxVx
                    case 0b01: if(q0!=q1) VMOVeD(q0, 0, q1, 0); if(q0!=q2) VMOVeD(q0, 1, q2, 1); break; // Ex[0]Vx[1]
                    case 0b10: if(q0!=q2) VMOVeD(q0, 0, q2, 0); if(q0!=q1) VMOVeD(q0, 1, q1, 1); break; // Vx[0]Ex[1]
                    case 0b11: if(q0!=q1) VMOVQ(q0, q1); break;    //  ExEx
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        case 0x0E: {
            INST_NAME("VPBLENDW Gx, Vx, Ex, u8");
            nextop = F8;
            q0 = fpu_get_scratch(dyn, ninst);
            int mask_loaded = 0;
            for (int l = 0; l < 1 + vex.l; ++l) {
                if (!l) { GETGX_empty_VXEX(v0, v2, v1, 1); u8 = F8; } else { GETGY_empty_VYEY(v0, v2, v1); }
                if (v2 == v1 || !u8 || u8 == 0xff) {
                    int source = u8 == 0xff ? v1 : v2;
                    if (v0 != source) VMOVQ(v0, source);
                } else {
                    unsigned lanes = u8;
                    int base = v2;
                    int source = v1;
                    if (v0 == v1 || (v0 != v2 && __builtin_popcount(u8) > 4)) {
                        base = v1;
                        source = v2;
                        lanes ^= 0xff;
                    }
                    if (v0 != base) VMOVQ(v0, base);
                    if (!(lanes & (lanes - 1))) {
                        int lane = __builtin_ctz(lanes);
                        VMOVeH(v0, lane, source, lane);
                    } else if (lanes == 0x0f || lanes == 0xf0) {
                        VMOVeD(v0, lanes >> 7, source, lanes >> 7);
                    } else {
                        if (!mask_loaded) {
                            if ((u8 & 15) == (u8 >> 4)) {
                                unsigned byte_mask = 0;
                                for (int lane = 0; lane < 4; ++lane) {
                                    if (u8 & (1 << lane)) byte_mask |= 3 << (2 * lane);
                                }
                                MOVIQ_64(q0, byte_mask);
                            } else {
                                MOVI_64(q0, u8);
                                SXTL_8(q0, q0);
                            }
                            mask_loaded = 1;
                        }
                        if (base == v1) VBIFQ(v0, source, q0);
                        else VBITQ(v0, source, q0);
                    }
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        }
        case 0x0F:
            INST_NAME("VPALIGNR Gx, Vx, Ex, Ib");
            nextop = F8;
            d0 = fpu_get_scratch(dyn, ninst);
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) {
                    GETGX_empty_VXEX(v0, v2, v1, 1);
                    u8 = F8;
                } else {
                    GETGY_empty_VYEY(v0, v2, v1);
                }
                if(u8>31) {
                    VEORQ(v0, v0, v0);
                } else if(u8>15) {
                    if(!l) VEORQ(d0, d0, d0);
                    VEXTQ_8(v0, v2, d0, u8-16);
                } else {
                    VEXTQ_8(v0, v1, v2, u8);
                }
            }
            if(!vex.l) YMM0(gd);
            break;

        case 0x14:
            INST_NAME("VPEXTRB Ed, Gx, imm8");
            nextop = F8;
            GETGX(v0, 0);
            if(MODREG) {
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
            } else {
                addr = geted(dyn, addr, ninst, nextop, &wback, x2, &fixedaddress, &unscaled, 0xfff, 0, rex, NULL, 0, 1);
                ed = x1;
            }
            u8 = F8;
            VMOVBto(ed, v0, u8&0x0f);
            if(!MODREG) {
                STB(ed, wback, fixedaddress);
                SMWRITE2();
            }
            break;
        case 0x15:
            INST_NAME("VPEXTRW Ed, Gx, imm8");
            nextop = F8;
            GETGX(v0, 0);
            if(MODREG) {
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
            } else {
                addr = geted(dyn, addr, ninst, nextop, &wback, x2, &fixedaddress, &unscaled, 0xfff<<1, 1, rex, NULL, 0, 1);
                ed = x1;
            }
            u8 = F8;
            VMOVHto(ed, v0, u8&7);
            if(!MODREG) {
                STH(ed, wback, fixedaddress);
                SMWRITE2();
            }
            break;
        case 0x16:
            INST_NAME("VPEXTRD/Q Ed, Gx, imm8");
            nextop = F8;
            GETGX(v0, 0);
            if(MODREG) {
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
            } else {
                addr = geted(dyn, addr, ninst, nextop, &wback, x2, &fixedaddress, &unscaled, 0xfff<<(2+rex.w), (1<<(2+rex.w))-1, rex, NULL, 0, 1);
                ed = x1;
            }
            u8 = F8;
            if(rex.w) {
                VMOVQDto(ed, v0, u8&1);
            } else {
                VMOVSto(ed, v0, u8&3);
            }
            if(!MODREG) {
                STxw(ed, wback, fixedaddress);
                SMWRITE2();
            }
            break;
        case 0x17:
            INST_NAME("VEXTRACTPS Ed, Gx, imm8");
            nextop = F8;
            GETGX(v0, 0);
            if(MODREG) {
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
            } else {
                addr = geted(dyn, addr, ninst, nextop, &wback, x2, &fixedaddress, &unscaled, 0xfff<<2, 3, rex, NULL, 0, 1);
                ed = x1;
            }
            u8 = F8;
            VMOVSto(ed, v0, u8&3);
            if(!MODREG) {
                STW(ed, wback, fixedaddress);
                SMWRITE2();
            }
            break;
        case 0x18:
        case 0x38:
            if(opcode==0x18) {INST_NAME("VINSERTF128 Gx, Vx, Ex, imm8");} else {INST_NAME("VINSERTI128 Gx, Vx, Ex, imm8");}
            nextop = F8;
            if(MODREG) {
                v1 = sse_get_reg(dyn, ninst, x1, (nextop&7)+(rex.b<<3), 0);
            } else {
                addr = geted(dyn, addr, ninst, nextop, &ed, x3, &fixedaddress, &unscaled, 0xfff<<4, 15, rex, NULL, 0, 1);
                v1 = -1; // to avoid a warning
            }
            u8 = F8;
            GETVX(v2, 0);
            GETGX_empty(v0);
            if(v0==v2 && u8==1) {
                GETGY_empty(q0, 0, (MODREG)?((nextop&7)+(rex.b<<3)):-1, -1);
                q2 = q0;
            } else {
                GETGY_empty_VY(q0, q2, 0, (MODREG)?((nextop&7)+(rex.b<<3)):-1, -1);
            }
            if(MODREG)
                VMOVQ((u8&1)?q0:v0, v1);
            else
                VLD128((u8&1)?q0:v0, ed, fixedaddress);
            if(v0!=v2)
                VMOVQ((u8&1)?v0:q0, (u8&1)?v2:q2);
            break;
        case 0x19:
        case 0x39:
            if(opcode==0x19) {INST_NAME("VEXTRACTF128 Ex, Gx, imm8");} else {INST_NAME("VEXTRACTI128 Ex, Gx, imm8");}
            nextop = F8;
            u8 = geted_ib(dyn, addr, ninst, nextop);
            GETGX(v0, 0);
            if(u8&1) {GETGY(v0, ((nextop&7)+(rex.b<<3)==gd && MODREG)?1:0, -1, -1, -1);}
            if(MODREG) {
                v1 = sse_get_reg_empty(dyn, ninst, x1, (nextop&7)+(rex.b<<3));
                VMOVQ(v1, v0);
                if((nextop&7)+(rex.b<<3)==gd && (u8&1))
                    VEORQ(v0, v0, v0);  // special case like vextractf128 xmm3, ymm3, 0x01
                else
                    YMM0((nextop&7)+(rex.b<<3));
                
            } else {
                addr = geted(dyn, addr, ninst, nextop, &ed, x3, &fixedaddress, &unscaled, 0xfff<<4, 15, rex, NULL, 0, 1);
                VST128(v0, ed, fixedaddress);
                SMWRITE2();
            }
            F8; // read u8, though it has already been handled
            break;

        case 0x1D:
            INST_NAME("VCVTPS2PH Ex, Gx, Ib");
            nextop = F8;
            GETGX(v0, 0);
            if(MODREG) {
                v1 = sse_get_reg_empty(dyn, ninst, x3, (nextop&7)+(rex.b<<3));
            } else {
                v1 = fpu_get_scratch(dyn, ninst);
                addr = geted(dyn, addr, ninst, nextop, &ed, x3, &fixedaddress, &unscaled, 0xfff<<(3+vex.l), vex.l?15:7, rex, NULL, 0, 1);
            }
            u8 = F8;
            if(!(u8&4)) {
                const int rounding = ((u8&1)<<1) | ((u8&2)>>1);
                MRS_fpcr(x5);
                UBFXw(x4, x5, 22, 2);
                if(rounding) EORw_mask(x4, x4, rounding == 2 ? 31 : 0, rounding == 3 ? 1 : 0);
                CBZw_MARK(x4);
                EORx_REG_LSL(x1, x5, x4, 22);
                MSR_fpcr(x1);
                MARK;
            }
            FCVTN16(v1, v0);
            if(vex.l) {
                GETGY(v0, 0, MODREG?((nextop&7)+(rex.b<<3)):-1, -1,-1);
                FCVTN162(v1, v0);
            }
            if(!(u8&4)) {
                CBZx_MARK2(x4);
                MSR_fpcr(x5);
                MARK2;
            }
            if(MODREG) {
                YMM0((nextop&7)+(rex.b<<3));
            } else {
                if(vex.l) {
                    VST128(v1, ed, fixedaddress);
                } else {
                    VST64(v1, ed, fixedaddress);
                }
                SMWRITE2();
            }
            break;

        case 0x20:
            INST_NAME("VPINSRB Gx, Vx, ED, Ib");
            nextop = F8;
            GETGX_empty_VX(v0, v2);
            if(v0!=v2) VMOVQ(v0, v2);
            if(MODREG) {
                u8 = (F8)&15;
                ed = TO_NAT((nextop & 7) + (rex.b << 3));
                VMOVQBfrom(v0, u8, ed);
            } else {
                SMREAD();
                addr = geted(dyn, addr, ninst, nextop, &wback, x3, &fixedaddress, NULL, 0, 0, rex, NULL, 0, 1);
                u8 = (F8)&15;
                VLD1_8(v0, u8, wback);
            }
            YMM0(gd);
            break;
        case 0x21: {
            INST_NAME("VINSERTPS Gx, Vx, Ex, Ib");
            nextop = F8;
            if (!MODREG) {
                SMREAD();
                addr = geted(dyn, addr, ninst, nextop, &wback, x2, &fixedaddress, NULL, 0, 0, rex, NULL, 0, 1);
            }
            u8 = F8;
            const unsigned zero_mask = u8 & 15;
            const unsigned dst_lane = (u8 >> 4) & 3;
            const int insert = !(zero_mask & (1 << dst_lane));
            if (zero_mask == 15) {
                GETGX_empty(v0);
            } else {
                GETVX(v2, 0);
                if (MODREG && insert) v1 = sse_get_reg(dyn, ninst, x1, (nextop & 7) + (rex.b << 3), 0);
                GETGX_empty(v0);
                if (v0 != v2) {
                    if (MODREG && insert && v0 == v1) {
                        d0 = fpu_get_scratch(dyn, ninst);
                        VMOVQ(d0, v1);
                        v1 = d0;
                    }
                    VMOVQ(v0, v2);
                }
            }
            if (MODREG) {
                if (insert && (v0 != v1 || dst_lane != (u8 >> 6))) VMOVeS(v0, dst_lane, v1, u8 >> 6);
            } else if (insert) {
                VLD1_32(v0, dst_lane, wback);
            } else {
                LDW(x2, wback, 0);
            }
            if (zero_mask == 15) {
                VEORQ(v0, v0, v0);
            } else for (int lane = 0; lane < 4; lane += 2) {
                const unsigned pair = (zero_mask >> lane) & 3;
                if (pair == 3) { VMOVQDfrom(v0, lane / 2, xZR); }
                else if (pair) { VMOVQSfrom(v0, lane + (pair == 2), wZR); }
            }
            YMM0(gd);
            break;
        }
        case 0x22:
            if (rex.w) {
                INST_NAME("VPINSRQ Gx, Vx, ED, Ib");
            } else {
                INST_NAME("VPINSRD Gx, Vx, ED, Ib");
            }
            nextop = F8;
            GETGX_empty_VX(v0, v2);
            GETED(1);
            u8 = F8;
            if(v0!=v2) VMOVQ(v0, v2);
            if(rex.w)
                VMOVQDfrom(v0, u8&1, ed);
            else
                VMOVQSfrom(v0, u8&3, ed);
            YMM0(gd);
            break;

        case 0x40: {
            INST_NAME("VDPPS Gx, Vx, Ex, Ib");
            nextop = F8;
            u8 = geted_ib(dyn, addr, ninst, nextop);
            unsigned output_mask = u8 & 0x0f;
            int broadcast = output_mask & (output_mask - 1);
            // first mask
            if(broadcast && output_mask != 0x0f) {
                q0 = fpu_get_scratch(dyn, ninst);
                wb1 = 0; // mask
                for(int i=0; i<4; ++i)
                    if(u8&(1<<i))
                        wb1 |= (3<<(i*2));
                MOVI_64(q0, wb1);   // load 8-bit value as an 8-byte mask
                SXTL_16(q0, q0);    // expand 16bits to 32bits...
            }
            if((u8&0xf0)!=0xf0) {
                q1 = fpu_get_scratch(dyn, ninst);
                // second mask
                wb1 = 0; // mask
                for(int i=0; i<4; ++i)
                    if((u8>>4)&(1<<i))
                        wb1 |= (3<<(i*2));
                MOVI_64(q1, wb1);   // load 8-bit value as an 8-byte mask
                SXTL_16(q1, q1);    // expand 16bits to 32bits...
            }
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) { GETGX_empty_VXEX(v0, v2, v1, 1); u8 = F8; } else { GETGY_empty_VYEY(v0, v2, v1); }
                VFMULQS(v0, v2, v1);
                if((u8&0xf0)!=0xf0) {
                    VANDQ(v0, v0, q1);  // second mask
                }
                VFADDPQS(v0, v0, v0);
                if (broadcast) {
                    VFADDPQS(v0, v0, v0);
                    if (output_mask != 0x0f) VANDQ(v0, v0, q0);
                } else {
                    FADDPS(v0, v0);
                    if (!output_mask) VEORQ(v0, v0, v0);
                    else if (output_mask != 1) VEXTQ_8(v0, v0, v0, 16 - 4 * __builtin_ctz(output_mask));
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        }

        case 0x41:
            INST_NAME("VDPPD Gx, Vx, Ex, Ib");
            nextop = F8;
            GETGX_empty_VXEX(v0, v1, v2, 0);
            u8 = F8;
            VFMULQD(v0, v1, v2);
            for(int i=0; i<2; ++i)
                if(!(u8&(1<<(4+i)))) {
                    VMOVQDfrom(v0, i, xZR);
                }
            if ((u8 & 3) == 3) {
                VFADDPQD(v0, v0, v0);
            } else {
                FADDPD(v0, v0);
                if (!(u8 & 3)) VEORQ(v0, v0, v0);
                else if ((u8 & 3) == 2) VEXTQ_8(v0, v0, v0, 8);
            }
            YMM0(gd);
            break;

        case 0x42: {
            INST_NAME("VMPSADBW Gx, Vx, Ex, Ib");
            nextop = F8;
            int first_pairs = fpu_get_scratch(dyn, ninst);
            int last_pairs = fpu_get_scratch(dyn, ninst);
            int temp = fpu_get_scratch(dyn, ninst);
            int upper_pattern = (vex.l && !MODREG) ? fpu_get_scratch(dyn, ninst) : -1;
            GETGX_empty_VXEX(v0, v2, v1, 1);
            u8 = F8;
            if (upper_pattern >= 0) {
                VLDR128_U12(upper_pattern, ed, fixedaddress + 16);
            }
            for (int lane = 0; lane <= vex.l; ++lane) {
                if (lane) {
                    if (MODREG) {
                        GETGY_empty_VYEY(v0, v2, v1);
                    } else {
                        v2 = ymm_get_reg(dyn, ninst, x1, vex.v, 0, gd, -1, -1);
                        v1 = upper_pattern;
                        GETGY_empty(v0, vex.v, -1, -1);
                    }
                }
                const int select = u8 >> (3 * lane);
                const int window_start = select & 4;
                const int pattern_pair = (select & 3) * 2;
                int window = v2;
                if (window_start) {
                    VEXTQ_8(first_pairs, v2, v2, window_start);
                    window = first_pairs;
                }
                VEXTQ_8(temp, v2, v2, window_start + 1);
                VZIP2Q_8(last_pairs, window, temp);
                VZIP1Q_8(first_pairs, window, temp);
                VEXTQ_8(last_pairs, first_pairs, last_pairs, 4);
                VDUPQ_16(temp, v1, pattern_pair);
                UABDQ_8(first_pairs, first_pairs, temp);
                VDUPQ_16(temp, v1, pattern_pair + 1);
                UABDQ_8(last_pairs, last_pairs, temp);
                UADDLPQ_8(v0, first_pairs);
                UADALPQ_8(v0, last_pairs);
            }
            if (!vex.l) YMM0(gd);
            break;
        }

        case 0x44: {
            INST_NAME("VPCLMULQDQ Gx, Vx, Ex, Ib");
            nextop = F8;
            int scratch[5];
            if(cpuext.pmull) {
                d0 = fpu_get_scratch(dyn, ninst);
            } else {
                for(int index = 0; index < 5; ++index)
                    scratch[index] = fpu_get_scratch(dyn, ninst);
            }
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) {
                    GETGX_empty_VXEX(v0, v2, v1, 1);
                    u8 = F8;
                } else {
                    GETGY_empty_VYEY(v0, v2, v1);
                }
                if(cpuext.pmull) {
                    switch (u8&0b00010001) {
                        case 0b00000000:
                            PMULL_128(v0, v2, v1);
                            break;
                        case 0b00010001:
                            PMULL2_128(v0, v2, v1);
                            break;
                        case 0b00000001:
                            VEXTQ_8(d0, v2, v2, 8); // Swap upper and lower 64-bit parts
                            PMULL_128(v0, d0, v1);
                            break;
                        case 0b00010000:
                            VEXTQ_8(d0, v2, v2, 8); // Swap upper and lower 64-bit parts
                            PMULL2_128(v0, d0, v1);
                            break;
                    }
                } else {
                    emit_pclmul_neon(dyn, ninst, v0, v2, v1, u8, scratch);
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        }

        //case 0x46:    // see 0x06

        case 0x4A:
            INST_NAME("VBLENDVPS Gx, Vx, Ex, XMMImm8");
            nextop = F8;
            q0 = fpu_get_scratch(dyn, ninst);
            u8 = geted_ib(dyn, addr, ninst, nextop)>>4;
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) { 
                    q1 = sse_get_reg(dyn, ninst, x1, u8, 0);
                    GETGX_empty_VXEX(v0, v2, v1, 1); 
                    F8;
                } else { 
                    v2 = ymm_get_reg(dyn, ninst, x1, vex.v, 0, gd, u8, (MODREG)?((nextop&7)+(rex.b<<3)):-1);
                    if(MODREG)
                        v1 = ymm_get_reg(dyn, ninst, x1, (nextop&7)+(rex.b<<3), 0, gd, vex.v, u8);
                    else
                        VLDR128_U12(v1, ed, fixedaddress+16);
                    q1 = ymm_get_reg(dyn, ninst, x1, u8, 0, vex.v, gd, (MODREG)?((nextop&7)+(rex.b<<3)):-1);
                    v0 = ymm_get_reg_empty(dyn, ninst, x1, gd, vex.v, u8, (MODREG)?((nextop&7)+(rex.b<<3)):-1);
                }
                q2 = (v0==v1 || v0==v2) ? q0 : v0;
                VSSHRQ_32(q2, q1, 31);
                if(q2==v0) {
                    VBSLQ(v0, v1, v2);
                } else {
                    if(v0!=v2) VBIFQ(v0, v2, q0);
                    if(v0!=v1) VBITQ(v0, v1, q0);
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        case 0x4B:
            INST_NAME("VBLENDVPD Gx, Vx, Ex, XMMImm8");
            nextop = F8;
            q0 = fpu_get_scratch(dyn, ninst);
            u8 = geted_ib(dyn, addr, ninst, nextop)>>4;
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) { 
                    q1 = sse_get_reg(dyn, ninst, x1, u8, 0);
                    GETGX_empty_VXEX(v0, v2, v1, 1); 
                    F8;
                } else { 
                    v2 = ymm_get_reg(dyn, ninst, x1, vex.v, 0, gd, u8, (MODREG)?((nextop&7)+(rex.b<<3)):-1);
                    if(MODREG)
                        v1 = ymm_get_reg(dyn, ninst, x1, (nextop&7)+(rex.b<<3), 0, gd, vex.v, u8);
                    else
                        VLDR128_U12(v1, ed, fixedaddress+16);
                    q1 = ymm_get_reg(dyn, ninst, x1, u8, 0, vex.v, gd, (MODREG)?((nextop&7)+(rex.b<<3)):-1);
                    v0 = ymm_get_reg_empty(dyn, ninst, x1, gd, vex.v, u8, (MODREG)?((nextop&7)+(rex.b<<3)):-1);
                }
                q2 = (v0==v1 || v0==v2) ? q0 : v0;
                VSSHRQ_64(q2, q1, 63);
                if(q2==v0) {
                    VBSLQ(v0, v1, v2);
                } else {
                    if(v0!=v2) VBIFQ(v0, v2, q0);
                    if(v0!=v1) VBITQ(v0, v1, q0);
                }
            }
            if(!vex.l) YMM0(gd);
            break;
        case 0x4C:
            INST_NAME("VPBLENDVB Gx, Vx, Ex, XMMImm8");
            nextop = F8;
            q0 = fpu_get_scratch(dyn, ninst);
            u8 = geted_ib(dyn, addr, ninst, nextop)>>4;
            ed = (nextop&7)+(rex.b<<3);
            for(int l=0; l<1+vex.l; ++l) {
                if(!l) { 
                    q1 = sse_get_reg(dyn, ninst, x1, u8, 0);
                    GETGX_empty_VXEX(v0, v2, v1, 1); 
                    F8;
                } else { 
                    v2 = ymm_get_reg(dyn, ninst, x1, vex.v, 0, gd, u8, (MODREG)?ed:-1);
                    if(MODREG)
                        v1 = ymm_get_reg(dyn, ninst, x1, ed, 0, gd, vex.v, u8);
                    else
                        VLDR128_U12(v1, ed, fixedaddress+16);
                    q1 = ymm_get_reg(dyn, ninst, x1, u8, 0, vex.v, gd, (MODREG)?ed:-1);
                    v0 = ymm_get_reg_empty(dyn, ninst, x1, gd, vex.v, u8, (MODREG)?ed:-1);
                }
                q2 = (v0==v1 || v0==v2) ? q0 : v0;
                VSSHRQ_8(q2, q1, 7);
                if(q2==v0) {
                    VBSLQ(v0, v1, v2);
                } else {
                    if(v0!=v2) VBIFQ(v0, v2, q0);
                    if(v0!=v1) VBITQ(v0, v1, q0);
                }
            }
            if(!vex.l) YMM0(gd);
            break;

        case 0x60:
        case 0x61:
        case 0x62:
        case 0x63:
            if(vex.l || vex.v) {
                DEFAULT;
            } else {
                addr = dynarec64_pcmpstr(dyn, addr, ninst, rex, opcode, 1);
            }
            break;

        case 0xDF:
            INST_NAME("VAESKEYGENASSIST Gx, Ex, Ib");
            nextop = F8;
            GETEX(v1, 0, 1);
            GETGX_empty(v0);
            u8 = F8;
            emit_aes_keygenassist(dyn, ninst, v0, v1, u8);
            YMM0(gd);
            break;

        default:
            DEFAULT;
    }
    return addr;
}
