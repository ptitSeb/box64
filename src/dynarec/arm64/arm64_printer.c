// SPDX-License-Identifier: MIT
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <inttypes.h>

#include "arm64_printer.h"
#include "debug.h"

static const char* Xt[] = {"xEmu", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "xRAX", "xRCX", "xRDX", "xRBX", "xRSP", "xRBP", "xRSI", "xRDI", "xR8", "xR9", "xR10", "xR11", "xR12", "xR13", "xR14", "xR15", "xFlags", "xRIP", "x28", "FP", "LR", "xZR"};
static const char* XtSp[] = {"xEmu", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "xRAX", "xRCX", "xRDX", "xRBX", "xRSP", "xRBP", "xRSI", "xRDI", "xR8", "xR9", "xR10", "xR11", "xR12", "xR13", "xR14", "xR15", "xFlags", "xRIP", "x28", "FP", "LR", "SP"};
static const char* Wt[] = {"w0", "w1", "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "wEAX", "wECX", "wEDX", "wEBX", "wESP", "wEBP", "wESI", "wEDI", "wR8", "wR9", "wR10", "wR11", "wR12", "wR13", "wR14", "wR15", "wFlags", "w27", "w28", "w29", "w30", "wZR"};
static const char* WtSp[] = {"w0", "w1", "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "wEAX", "wECX", "wEDX", "wEBX", "wESP", "wEBP", "wESI", "wEDI", "wR8", "wR9", "wR10", "wR11", "wR12", "wR13", "wR14", "wR15", "wFlags", "w27", "w28", "w29", "w30", "wSP"};

static const char* conds[] = {"cEQ", "cNE", "cCS", "cCC", "cMI", "cPL", "cVS", "cVC", "cHI", "cLS", "cGE", "cLT", "cGT", "cLE", "c__", "inv"};

#define abs(A) (((A)<0)?(-(A)):(A))

static uint64_t DecodeBitMasks(int N, int imms, int immr)
{
    unsigned size = (N << 6) | ((~imms) & 0b111111);
    if (!size) return 0;
    int len = 31-__builtin_clz(size);
    if(len<1) return 0;
    int levels = (1<<len) - 1;
    int s = imms & levels;
    int r = immr & levels;  // This is the ROR factor
    int e = 1<<len; // actual number of bits
    if(s==levels) return 0;
    uint64_t mask = (UINT64_C(1)<<(s+1))-1;
    if(r) { // rotate
        mask=(mask>>r)|(mask<<(e-r));
        if(e<64) {
            mask&=((UINT64_C(1)<<e)-1);
        }
    }
    while(e<64) {  // replicate
        mask|=(mask<<e);
        e<<=1;
    }
    return mask;
}

static int isMask(uint32_t opcode, const char* mask, arm64_fields_t *a)
{
    if(strlen(mask)!=32) {
        printf_log(LOG_NONE, "Error: printer mask \"%s\" in not len 32 but %ld\n", mask, strlen(mask));
        return 0;
    }
    memset(a, 0, sizeof(*a));
    int i = 31;
    while(*mask) {
        uint8_t v = (opcode>>i)&1;
        switch(*mask) {
            case '0': if(v!=0) return 0; break;
            case '1': if(v!=1) return 0; break;
            case 'N': a->N = (a->N<<1) | v; break;
            case 'S': a->S = (a->S<<1) | v; break;
            case 'U': a->U = (a->U<<1) | v; break;
            case 'A': a->A = (a->A<<1) | v; break;
            case 'R': a->R = (a->R<<1) | v; break;
            case 'L': a->L = (a->L<<1) | v; break;
            case 'Q': a->Q = (a->Q<<1) | v; break;
            case 't': a->t = (a->t<<1) | v; break;
            case '2': a->t2 = (a->t2<<1) | v; break;
            case 'n': a->n = (a->n<<1) | v; break;
            case 'p': a->p = (a->p<<1) | v; break;
            case 'm': a->m = (a->m<<1) | v; break;
            case 'a': a->a = (a->a<<1) | v; break;
            case 'd': a->d = (a->d<<1) | v; break;
            case 'f': a->f = (a->f<<1) | v; break;
            case 'c': a->c = (a->c<<1) | v; break;
            case 'i': a->i = (a->i<<1) | v; break;
            case 'r': a->r = (a->r<<1) | v; break;
            case 's': a->s = (a->s<<1) | v; break;
            case 'o': a->o = (a->o<<1) | v; break;
            case 'h': a->h = (a->h<<1) | v; break;
            case 'w': a->w = (a->w<<1) | v; break;
            case 'x': a->x = (a->x<<1) | v; break;
            default:
                printf_log(LOG_NONE, "Warning, printer mask use unhandled '%c'\n", *mask);
        }
        mask++;
        --i;
    }

    return 1;
}

static int64_t signExtend(uint32_t val, int sz)
{
    int64_t ret = val;
    if((val>>(sz-1))&1)
        ret |= (0xffffffffffffffffll<<sz);
    return ret;
}

void arm64_disasm_one(uint32_t opcode, arm64_insn_t* insn)
{
    *insn = (arm64_insn_t){.encoding = opcode, .size = opcode >> 30};
    arm64_fields_t a;
#define DECODE(name, pattern, guard) \
    if (isMask(opcode, pattern, &a) && (guard)) { \
        insn->op = name; \
        insn->fields = a; \
        return; \
    }
    DECODE(A64_NOP, "11010101000000110010000000011111", 1)
    DECODE(A64_WFE, "11010101000000110010000001011111", 1)
    DECODE(A64_WFI, "11010101000000110010000001111111", 1)
    DECODE(A64_YIELD, "11010101000000110010000000111111", 1)
    DECODE(A64_SEVL, "11010101000000110010000010111111", 1)
    DECODE(A64_LDP_POST_INDEX, "f010100011iiiiiii22222nnnnnttttt", 1)
    DECODE(A64_LDP_PRE_INDEX, "f010100111iiiiiii22222nnnnnttttt", 1)
    DECODE(A64_LDP_OFFSET, "f010100101iiiiiii22222nnnnnttttt", 1)
    DECODE(A64_STP_POST_INDEX, "f010100010iiiiiii22222nnnnnttttt", 1)
    DECODE(A64_STP_PRE_INDEX, "f010100110iiiiiii22222nnnnnttttt", 1)
    DECODE(A64_STP_OFFSET, "f010100100iiiiiii22222nnnnnttttt", 1)
    DECODE(A64_LDR_POST_INDEX, "1x111000010iiiiiiiii01nnnnnttttt", 1)
    DECODE(A64_LDR_PRE_INDEX, "1x111000010iiiiiiiii11nnnnnttttt", 1)
    DECODE(A64_LDR_UNSCALED, "1x111000010iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDURB, "00111000010iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDURH, "01111000010iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDURSB, "001110001x0iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDURSH, "011110001x0iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDURSW, "10111000100iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDAPUR, "1x011001010iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDAPURB, "00011001010iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDAPURH, "01011001010iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDAPURSB, "000110011x0iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDAPURSH, "010110011x0iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDAPURSW, "10011001100iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_STUR, "1x111000000iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_STURB, "00111000000iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_STURH, "01111000000iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_STLUR, "1x011001000iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_STLURB, "00011001000iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_STLURH, "01011001000iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_LDR_UNSIGNED, "1x11100101iiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_LDR_LITERAL, "0x011000iiiiiiiiiiiiiiiiiiittttt", 1)
    DECODE(A64_LDRSW_LITERAL, "10011000iiiiiiiiiiiiiiiiiiittttt", 1)
    DECODE(A64_LDR_VECTOR_LITERAL, "ff011100iiiiiiiiiiiiiiiiiiittttt", 1)
    DECODE(A64_LDR_REGISTER, "1x111000011mmmmmoooS10nnnnnttttt", 1)
    DECODE(A64_STR_POST_INDEX, "1x111000000iiiiiiiii01nnnnnttttt", 1)
    DECODE(A64_STR_PRE_INDEX, "1x111000000iiiiiiiii11nnnnnttttt", 1)
    DECODE(A64_STR_UNSIGNED, "1x11100100iiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_STR_REGISTER, "1x111000001mmmmmoooS10nnnnnttttt", 1)
    DECODE(A64_STRB, "00111000001mmmmmoooS10nnnnnttttt", 1)
    DECODE(A64_LDR_NARROW_POST_INDEX, "0x111000010iiiiiiiii01nnnnnttttt", 1)
    DECODE(A64_LDR_NARROW_PRE_INDEX, "0x111000010iiiiiiiii11nnnnnttttt", 1)
    DECODE(A64_LDR_NARROW_UNSIGNED, "0x11100101iiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_STR_NARROW_POST_INDEX, "0x111000000iiiiiiiii01nnnnnttttt", 1)
    DECODE(A64_STR_NARROW_PRE_INDEX, "0x111000000iiiiiiiii11nnnnnttttt", 1)
    DECODE(A64_STR_NARROW_UNSIGNED, "0x11100100iiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_LDRSH_REGISTER, "011110001x1mmmmmoooS10nnnnnttttt", 1)
    DECODE(A64_LDRSW, "1011100110iiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_LDRSH, "011110011xiiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_LDRSB, "001110011xiiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_STLXR, "ff0010000L0sssss111111nnnnnttttt", 1)
    DECODE(A64_STXR, "ff0010000L0sssss011111nnnnnttttt", 1)
    DECODE(A64_MOVZ, "f10100101wwiiiiiiiiiiiiiiiiddddd", 1)
    DECODE(A64_MOVN, "f00100101wwiiiiiiiiiiiiiiiiddddd", 1)
    DECODE(A64_MOVK, "f11100101wwiiiiiiiiiiiiiiiiddddd", 1)
    DECODE(A64_CMP_EXTENDED, "f1101011001mmmmmoooiiinnnnn11111", 1)
    DECODE(A64_CMP_IMMEDIATE, "f11100010hiiiiiiiiiiiinnnnn11111", 1)
    DECODE(A64_CMP_SHIFTED, "f1101011hh0mmmmmiiiiiinnnnn11111", 1)
    DECODE(A64_ADD_IMMEDIATE, "f0010001hhiiiiiiiiiiiinnnnnddddd", 1)
    DECODE(A64_ADDS_IMMEDIATE, "f0110001hhiiiiiiiiiiiinnnnnddddd", 1)
    DECODE(A64_ADD_SHIFTED, "f0001011hh0mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_ADDS_SHIFTED, "f0101011hh0mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_SUB_IMMEDIATE, "f1010001hhiiiiiiiiiiiinnnnnddddd", 1)
    DECODE(A64_SUBS_IMMEDIATE, "f1110001hhiiiiiiiiiiiinnnnnddddd", 1)
    DECODE(A64_SUB_SHIFTED, "f1001011hh0mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_SUBS_SHIFTED, "f1101011hh0mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_ADC, "f0011010000mmmmm000000nnnnnddddd", 1)
    DECODE(A64_ADCS, "f0111010000mmmmm000000nnnnnddddd", 1)
    DECODE(A64_SBC, "f1011010000mmmmm000000nnnnnddddd", 1)
    DECODE(A64_SBCS, "f1111010000mmmmm000000nnnnnddddd", 1)
    DECODE(A64_SUB_EXTENDED, "f1001011001mmmmmoooiiinnnnnddddd", 1)
    DECODE(A64_ADD_EXTENDED, "f0001011001mmmmmoooiiinnnnnddddd", 1)
    DECODE(A64_ANDS_IMMEDIATE, "f11100100Nrrrrrrssssssnnnnnddddd", 1)
    DECODE(A64_ANDS_SHIFTED, "f1101010hh0mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_BIC, "f0001010hh1mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_BICS, "f1101010hh1mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_ORR_IMMEDIATE, "f01100100Nrrrrrrssssssnnnnnddddd", 1)
    DECODE(A64_ORN_SHIFTED, "f0101010hh1mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_ORR_SHIFTED, "f0101010hh0mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_EOR_IMMEDIATE, "f10100100Nrrrrrrssssssnnnnnddddd", 1)
    DECODE(A64_EOR_SHIFTED, "f1001010hh0mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_AND_IMMEDIATE, "f00100100Nrrrrrrssssssnnnnnddddd", 1)
    DECODE(A64_AND_SHIFTED, "f0001010hh0mmmmmiiiiiinnnnnddddd", 1)
    DECODE(A64_UBFM, "f10100110Nrrrrrrssssssnnnnnddddd", 1)
    DECODE(A64_ASR, "f0011010110mmmmm001010nnnnnddddd", 1)
    DECODE(A64_SBFM, "f00100110Nrrrrrrssssssnnnnnddddd", 1)
    DECODE(A64_EXTR, "f00100111N0mmmmmssssssnnnnnddddd", 1)
    DECODE(A64_ROR, "f0011010110mmmmm001011nnnnnddddd", 1)
    DECODE(A64_LSR, "f0011010110mmmmm001001nnnnnddddd", 1)
    DECODE(A64_LSL, "f0011010110mmmmm001000nnnnnddddd", 1)
    DECODE(A64_BFXIL, "f01100110Nrrrrrrssssssnnnnnddddd", 1)
    DECODE(A64_BR, "1101011000011111000000nnnnn00000", 1)
    DECODE(A64_BLR, "1101011000111111000000nnnnn00000", 1)
    DECODE(A64_RET, "1101011001011111000000nnnnn00000", 1)
    DECODE(A64_B_COND, "01010100iiiiiiiiiiiiiiiiiii0cccc", 1)
    DECODE(A64_B, "000101iiiiiiiiiiiiiiiiiiiiiiiiii", 1)
    DECODE(A64_CBZ, "f0110100iiiiiiiiiiiiiiiiiiittttt", 1)
    DECODE(A64_CBNZ, "f0110101iiiiiiiiiiiiiiiiiiittttt", 1)
    DECODE(A64_TBZ, "s0110110sssssiiiiiiiiiiiiiittttt", 1)
    DECODE(A64_TBNZ, "s0110111sssssiiiiiiiiiiiiiittttt", 1)
    DECODE(A64_CSINC, "f0011010100mmmmmcccc01nnnnnddddd", 1)
    DECODE(A64_CSINV, "f1011010100mmmmmcccc00nnnnnddddd", 1)
    DECODE(A64_CSNEG, "f1011010100mmmmmcccc01nnnnnddddd", 1)
    DECODE(A64_CSEL, "f0011010100mmmmmcccc00nnnnnddddd", 1)
    DECODE(A64_CCMP, "f1111010010mmmmmcccc00nnnnn0iiii", 1)
    DECODE(A64_CL, "f10110101100000000010onnnnnddddd", 1)
    DECODE(A64_RBIT, "f101101011000000000000nnnnnddddd", 1)
    DECODE(A64_REV_GPR, "f1011010110000000000oonnnnnddddd", 1)
    DECODE(A64_MULL, "10011011U01mmmmm0aaaaannnnnddddd", 1)
    DECODE(A64_MULH, "10011011U10mmmmm011111nnnnnddddd", 1)
    DECODE(A64_MADD, "f0011011000mmmmm0aaaaannnnnddddd", 1)
    DECODE(A64_MSUB, "f0011011000mmmmm1aaaaannnnnddddd", 1)
    DECODE(A64_DIV, "f0011010110mmmmm00001onnnnnddddd", 1)
    DECODE(A64_MSR_NZCV, "110101010001101101000010000ttttt", 1)
    DECODE(A64_MSR, "110101010001opppnnnnmmmm222ttttt", 1)
    DECODE(A64_MRS_NZCV, "110101010011101101000010000ttttt", 1)
    DECODE(A64_MRS, "110101010011opppnnnnmmmm222ttttt", 1)
    DECODE(A64_ORR_VECTOR, "0Q001110101mmmmm000111nnnnnddddd", 1)
    DECODE(A64_VORN, "0Q001110111mmmmm000111nnnnnddddd", 1)
    DECODE(A64_VAND, "0Q001110001mmmmm000111nnnnnddddd", 1)
    DECODE(A64_VBIC, "0Q001110011mmmmm000111nnnnnddddd", 1)
    DECODE(A64_UMOV, "0Q001110000rrrrr001111nnnnnddddd", 1)
    DECODE(A64_SMOV, "0Q001110000rrrrr001011nnnnnddddd", 1)
    DECODE(A64_VEOR, "0Q101110001mmmmm000111nnnnnddddd", 1)
    DECODE(A64_VADD_SUB, "0QU01110ff1mmmmm100001nnnnnddddd", 1)
    DECODE(A64_VMUL, "0Q001110ff1mmmmm100111nnnnnddddd", 1)
    DECODE(A64_VBIT_SELECT, "0Q101110ff1mmmmm000111nnnnnddddd", a.f)
    DECODE(A64_VCMEQ, "0Q101110ff1mmmmm100011nnnnnddddd", 1)
    DECODE(A64_VCMP_ZERO, "0QU01110ff100000100o10nnnnnddddd", 1)
    DECODE(A64_VCMLT, "0Q001110ff100000101010nnnnnddddd", 1)
    DECODE(A64_VMIN_MAX, "0QU01110ff1mmmmm0110o1nnnnnddddd", 1)
    DECODE(A64_MOVI, "0Q00111100000iii111001iiiiiddddd", 1)
    DECODE(A64_MOVI_16_32, "0Q00111100000iiif00001iiiiiddddd", 1)
    DECODE(A64_MOVI_SHIFTED_16, "0Q00111100000iii101001iiiiiddddd", 1)
    DECODE(A64_MOVI_64, "0Q10111100000iii111001iiiiiddddd", 1)
    DECODE(A64_SHRN, "0Q0011110hhhhrrr100001nnnnnddddd", a.h && a.h < 8)
    DECODE(A64_SHR, "0QU011110hhhhrrr000001nnnnnddddd", 1)
    DECODE(A64_INS, "01101110000rrrrr0ssss1nnnnnddddd", 1)
    DECODE(A64_INS_2, "01001110000rrrrr000111nnnnnddddd", 1)
    DECODE(A64_ADR, "0ss10000iiiiiiiiiiiiiiiiiiiddddd", 1)
    DECODE(A64_VECTOR_MEM_UNSIGNED, "ss111101cciiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_VECTOR_MEM_UNSCALED, "ss111100cc1mmmmmoooS10nnnnnttttt", 1)
    DECODE(A64_VFADD, "0Q0011100f1mmmmm110101nnnnnddddd", 1)
    DECODE(A64_FADD, "00011110ff1mmmmm001010nnnnnddddd", 1)
    DECODE(A64_FCADD, "011011101f0mmmmm111001nnnnnddddd", 1)
    DECODE(A64_VFSUB, "0Q0011101f1mmmmm110101nnnnnddddd", 1)
    DECODE(A64_FSUB, "00011110ff1mmmmm001110nnnnnddddd", 1)
    DECODE(A64_VFMUL, "0Q1011100f1mmmmm110111nnnnnddddd", 1)
    DECODE(A64_FMUL, "00011110ff1mmmmm000010nnnnnddddd", 1)
    DECODE(A64_VFDIV, "0Q1011100f1mmmmm111111nnnnnddddd", 1)
    DECODE(A64_FDIV, "00011110ff1mmmmm000110nnnnnddddd", 1)
    DECODE(A64_VFADDP, "0Q1011100f1mmmmm110101nnnnnddddd", 1)
    DECODE(A64_FADDP, "011111100f110000110110nnnnnddddd", 1)
    DECODE(A64_VSQRT, "0Q1011101f100001111110nnnnnddddd", 1)
    DECODE(A64_FSQRT, "00011110ff100001110000nnnnnddddd", 1)
    DECODE(A64_VFRINTX, "0Q1011100f100001100110nnnnnddddd", 1)
    DECODE(A64_FRINTX, "00011110ff100111010000nnnnnddddd", 1)
    DECODE(A64_VFRINTI, "0Q1011101f100001100110nnnnnddddd", 1)
    DECODE(A64_FRINTI, "00011110ff100111110000nnnnnddddd", 1)
    DECODE(A64_VFRINTN, "0Q0011100f100001100010nnnnnddddd", 1)
    DECODE(A64_FRINTN, "000111100f100100010000nnnnnddddd", 1)
    DECODE(A64_VFRINTM, "0Q0011100f100001100110nnnnnddddd", 1)
    DECODE(A64_FRINTM, "000111100f100101010000nnnnnddddd", 1)
    DECODE(A64_VFRINTP, "0Q0011101f100001100010nnnnnddddd", 1)
    DECODE(A64_FRINTP, "000111100f100100110000nnnnnddddd", 1)
    DECODE(A64_VFRINTZ, "0Q0011101f100001100110nnnnnddddd", 1)
    DECODE(A64_FRINTZ, "000111100f100101110000nnnnnddddd", 1)
    DECODE(A64_FCMP, "00011110ff1mmmmm001000nnnnn0c000", 1)
    DECODE(A64_FCMEQ, "010111100f1mmmmm111001nnnnnddddd", 1)
    DECODE(A64_FCMP_2, "0QU01110cf1mmmmm111001nnnnnddddd", 1)
    DECODE(A64_FMIN_MAX, "00011110ff1mmmmm01oo10nnnnnddddd", 1)
    DECODE(A64_VFMUL_ACCUMULATE, "0QU01110of1mmmmm110001nnnnnddddd", 1)
    DECODE(A64_VFMIN_MAX, "0QU01110of1mmmmm111101nnnnnddddd", 1)
    DECODE(A64_FM, "00011111tt0mmmmmoaaaaannnnnddddd", 1)
    DECODE(A64_FNMUL_ACCUMULATE, "00011111tt1mmmmmoaaaaannnnnddddd", 1)
    DECODE(A64_FML, "0Q001110of1mmmmm110011nnnnnddddd", 1)
    DECODE(A64_NEG, "0Q101110ff100000101110nnnnnddddd", 1)
    DECODE(A64_SHL, "0QU01110ff1mmmmm010rS1nnnnnddddd", 1)
    DECODE(A64_FCVTA, "f0011110pp10010U000000nnnnnddddd", 1)
    DECODE(A64_FCVTA_2, "01U111100f100001110010nnnnnddddd", 1)
    DECODE(A64_VFCVTA, "0QU011100f100001110010nnnnnddddd", 1)
    DECODE(A64_SCVTF, "f0011110pp100010000000nnnnnddddd", 1)
    DECODE(A64_CVTF, "0QU011100f100001110110nnnnnddddd", 1)
    DECODE(A64_FCVT, "0001111000100010110000nnnnnddddd", 1)
    DECODE(A64_FCVT_2, "0001111001100010010000nnnnnddddd", 1)
    DECODE(A64_FCVTL, "0Q00111001100001011110nnnnnddddd", 1)
    DECODE(A64_FCVTXN, "0Q10111001100001011010nnnnnddddd", 1)
    DECODE(A64_FCVT_3, "01U11110of100001101o10nnnnnddddd", 1)
    DECODE(A64_FCVTS, "f0011110oo1cc000000000nnnnnddddd", 1)
    DECODE(A64_VFCVT, "0QU01110of100001101o10nnnnnddddd", 1)
    DECODE(A64_FMOV, "00011110pp100000010000nnnnnddddd", 1)
    DECODE(A64_FMOV_2, "f0011110pp10x11c000000nnnnnddddd", 1)
    DECODE(A64_TB, "0Q001110000mmmmm0ffo00nnnnnddddd", 1)
    DECODE(A64_ZIPD, "0Q001110ff0mmmmm0o1110nnnnnddddd", 1)
    DECODE(A64_UZPD, "0Q001110ff0mmmmm0o0110nnnnnddddd", 1)
    DECODE(A64_EXT, "0Q101110000mmmmm0iiii0nnnnnddddd", 1)
    DECODE(A64_AB, "0QU01110ff1mmmmm0111c1nnnnnddddd", 1)
    DECODE(A64_ABL, "0QU01110ff1mmmmm01c100nnnnnddddd", 1)
    DECODE(A64_ADLP, "0QU01110ff1000000c1010nnnnnddddd", 1)
    DECODE(A64_ADDLV, "0QU01110ff110000001110nnnnnddddd", 1)
    DECODE(A64_HADD, "0QU01110ff1mmmmm000001nnnnnddddd", 1)
    DECODE(A64_RHADD, "0QU01110ff1mmmmm000101nnnnnddddd", 1)
    DECODE(A64_RSHR, "0QU011110iiiiiii001001nnnnnddddd", 1)
    DECODE(A64_SQDMULH, "0QU01110ff1mmmmm101101nnnnnddddd", 1)
    DECODE(A64_LD1R, "0Q0011010Lo00000cc0Sffnnnnnttttt", 1)
    DECODE(A64_VECTOR_MEM_UNSCALED_OFFSET, "ff111100cL0iiiiiiiii00nnnnnttttt", 1)
    DECODE(A64_VECTOR_MEM_INDEXED, "ff011101cL0iiiiiiiii10nnnnnttttt", 1)
    DECODE(A64_R, "ff111101cLiiiiiiiiiiiinnnnnttttt", 1)
    DECODE(A64_P, "ff1011010Liiiiiii22222nnnnnttttt", 1)
    DECODE(A64_SQXTUN, "0Q101110ff100001001010nnnnnddddd", 1)
    DECODE(A64_QXTN, "0QU01110ff100001010010nnnnnddddd", 1)
    DECODE(A64_SQXTN, "01U11110ff100001010010nnnnnddddd", 1)
    DECODE(A64_XTL, "0QU011110hhhhiii101001nnnnnddddd", 1)
    DECODE(A64_SHL_2, "0Q0011110hhhhiii010101nnnnnddddd", (a.h != 0b1000))
    DECODE(A64_CNT, "0Q00111000100000010110nnnnnddddd", 1)
    DECODE(A64_DUP, "0Q001110000iiiii000001nnnnnddddd", 1)
    DECODE(A64_DUP_2, "0Q001110000iiiii000011nnnnnddddd", 1)
    DECODE(A64_AES, "0100111000101000010f10nnnnnddddd", 1)
    DECODE(A64_AESMC, "0100111000101000011f10nnnnnddddd", 1)
    DECODE(A64_PMULL, "0Q001110ff1mmmmm111000nnnnnddddd", 1)
    DECODE(A64_MULL_2, "0QU01110ff1mmmmm110000nnnnnddddd", 1)
    DECODE(A64_XTN, "0Q001110ff100001001010nnnnnddddd", 1)
    DECODE(A64_DMB, "11010101000000110011nnnn10111111", 1)
    DECODE(A64_DSB, "11010101000000110011nnnn10011111", 1)
    DECODE(A64_CAS, "1f0010001L1ssssso11111nnnnnttttt", 1)
    DECODE(A64_CAS_2, "0f0010001L1ssssso11111nnnnnttttt", 1)
    DECODE(A64_CASP, "0f0010000L1ssssso11111nnnnnttttt", 1)
    DECODE(A64_SWP, "1f111000AR1sssss100000nnnnnttttt", 1)
    DECODE(A64_SWP_2, "0f111000AR1sssss100000nnnnnttttt", 1)
    DECODE(A64_LSE_RMW, "1f111000AR1sssss0ooo00nnnnnttttt", 1)
    DECODE(A64_LSE_RMW_NARROW, "0f111000AR1sssss0ooo00nnnnnttttt", 1)
    DECODE(A64_AXFLAG, "11010101000000000100000001011111", 1)
    DECODE(A64_XAFLAG, "11010101000000000100000000111111", 1)
    DECODE(A64_CFINV, "11010101000000000100000000011111", 1)
    DECODE(A64_RMIF, "10111010000iiiiii00001nnnnn0oooo", 1)
    DECODE(A64_SETFD, "00111010000000000f0010nnnnn01101", 1)
    DECODE(A64_REV_VECTOR, "0QU01110ff100000000010nnnnnddddd", 1)
    DECODE(A64_TRND, "0Q001110ff0mmmmm0o1010nnnnnddddd", 1)
    DECODE(A64_SHA1H, "0101111000101000000010nnnnnddddd", 1)
    DECODE(A64_SHA1SU1, "0101111000101000000110nnnnnddddd", 1)
    DECODE(A64_SHA1C, "01011110000mmmmm000000nnnnnddddd", 1)
    DECODE(A64_SHA1M, "01011110000mmmmm001000nnnnnddddd", 1)
    DECODE(A64_SHA1P, "01011110000mmmmm000100nnnnnddddd", 1)
    DECODE(A64_SHA256SU0, "0101111000101000001010nnnnnddddd", 1)
    DECODE(A64_SHA256SU1, "01011110000mmmmm011000nnnnnddddd", 1)
    DECODE(A64_SHA256H, "01011110000mmmmm010000nnnnnddddd", 1)
    DECODE(A64_SHA256H2, "01011110000mmmmm010100nnnnnddddd", 1)
    DECODE(A64_UDF, "0000000000000000iiiiiiiiiiiiiiii", 1)
    DECODE(A64_BL, "100101iiiiiiiiiiiiiiiiiiiiiiiiii", 1)
    DECODE(A64_BC_COND, "01010100iiiiiiiiiiiiiiiiiii1cccc", 1)
    DECODE(A64_ADRP, "1ss10000iiiiiiiiiiiiiiiiiiiddddd", 1)
    DECODE(A64_PRFM_LITERAL, "11011000iiiiiiiiiiiiiiiiiiittttt", 1)
#undef DECODE
}

void arm64_insn_to_str(const arm64_insn_t* insn, uintptr_t addr, char* buff, size_t buf_size)
{
    const arm64_fields_t a = insn->fields;
    #define Rn a.n
    #define Rt a.t
    #define Rt2 a.t2
    #define Rm a.m
    #define Rd a.d
    #define Ra a.a
    #define Rs a.s
    #define sf a.f
    #define imm a.i
    #define option a.o
    #define shift a.h
    #define hw a.w
    #define cond a.c
    #define immr a.r
    #define imms a.s
    #define opc a.c
    switch (insn->op) {
    case A64_NOP: {
        snprintf(buff, buf_size, "NOP");
        return;
    }
    case A64_WFE: {
        snprintf(buff, buf_size, "WFE");
        return;
    }
    case A64_WFI: {
        snprintf(buff, buf_size, "WFI");
        return;
    }
    case A64_YIELD: {
        snprintf(buff, buf_size, "YIELD");
        return;
    }
    case A64_SEVL: {
        snprintf(buff, buf_size, "SEVL");
        return;
    }
    // --- LDR / STR
    case A64_LDP_POST_INDEX: {
        int offset = signExtend(imm, 7)<<(2+sf);
        snprintf(buff, buf_size, "LDP %s, %s, [%s], %s0x%x", sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt2]:Wt[Rt2], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDP_PRE_INDEX: {
        int offset = signExtend(imm, 7)<<(2+sf);
        snprintf(buff, buf_size, "LDP %s, %s, [%s, %s0x%x]!", sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt2]:Wt[Rt2], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDP_OFFSET: {
        int offset = signExtend(imm, 7)<<(2+sf);
        if(!offset)
            snprintf(buff, buf_size, "LDP %s, %s, [%s]", sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt2]:Wt[Rt2], XtSp[Rn]);
        else
            snprintf(buff, buf_size, "LDP %s, %s, [%s, %s0x%x]", sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt2]:Wt[Rt2], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STP_POST_INDEX: {
        int offset = signExtend(imm, 7)<<(2+sf);
        snprintf(buff, buf_size, "STP %s, %s, [%s], %s0x%x", sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt2]:Wt[Rt2], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STP_PRE_INDEX: {
        int offset = signExtend(imm, 7)<<(2+sf);
        snprintf(buff, buf_size, "STP %s, %s, [%s, %s0x%x]!", sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt2]:Wt[Rt2], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STP_OFFSET: {
        int offset = signExtend(imm, 7)<<(2+sf);
        if(!offset)
            snprintf(buff, buf_size, "STP %s, %s, [%s]", sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt2]:Wt[Rt2], XtSp[Rn]);
        else
            snprintf(buff, buf_size, "STP %s, %s, [%s, %s0x%x]", sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt2]:Wt[Rt2], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDR_POST_INDEX: {
        int size = insn->size;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDUR %s, [%s], %s0x%x", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDR_PRE_INDEX: {
        int size = insn->size;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDUR %s, [%s, %s0x%x]!", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDR_UNSCALED: {
        int size = insn->size;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDUR %s, [%s, %s0x%x]", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDURB: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDURB %s, [%s, %s0x%x]", Wt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDURH: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDURH %s, [%s, %s0x%x]", Wt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDURSB: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDURSB %s, [%s, %s0x%x]", a.x?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDURSH: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDURSH %s, [%s, %s0x%x]", a.x?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDURSW: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDURSW %s, [%s, %s0x%x]", Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDAPUR: {
        int size = insn->size;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDAPUR %s, [%s, %s0x%x]", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDAPURB: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDAPURB %s, [%s, %s0x%x]", Wt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDAPURH: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDAPURH %s, [%s, %s0x%x]", Wt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDAPURSB: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDAPURSB %s, [%s, %s0x%x]", a.x?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDAPURSH: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDAPURSH %s, [%s, %s0x%x]", a.x?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDAPURSW: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDAPURSW %s, [%s, %s0x%x]", Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STUR: {
        int size = insn->size;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STUR %s, [%s, %s0x%x]", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STURB: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STURB %s, [%s, %s0x%x]", Wt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STURH: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STURH %s, [%s, %s0x%x]", Wt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STLUR: {
        int size = insn->size;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STLUR %s, [%s, %s0x%x]", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STLURB: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STLURB %s, [%s, %s0x%x]", Wt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STLURH: {
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STLURH %s, [%s, %s0x%x]", Wt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDR_UNSIGNED: {
        int size = insn->size;
        int offset = (imm)<<size;
        if(offset)
            snprintf(buff, buf_size, "LDR %s, [%s, 0x%x]", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], offset);
        else
            snprintf(buff, buf_size, "LDR %s, [%s]", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn]);
        return;
    }
    case A64_LDR_LITERAL: {
        int size = (insn->size & 1)?3:2;
        int offset = signExtend(imm, 19)<<2;
        snprintf(buff, buf_size, "LDR %s, [#%+d]\t;%p", (size==2)?Wt[Rt]:Xt[Rt], offset, (void*)(addr+offset));
        return;
    }
    case A64_LDRSW_LITERAL: {
        int offset = signExtend(imm, 19)<<2;
        snprintf(buff, buf_size, "LDRSW %s, [#%+d]\t;%p", Xt[Rt], offset, (void*)(addr+offset));
        return;
    }
    case A64_LDR_VECTOR_LITERAL: {
        int offset = signExtend(imm, 19)<<2;
        const char* Y[] = {"S", "D", "Q", "?"};
        snprintf(buff, buf_size, "LDR %s%d, [#%+d]\t;%p", Y[sf], Rt, offset, (void*)(addr+offset));
        return;
    }
    case A64_LDR_REGISTER: {
        int size = insn->size;
        const char* extend[] = {"?0", "?1", "UXTW", "LSL", "?4", "?5", "SXTW", "SXTX"};
        int amount = size*a.S;
        if(option==3 && !amount)
            snprintf(buff, buf_size, "LDR %s, [%s, %s]", (size==2)?Wt[Rt]:Xt[Rt], XtSp[Rn], ((option&1)==0)?Wt[Rm]:Xt[Rm]);
        else
            snprintf(buff, buf_size, "LDR %s, [%s, %s, %s %d]", (size==2)?Wt[Rt]:Xt[Rt], XtSp[Rn], ((option&1)==0)?Wt[Rm]:Xt[Rm], extend[option], amount);
        return;
    }
    case A64_STR_POST_INDEX: {
        int size = insn->size;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STR %s, [%s], %s0x%x", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STR_PRE_INDEX: {
        int size = insn->size;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STR %s, [%s, %s0x%x]!", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STR_UNSIGNED: {
        int size = insn->size;
        int offset = (imm)<<size;
        if(offset)
            snprintf(buff, buf_size, "STR %s, [%s, 0x%x]", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn], offset);
        else
            snprintf(buff, buf_size, "STR %s, [%s]", (size==0b10)?Wt[Rt]:Xt[Rt], XtSp[Rn]);
        return;
    }
    case A64_STR_REGISTER: {
        int size = insn->size;
        const char* extend[] = {"?0", "?1", "UXTW", "LSL", "?4", "?5", "SXTW", "SXTX"};
        int amount = size*a.S;
        if(option==3 && !amount)
            snprintf(buff, buf_size, "STR %s, [%s, %s]", (size==2)?Wt[Rt]:Xt[Rt], XtSp[Rn], ((option&1)==0)?Wt[Rm]:Xt[Rm]);
        else
            snprintf(buff, buf_size, "STR %s, [%s, %s, %s %d]", (size==2)?Wt[Rt]:Xt[Rt], XtSp[Rn], ((option&1)==0)?Wt[Rm]:Xt[Rm], extend[option], amount);
        return;
    }
    case A64_STRB: {
        const char* extend[] = {"?0", "?1", "UXTW", "LSL", "?4", "?5", "SXTW", "SXTX"};
        int amount = a.S;
        if(option==3 && !amount)
            snprintf(buff, buf_size, "STRB %s, [%s, %s]", Wt[Rt], XtSp[Rn], ((option&1)==0)?Wt[Rm]:Xt[Rm]);
        else
            snprintf(buff, buf_size, "STRB %s, [%s, %s, %s %d]", Wt[Rt], XtSp[Rn], ((option&1)==0)?Wt[Rm]:Xt[Rm], extend[option], amount);
        return;
    }
    case A64_LDR_NARROW_POST_INDEX: {
        int size = a.x;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDR%c %s, [%s], %s0x%x", size?'H':'B', Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDR_NARROW_PRE_INDEX: {
        int size = a.x;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "LDR%c %s, [%s, %s0x%x]!", size?'H':'B', Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_LDR_NARROW_UNSIGNED: {
        int size = a.x;
        int offset = (imm)<<size;
        if(offset)
            snprintf(buff, buf_size, "LDR%c %s, [%s, 0x%x]", size?'H':'B', Xt[Rt], XtSp[Rn], offset);
        else
            snprintf(buff, buf_size, "LDR%c %s, [%s]", size?'H':'B', Xt[Rt], XtSp[Rn]);
        return;
    }
    case A64_STR_NARROW_POST_INDEX: {
        int size = a.x;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STR%c %s, [%s], %s0x%x", size?'H':'B', Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STR_NARROW_PRE_INDEX: {
        int size = a.x;
        int offset = signExtend(imm, 9);
        snprintf(buff, buf_size, "STR%c %s, [%s, %s0x%x]!", size?'H':'B', Xt[Rt], XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    case A64_STR_NARROW_UNSIGNED: {
        int size = a.x;
        int offset = (imm)<<size;
        if(offset)
            snprintf(buff, buf_size, "STR%c %s, [%s, 0x%x]", size?'H':'B', Xt[Rt], XtSp[Rn], offset);
        else
            snprintf(buff, buf_size, "STR%c %s, [%s]", size?'H':'B', Xt[Rt], XtSp[Rn]);
        return;
    }
    case A64_LDRSH_REGISTER: {
        const char* extend[] = {"?0", "?1", "UXTW", "LSL", "?4", "?5", "SXTW", "SXTX"};
        if (option == 3 && !a.S)
            snprintf(buff, buf_size, "LDRSH %s, [%s, %s]", a.x ? Wt[Rt] : Xt[Rt], XtSp[Rn], Xt[Rm]);
        else
            snprintf(buff, buf_size, "LDRSH %s, [%s, %s, %s %d]", a.x ? Wt[Rt] : Xt[Rt], XtSp[Rn],
                     (option & 1) ? Xt[Rm] : Wt[Rm], extend[option], a.S);
        return;
    }
    case A64_LDRSW: {
        int offset = imm<<2;
        if(!offset)
            snprintf(buff, buf_size, "LDRSW %s, [%s]", Xt[Rt], XtSp[Rn]);
        else
            snprintf(buff, buf_size, "LDRSW %s, [%s, #%d]", Xt[Rt], XtSp[Rn], offset);
        return;
    }
    case A64_LDRSH: {
        int offset = imm<<1;
        if(!offset)
            snprintf(buff, buf_size, "LDRSH %s, [%s]", a.x?Wt[Rt]:Xt[Rt], XtSp[Rn]);
        else
            snprintf(buff, buf_size, "LDRSH %s, [%s, #%d]", a.x?Wt[Rt]:Xt[Rt], XtSp[Rn], offset);
        return;
    }
    case A64_LDRSB: {
        int offset = imm<<1;
        if(!offset)
            snprintf(buff, buf_size, "LDRSB %s, [%s]", a.x?Wt[Rt]:Xt[Rt], XtSp[Rn]);
        else
            snprintf(buff, buf_size, "LDRSB %s, [%s, #%d]", a.x?Wt[Rt]:Xt[Rt], XtSp[Rn], offset);
        return;
    }

    case A64_STLXR: {
        if(a.L)
            snprintf(buff, buf_size, "LDAXR%s %s, [%s]", (sf==0)?"B":((sf==1)?"H":""), (sf==2)?Wt[Rt]:Xt[Rt], XtSp[Rn]);
        else
            snprintf(buff, buf_size, "STLXR%s %s, %s, [%s]", (sf==0)?"B":((sf==1)?"H":""), (sf==2)?Wt[Rs]:Xt[Rs], (sf==2)?Wt[Rt]:Xt[Rt], XtSp[Rn]);
        return;
    }

    case A64_STXR: {
        if(a.L)
            snprintf(buff, buf_size, "LDXR%s %s, [%s]", (sf==0)?"B":((sf==1)?"H":""), (sf==2)?Wt[Rt]:Xt[Rt], XtSp[Rn]);
        else
            snprintf(buff, buf_size, "STXR%s %s, %s, [%s]", (sf==0)?"B":((sf==1)?"H":""), (sf==2)?Wt[Rs]:Xt[Rs], (sf==2)?Wt[Rt]:Xt[Rt], XtSp[Rn]);
        return;
    }

    // --- MOV (REGS: see Logic MOV==ORR, MVN==ORN)
    case A64_MOVZ: {
        if(!hw)
            snprintf(buff, buf_size, "MOVZ %s, 0x%x", sf?Xt[Rd]:Wt[Rd], imm);
        else
            snprintf(buff, buf_size, "MOVZ %s, 0x%x LSL %d", sf?Xt[Rd]:Wt[Rd], imm, 16*hw);
        return;
    }
    case A64_MOVN: {
        if(sf) {
            uint64_t noti=~(((uint64_t)imm)<<(hw*16));
            if(!hw)
                snprintf(buff, buf_size, "MOVN %s, 0x%x\t; 0x%"PRIx64, Xt[Rd], imm, noti);
            else
                snprintf(buff, buf_size, "MOVN %s, 0x%x LSL %d\t; 0x%"PRIx64, Xt[Rd], imm, 16*hw, noti);
        } else {
            uint32_t noti=~(((uint32_t)imm)<<(hw*16));
            if(!hw)
                snprintf(buff, buf_size, "MOVN %s, 0x%x\t; 0x%x", Wt[Rd], imm, noti);
            else
                snprintf(buff, buf_size, "MOVN %s, 0x%x LSL %d\t; 0x%x", Wt[Rd], imm, 16*hw, noti);
        }
        return;
    }
    case A64_MOVK: {
        if(!hw)
            snprintf(buff, buf_size, "MOVK %s, 0x%x", sf?Xt[Rd]:Wt[Rd], imm);
        else
            snprintf(buff, buf_size, "MOVK %s, 0x%x LSL %d", sf?Xt[Rd]:Wt[Rd], imm, 16*hw);
        return;
    }

    // --- MATH
    case A64_CMP_EXTENDED: {
        int R = 0;
        if(option==0b011 || option==0b111)
            R = 1;
        const char* extends[] ={"UXTB", "UXTH", "UXTW", "UXTX", "SXTB", "SXTH", "SXTW", "SXTX"};
        if(imm==0 && option==(sf?3:2))
            snprintf(buff, buf_size, "CMP %s, %s", sf?XtSp[Rn]:WtSp[Rn], (sf&&R)?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "CMP %s, %s, %s 0x%x", sf?XtSp[Rn]:WtSp[Rn], (sf&&R)?Xt[Rm]:Wt[Rm], extends[option], imm);
        return;
    }
    case A64_CMP_IMMEDIATE: {
        if(shift==0)
            snprintf(buff, buf_size, "CMP %s, 0x%x", sf?XtSp[Rn]:WtSp[Rn], imm);
        else
            snprintf(buff, buf_size, "CMP %s, 0x%x", sf?XtSp[Rn]:WtSp[Rn], imm<<12);
        return;
    }
    case A64_CMP_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "???"};
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "CMP %s, %s", sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "CMP %s, %s %s %d", sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_ADD_IMMEDIATE: {
        if((Rd==31 || Rn==31) && shift==0 && imm==0)
            snprintf(buff, buf_size, "MOV %s, %s, 0x%x", sf?XtSp[Rd]:WtSp[Rd], sf?XtSp[Rn]:WtSp[Rn], imm);
        else if(shift==0)
            snprintf(buff, buf_size, "ADD %s, %s, 0x%x", sf?XtSp[Rd]:WtSp[Rd], sf?XtSp[Rn]:WtSp[Rn], imm);
        else if (shift==1)
            snprintf(buff, buf_size, "ADD %s, %s, 0x%x", sf?XtSp[Rd]:WtSp[Rd], sf?XtSp[Rn]:WtSp[Rn], imm<<12);
        else
            snprintf(buff, buf_size, "ADD with unhandled shift %d", shift);
        return;
    }
    case A64_ADDS_IMMEDIATE: {
        if(shift==0)
            snprintf(buff, buf_size, "ADDS %s, %s, 0x%x", sf?Xt[Rd]:Wt[Rd], sf?XtSp[Rn]:WtSp[Rn], imm);
        else if (shift==1)
            snprintf(buff, buf_size, "ADDS %s, %s, 0x%x", sf?Xt[Rd]:Wt[Rd], sf?XtSp[Rn]:WtSp[Rn], imm<<12);
        else
            snprintf(buff, buf_size, "ADDS with unhandled shift %d", shift);
        return;
    }
    case A64_ADD_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "???"};
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "ADD %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "ADD %s, %s, %s %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_ADDS_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "???"};
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "ADDS %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "ADDS %s, %s, %s %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_SUB_IMMEDIATE: {
        if(shift==0)
            snprintf(buff, buf_size, "SUB %s, %s, 0x%x", sf?XtSp[Rd]:WtSp[Rd], sf?XtSp[Rn]:WtSp[Rn], imm);
        else if (shift==1)
            snprintf(buff, buf_size, "SUB %s, %s, 0x%x", sf?XtSp[Rd]:WtSp[Rd], sf?XtSp[Rn]:WtSp[Rn], imm<<12);
        else
            snprintf(buff, buf_size, "SUB with unhandled shift %d", shift);
        return;
    }
    case A64_SUBS_IMMEDIATE: {
        if(shift==0)
            snprintf(buff, buf_size, "SUBS %s, %s, 0x%x", sf?Xt[Rd]:Wt[Rd], sf?XtSp[Rn]:WtSp[Rn], imm);
        else if (shift==1)
            snprintf(buff, buf_size, "SUBS %s, %s, 0x%x", sf?Xt[Rd]:Wt[Rd], sf?XtSp[Rn]:WtSp[Rn], imm<<12);
        else
            snprintf(buff, buf_size, "SUBS with unhandled shift %d", shift);
        return;
    }
    case A64_SUB_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "???"};
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "SUB %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "SUB %s, %s, %s %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_SUBS_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "???"};
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "SUBS %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "SUBS %s, %s, %s %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_ADC: {
        snprintf(buff, buf_size, "ADC %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }
    case A64_ADCS: {
        snprintf(buff, buf_size, "ADCS %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }
    case A64_SBC: {
        if(Rn==31)
            snprintf(buff, buf_size, "NGC %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "SBC %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }
    case A64_SBCS: {
        if(Rn==31)
            snprintf(buff, buf_size, "NGCS %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "SBCS %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }
    case A64_SUB_EXTENDED: {
        const char* shifts[2][8] = {{ "UXTB", "UXTH", "LSL", "UXTX", "SXTB", "SXTH", "SXTW", "SXTX"}, {"UXTB", "UXTH", "UXTW", "LSL", "SXTB", "SXTH", "SXTW", "SXTX" }};
        if(((sf==0 && option==2) || (sf==1 && option==3)) && imm==0)
            snprintf(buff, buf_size, "SUB %s, %s, %s", sf?XtSp[Rd]:WtSp[Rd], sf?XtSp[Rn]:WtSp[Rn], sf?XtSp[Rm]:WtSp[Rm]);
        else if(imm==0)
            snprintf(buff, buf_size, "SUB %s, %s, %s %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[sf][option]);
        else
            snprintf(buff, buf_size, "SUB %s, %s, %s %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[sf][option], imm);
        return;
    }
    case A64_ADD_EXTENDED: {
        const char* shifts[2][8] = {{ "UXTB", "UXTH", "LSL", "UXTX", "SXTB", "SXTH", "SXTW", "SXTX"}, {"UXTB", "UXTH", "UXTW", "LSL", "SXTB", "SXTH", "SXTW", "SXTX" }};
        if(((sf==0 && option==2) || (sf==1 && option==3)) && imm==0)
            snprintf(buff, buf_size, "ADD %s, %s, %s", sf?XtSp[Rd]:WtSp[Rd], sf?XtSp[Rn]:WtSp[Rn], sf?XtSp[Rm]:WtSp[Rm]);
        else if(imm==0)
            snprintf(buff, buf_size, "ADD %s, %s, %s %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[sf][option]);
        else
            snprintf(buff, buf_size, "ADD %s, %s, %s %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[sf][option], imm);
        return;
    }
    // ---- LOGIC
    case A64_ANDS_IMMEDIATE: {
        uint64_t i = DecodeBitMasks(a.N, imms, immr);
        if(!sf) i&=0xffffffff;
        if(sf==0 && a.N==1)
            snprintf(buff, buf_size, "invalid ANDS %s, %s, 0x%"PRIx64, Wt[Rd], Wt[Rn], i);
        else if(Rd==31)
            snprintf(buff, buf_size, "TST %s, 0x%"PRIx64, sf?Xt[Rn]:Wt[Rn], i);
        else
            snprintf(buff, buf_size, "ANDS %s, %s, 0x%"PRIx64, sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], i);
        return;
    }
    case A64_ANDS_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "ROR" };
        if(shift==0 && imm==0) {
            if(Rd==31)
                snprintf(buff, buf_size, "TST %s, %s", sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
            else
                snprintf(buff, buf_size, "ANDS %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        } else {
            if(Rd==31)
                snprintf(buff, buf_size, "TST %s, %s, %s %d", sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
            else
                snprintf(buff, buf_size, "ANDS %s, %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        }
        return;
    }
    case A64_BIC: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "ROR" };
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "BIC %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "BIC %s, %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_BICS: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "ROR" };
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "BICS %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "BICS %s, %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_ORR_IMMEDIATE: {
        uint64_t i = DecodeBitMasks(a.N, imms, immr);
        if(!sf) i&=0xffffffff;
        if(sf==0 && a.N==1)
            snprintf(buff, buf_size, "invalid ORR %s, %s, 0x%"PRIx64, Wt[Rd], Wt[Rn], i);
        else
            snprintf(buff, buf_size, "ORR %s, %s, 0x%"PRIx64, sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], i);
        return;
    }
    case A64_ORN_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "ROR" };
        if(Rn==31) {
            if(shift==0 && imm==0)
                snprintf(buff, buf_size, "MVN %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rm]:Wt[Rm]);
            else
                snprintf(buff, buf_size, "MVN %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        } else if(shift==0 && imm==0)
            snprintf(buff, buf_size, "ORN %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "ORN %s, %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_ORR_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "ROR" };
        if(Rn==31) {
            if(shift==0 && imm==0)
                snprintf(buff, buf_size, "MOV %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rm]:Wt[Rm]);
            else
                snprintf(buff, buf_size, "MOV %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        } else if(shift==0 && imm==0)
            snprintf(buff, buf_size, "ORR %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "ORR %s, %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_EOR_IMMEDIATE: {
        uint64_t i = DecodeBitMasks(a.N, imms, immr);
        if(!sf) i&=0xffffffff;
        if(sf==0 && a.N==1)
            snprintf(buff, buf_size, "invalid EOR %s, %s, 0x%"PRIx64, Wt[Rd], Wt[Rn], i);
        else
            snprintf(buff, buf_size, "EOR %s, %s, 0x%"PRIx64, sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], i);
        return;
    }
    case A64_EOR_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "ROR" };
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "EOR %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "EOR %s, %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }
    case A64_AND_IMMEDIATE: {
        uint64_t i = DecodeBitMasks(a.N, imms, immr);
        if(!sf) i&=0xffffffff;
        if(sf==0 && a.N==1)
            snprintf(buff, buf_size, "invalid AND %s, %s, 0x%"PRIx64, Wt[Rd], Wt[Rn], i);
        else
            snprintf(buff, buf_size, "AND %s, %s, 0x%"PRIx64, sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], i);
        return;
    }
    case A64_AND_SHIFTED: {
        const char* shifts[] = { "LSL", "LSR", "ASR", "ROR" };
        if(shift==0 && imm==0)
            snprintf(buff, buf_size, "AND %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "AND %s, %s, %s, %s %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], shifts[shift], imm);
        return;
    }

    // ---- SHIFT
    case A64_UBFM: {
        if(sf && imms!=0b111111 && imms+1==immr)
            snprintf(buff, buf_size, "LSL %s, %s, %d", Xt[Rd], Xt[Rn], 63-imms);
        else if(!sf && imms!=0b011111 && imms+1==immr)
            snprintf(buff, buf_size, "LSL %s, %s, %d", Wt[Rd], Wt[Rn], 31-imms);
        else if(sf && imms==0b111111)
            snprintf(buff, buf_size, "LSR %s, %s, %d", Xt[Rd], Xt[Rn], immr);
        else if(!sf && imms==0b011111)
            snprintf(buff, buf_size, "LSR %s, %s, %d", Wt[Rd], Wt[Rn], immr);
        else if(immr==0 && imms==0b000111)
            snprintf(buff, buf_size, "UXTB %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn]);
        else if(immr==0 && imms==0b001111)
            snprintf(buff, buf_size, "UXTH %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn]);
        else if(imms>=immr)
            snprintf(buff, buf_size, "UBFX %s, %s, %d, %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], immr, imms-immr+1);
        else
            snprintf(buff, buf_size, "UBFM %s, %s, %d, %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], immr, imms);

        return;
    }

    case A64_ASR: {
        snprintf(buff, buf_size, "ASR %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }

    case A64_SBFM: {
        if(sf && imms==0b111111)
            snprintf(buff, buf_size, "ASR %s, %s, %d", Xt[Rd], Xt[Rn], immr);
        else if(!sf && imms==0b011111)
            snprintf(buff, buf_size, "ASR %s, %s, %d", Wt[Rd], Wt[Rn], immr);
        else if(immr==0 && imms==0b000111)
            snprintf(buff, buf_size, "SXTB %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn]);
        else if(immr==0 && imms==0b001111)
            snprintf(buff, buf_size, "SXTH %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn]);
        else if(sf && immr==0 && imms==0b011111)
            snprintf(buff, buf_size, "SXTW %s, %s", Xt[Rd], Wt[Rn]);
        else if(imms>=immr)
            snprintf(buff, buf_size, "SBFX %s, %s, %d, %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], immr, imms-immr+1);
        else
            snprintf(buff, buf_size, "SBFM %s, %s, %d, %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], immr, imms);
        return;
    }

    case A64_EXTR: {
        if(Rn==Rm)
            snprintf(buff, buf_size, "ROR %s, %s, %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], imms);
        else
            snprintf(buff, buf_size, "EXTR %s, %s, %s, %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], imms);
        return;
    }

    case A64_ROR: {
        snprintf(buff, buf_size, "ROR %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }

    case A64_LSR: {
        snprintf(buff, buf_size, "LSR %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }

    case A64_LSL: {
        snprintf(buff, buf_size, "LSL %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }

    case A64_BFXIL: {
        if(imms<immr) {
            int width = imms + 1;
            int lsb = ((-immr)%(sf?64:32))&(sf?0x3f:0x1f);
            if(Rn==31)
                snprintf(buff, buf_size, "BFC %s, %d, %d", sf?Xt[Rd]:Wt[Rd], lsb, width);
            else
                snprintf(buff, buf_size, "BFI %s, %s, %d, %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], lsb, width);
        } else {
            if(Rn==31 && immr==0)
                snprintf(buff, buf_size, "BFC %s, %d, %d", sf?Xt[Rd]:Wt[Rd], immr, imms-immr+1);
            else
                snprintf(buff, buf_size, "BFXIL %s, %s, %d, %d", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], immr, imms-immr+1);
        }
        return;
    }
    // ---- BRANCH / TEST
    case A64_BR: {
        snprintf(buff, buf_size, "BR %s", Xt[Rn]);
        return;
    }
    case A64_BLR: {
        snprintf(buff, buf_size, "BLR %s", Xt[Rn]);
        return;
    }
    case A64_RET: {
        if(Rn==30)
            snprintf(buff, buf_size, "RET");
        else
            snprintf(buff, buf_size, "RET %s", Xt[Rn]);
        return;
    }
    case A64_B_COND:
    case A64_BC_COND: {
        int offset = signExtend(imm, 19)<<2;
        snprintf(buff, buf_size, "%s.%s #+%di\t; %p", insn->op == A64_B_COND ? "B" : "BC", conds[cond], offset>>2, (void*)(addr + offset));
        return;
    }
    case A64_B:
    case A64_BL: {
        int offset = signExtend(imm, 26)<<2;
        snprintf(buff, buf_size, "%s #+%di\t; %p", insn->op == A64_B ? "B" : "BL", offset>>2, (void*)(addr + offset));
        return;
    }
    case A64_CBZ: {
        int offset = signExtend(imm, 19)<<2;
        snprintf(buff, buf_size, "CBZ %s, #%+di\t; %p", sf?Xt[Rt]:Wt[Rt], offset>>2, (void*)(addr + offset));
        return;
    }
    case A64_CBNZ: {
        int offset = signExtend(imm, 19)<<2;
        snprintf(buff, buf_size, "CBNZ %s, #%+di\t; %p", sf?Xt[Rt]:Wt[Rt], offset>>2, (void*)(addr + offset));
        return;
    }
    case A64_TBZ: {
        int offset = signExtend(imm, 14)<<2;
        snprintf(buff, buf_size, "TBZ %s, %d, #%+di\t; %p", (imms<31)?Xt[Rt]:Wt[Rt], imms, offset>>2, (void*)(addr + offset));
        return;
    }
    case A64_TBNZ: {
        int offset = signExtend(imm, 14)<<2;
        snprintf(buff, buf_size, "TBNZ %s, %d, #%+di\t; %p", (imms<31)?Xt[Rt]:Wt[Rt], imms, offset>>2, (void*)(addr + offset));
        return;
    }

    case A64_CSINC: {
        if(Rm!=31 && (cond&0b1110)!=0b1110 && Rn!=31 && Rn==Rm)
            snprintf(buff, buf_size, "CINC %s, %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], conds[cond^1]);
        else if(Rm==31 && (cond&0b1110)!=0b1110 && Rn==31)
            snprintf(buff, buf_size, "CSET %s,%s", sf?Xt[Rd]:Wt[Rd], conds[cond^1]);
        else
            snprintf(buff, buf_size, "CSINC %s, %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], conds[cond]);
        return;
    }

    case A64_CSINV: {
        if(Rm!=31 && (cond&0b1110)!=0b1110 && Rn!=31 && Rn==Rm)
            snprintf(buff, buf_size, "CINV %s, %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], conds[cond^1]);
        else if(Rm==31 && (cond&0b1110)!=0b1110 && Rn==31)
            snprintf(buff, buf_size, "CSETM %s,%s", sf?Xt[Rd]:Wt[Rd], conds[cond^1]);
        else
            snprintf(buff, buf_size, "CSINV %s, %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], conds[cond]);
        return;
    }

    case A64_CSNEG: {
        if((cond&0b1110)!=0b1110 && Rn==Rm)
            snprintf(buff, buf_size, "CNEG %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], conds[cond^1]);
        else
            snprintf(buff, buf_size, "CSNEG %s, %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], conds[cond]);
        return;
    }
    case A64_CSEL: {
        snprintf(buff, buf_size, "CSEL %s, %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], conds[cond]);
        return;
    }
    case A64_CCMP: {
        snprintf(buff, buf_size, "CCMP %s, %s, %s 0x%x", sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], conds[cond], imm);
        return;
    }

    // MISC Bits
    case A64_CL: {
        snprintf(buff, buf_size, "CL%c %s, %s", option?'S':'Z', sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn]);
        return;
    }
    case A64_RBIT: {
        snprintf(buff, buf_size, "RBIT %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn]);
        return;
    }
    case A64_REV_GPR: {
        if(!sf && option==2)
            snprintf(buff, buf_size, "REV %s, %s", Wt[Rd], Wt[Rn]);
        else if (sf && option==3)
            snprintf(buff, buf_size, "REV %s, %s", Xt[Rd], Xt[Rn]);
        else
            snprintf(buff, buf_size, "REV%d %s, %s", 8<<option, sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn]);
        return;
    }

    // MULL ADD
    case A64_MULL: {
        if(Ra==31)
            snprintf(buff, buf_size, "%cMULL %s, %s, %s", a.U?'U':'S', Xt[Rd], Wt[Rn], Wt[Rm]);
        else
            snprintf(buff, buf_size, "%cMADDL %s, %s, %s, %s", a.U?'U':'S', Xt[Rd], Wt[Rn], Wt[Rm], Xt[Ra]);
        return;
    }
    case A64_MULH: {
        snprintf(buff, buf_size, "%cMULH %s, %s, %s", a.U?'U':'S', Xt[Rd], Xt[Rn], Xt[Rm]);
        return;
    }
    case A64_MADD: {
        if(Ra==31)
            snprintf(buff, buf_size, "MUL %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "MADD %s, %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], sf?Xt[Ra]:Wt[Ra]);
        return;
    }
    case A64_MSUB: {
        if(Ra==31)
            snprintf(buff, buf_size, "MNEG %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        else
            snprintf(buff, buf_size, "MSUB %s, %s, %s, %s", sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm], sf?Xt[Ra]:Wt[Ra]);
        return;
    }

    // DIV
    case A64_DIV: {
        snprintf(buff, buf_size, "%cDIV %s, %s, %s", option?'S':'U', sf?Xt[Rd]:Wt[Rd], sf?Xt[Rn]:Wt[Rn], sf?Xt[Rm]:Wt[Rm]);
        return;
    }

    // MRS / MSR
    case A64_MSR_NZCV:
        snprintf(buff, buf_size, "MSR nzcv, %s", Xt[Rt]);
        return;
    case A64_MSR: {
        const char* reg=NULL;
        if(a.o==1 && a.p==3 && a.n==4 && a.m==4 && a.t2==2)
            reg="fpcr";

        if(!reg)
            snprintf(buff, buf_size, "MSR S%d_%d_%d_%d_%d, %s", 2+a.o, a.p, a.n, a.m, a.t2, Xt[Rt]);
        else
            snprintf(buff, buf_size, "MSR %s, %s", reg, Xt[Rt]);
        return;
    }
    case A64_MRS_NZCV:
        snprintf(buff, buf_size, "MRS %s, nzcv", Xt[Rt]);
        return;
    case A64_MRS: {
        const char* reg=NULL;
        if(a.o==1 && a.p==3 && a.n==4 && a.m==4 && a.t2==2)
            reg="fpcr";

        if(!reg)
            snprintf(buff, buf_size, "MRS %s, S%d_%d_%d_%d_%d", Xt[Rt], 2+a.o, a.p, a.n, a.m, a.t2);
        else
            snprintf(buff, buf_size, "MRS %s, %s", Xt[Rt], reg);
        return;
    }

    //  ----------- NEON / FPU

    // VORR/VAND/VBIC/VORN
    case A64_ORR_VECTOR: {
        char q = a.Q?'Q':'D';
        if(Rn==Rm)
            snprintf(buff, buf_size, "VMOV %c%d, %c%d", q, Rd, q, Rn);
        else
            snprintf(buff, buf_size, "VORR %c%d, %c%d, %c%d", q, Rd, q, Rn, q, Rm);
        return;
    }
    case A64_VORN: {
        char q = a.Q?'Q':'D';
        snprintf(buff, buf_size, "VORN %c%d, %c%d, %c%d", q, Rd, q, Rn, q, Rm);
        return;
    }
    case A64_VAND: {
        char q = a.Q?'Q':'D';
        snprintf(buff, buf_size, "VAND %c%d, %c%d, %c%d", q, Rd, q, Rn, q, Rm);
        return;
    }
    case A64_VBIC: {
        char q = a.Q?'Q':'D';
        snprintf(buff, buf_size, "VBIC %c%d, %c%d, %c%d", q, Rd, q, Rn, q, Rm);
        return;
    }
    // UMOV
    case A64_UMOV: {
        char s = '?';
        int sz=0;
        if(a.Q==0 && immr&1) {s='B'; sz=0; }
        else if(a.Q==0 && (immr&3)==2) {s='H'; sz=1; }
        else if(a.Q==0 && (immr&7)==4) {s='S'; sz=2; }
        else if(a.Q==1 && (immr&15)==8) {s='D'; sz=3; }
        int index = (immr)>>(sz+1);
        if(sz>2)
            snprintf(buff, buf_size, "MOV %s, V%d.%c[%d]", a.Q?Xt[Rd]:Wt[Rd], Rn, s, index);
        else
            snprintf(buff, buf_size, "UMOV %s, V%d.%c[%d]", a.Q?Xt[Rd]:Wt[Rd], Rn, s, index);
        return;
    }
    // SMOV
    case A64_SMOV: {
        char s = '?';
        int sz=0;
        if(a.Q==0 && immr&1) {s='B'; sz=0; }
        else if(/*a.Q==0 &&*/ (immr&3)==2) {s='H'; sz=1; }
        else if(/*a.Q==0 &&*/ (immr&7)==4) {s='S'; sz=2; }
        else if(a.Q==1 && (immr&15)==8) {s='D'; sz=3; }
        int index = (immr)>>(sz+1);
        if(sz>2)
            snprintf(buff, buf_size, "MOV %s, V%d.%c[%d]", a.Q?Xt[Rd]:Wt[Rd], Rn, s, index);
        else
            snprintf(buff, buf_size, "SMOV %s, V%d.%c[%d]", a.Q?Xt[Rd]:Wt[Rd], Rn, s, index);
        return;
    }
    // VEOR
    case A64_VEOR: {
        char q = a.Q?'Q':'D';
        snprintf(buff, buf_size, "VEOR %c%d, %c%d, %c%d", q, Rd, q, Rn, q, Rm);
        return;
    }

    // VADD / VSUB
    case A64_VADD_SUB: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[((sf)<<1) | a.Q];
        snprintf(buff, buf_size, "V%s V%d.%s, V%d.%s, V%d.%s", a.U?"SUB":"ADD", Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }

    // VMUL
    case A64_VMUL: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[((sf)<<1) | a.Q];
        snprintf(buff, buf_size, "VMUL V%d.%s, V%d.%s, V%d.%s", Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }
    case A64_VBIT_SELECT: {
        const char* names[] = {"", "VBSL", "VBIT", "VBIF"};
        char q = a.Q?'Q':'D';
        snprintf(buff, buf_size, "%s %c%d, %c%d, %c%d", names[sf], q, Rd, q, Rn, q, Rm);
        return;
    }
    // CMP
    case A64_VCMEQ: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[((sf)<<1) | a.Q];
        snprintf(buff, buf_size, "VCMEQ V%d.%s, V%d.%s, V%d.%s", Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }
    // CMP zero
    case A64_VCMP_ZERO: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Z[] = {"GT", "GE", "EQ", "LE"};
        const char* Vd = Y[((sf)<<1) | a.Q];
        const char* Cond = Z[(a.o << 1 | a.U)];
        snprintf(buff, buf_size, "VCM%s V%d.%s, V%d.%s, #0", Cond, Rd, Vd, Rn, Vd);
        return;
    }
    // CMPLT zero
    case A64_VCMLT: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[((sf)<<1) | a.Q];
        snprintf(buff, buf_size, "VCMLT V%d.%s, V%d.%s, #0", Rd, Vd, Rn, Vd);
        return;
    }
    // MIN/MAX
    case A64_VMIN_MAX: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[((sf)<<1) | a.Q];
        snprintf(buff, buf_size, "%c%s V%d.%s, V%d.%s, V%d.%s", a.U?'U':'S', a.o?"MIN":"MAX", Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }

    // MOV immediate (un)shifted 8-bit
    case A64_MOVI: {
        const char* Y[] = {"8B", "16B"};
        const char* Vd = Y[a.Q];
        snprintf(buff, buf_size, "MOVI V%d.%s, #0x%x", Rd, Vd, imm);
        return;
    }
    // MOV immediate unshifted 16-bit & 32-bit
    case A64_MOVI_16_32: {
        const char* Y[] = {"2S", "4S", "4H", "8H"};
        const char* Vd = Y[(sf<<1)| a.Q];
        int sh = 0;

        snprintf(buff, buf_size, "MOVI V%d.%s, #0x%x", Rd, Vd, imm<<sh);
        return;
    }
    // MOV immediate shifted 16-bit
    case A64_MOVI_SHIFTED_16: {
        const char* Y[] = {"4H", "8H"};
        const char* Vd = Y[a.Q];

        snprintf(buff, buf_size, "MOVI V%d.%s, #0x%x", Rd, Vd, imm<<8);
        return;
    }
    // MOV immediate 64-bit
    case A64_MOVI_64: {
        uint64_t tmp64u = 0;
        for(int i=0; i<8; ++i)
            if((imm)&(1<<i))
                tmp64u |= 0xffLL<<(i*8);

        if(a.Q)
            snprintf(buff, buf_size, "MOVI V%d.2D, #0x%016"PRIx64, Rd, tmp64u);
        else
            snprintf(buff, buf_size, "MOVI D%d, #0x%016"PRIx64, Rd, tmp64u);
        return;
    }

    // Shift
    case A64_SHRN: {
        const char* narrow[] = {"8B", "16B", "4H", "8H", "2S", "4S"};
        const char* wide[] = {"8H", "4S", "2D"};
        int size = a.h >= 4 ? 2 : (a.h >= 2 ? 1 : 0);
        int amount = (16 << size) - ((a.h << 3) | a.r);
        snprintf(buff, buf_size, "SHRN%s V%d.%s, V%d.%s, #%d", a.Q ? "2" : "", Rd, narrow[size * 2 + a.Q], Rn, wide[size], amount);
        return;
    }
    case A64_SHR: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd ="??";
        int s = 0;
        if(shift==0b0001) {Vd = Y[a.Q]; s=16-((shift)<<3 | immr);}
        else if((shift&0b1110)==0b0010) {Vd = Y[2+a.Q]; s=32-((shift)<<3 | immr);}
        else if((shift&0b1100)==0b0100) {Vd = Y[4+a.Q]; s=64-((shift)<<3 | immr);}
        else if((shift&0b1000)==0b1000) {Vd = Y[6+a.Q]; s=128-((shift)<<3 | immr);}
        snprintf(buff, buf_size, "%cSHR V%d.%s, V%d.%s, #%d", a.U?'U':'S', Rd, Vd, Rn, Vd, s);
        return;
    }

    // INS
    case A64_INS: {
        char s = '?';
        int idx1=0, idx2=0;
        if(immr&1) {s='B'; idx1=(immr)>>1; idx2 = imms; }
        else if((immr&3)==2) {s='H'; idx1=(immr)>>2; idx2=(imms)>>1;}
        else if((immr&7)==4) {s='S'; idx1=(immr)>>3; idx2=(imms)>>2;}
        else if((immr&15)==8) {s='D'; idx1=(immr)>>4; idx2=(imms)>>3;}
        snprintf(buff, buf_size, "INS V%d.%c[%d], V%d.%c[%d]", Rd, s, idx1, Rn, s, idx2);
        return;
    }
    case A64_INS_2: {
        char s = '?', R = 0;
        int idx1=0;
        if(immr&1) {s='B'; idx1=(immr)>>1; }
        else if((immr&3)==2) {s='H'; idx1=(immr)>>2;}
        else if((immr&7)==4) {s='S'; idx1=(immr)>>3;}
        else if((immr&15)==8) {s='D'; idx1=(immr)>>4; R=1;}
        snprintf(buff, buf_size, "INS V%d.%c[%d], %s", Rd, s, idx1, R?Xt[Rn]:Wt[Rn]);
        return;
    }

    // ADR
    case A64_ADR:
    case A64_ADRP:
        snprintf(buff, buf_size, "%s, %s, %"PRId64, insn->op == A64_ADR ? "ADR" : "ADRP", Xt[Rd],
                 signExtend((imm << 2) | imms, 21) * (insn->op == A64_ADRP ? 4096 : 1));
        return;
    case A64_PRFM_LITERAL: {
        int offset = signExtend(imm, 19) * 4;
        snprintf(buff, buf_size, "PRFM #%u, [#%+d]\t;%p", Rt, offset, (void*)(addr + offset));
        return;
    }

    // LDR / STR
    case A64_VECTOR_MEM_UNSIGNED: {
        char s = '?';
        int size=imms;
        int op=0;
        if(size==0 && opc==1) {s='B';}
        else if(size==1 && opc==1) {s='H';}
        else if(size==2 && opc==1) {s='S';}
        else if(size==3 && opc==1) {s='D';}
        else if(size==0 && opc==3) {s='Q'; size = 4;}
        else if(size==0 && opc==0) {s='B'; op=1;}
        else if(size==1 && opc==0) {s='H'; op=1;}
        else if(size==2 && opc==0) {s='S'; op=1;}
        else if(size==3 && opc==0) {s='D'; op=1;}
        else if(size==0 && opc==2) {s='Q'; op=1; size = 4;}

        int offset = imm<<size;
        if(!offset)
            snprintf(buff, buf_size, "%s %c%d, [%s]", op?"STR":"LDR", s, Rt, XtSp[Rn]);
        else
            snprintf(buff, buf_size, "%s %c%d, [%s, 0x%x]", op?"STR":"LDR", s, Rt, XtSp[Rn], offset);
        return;
    }
    case A64_VECTOR_MEM_UNSCALED: {
        char s = '?';
        int size=imms;
        int op=0;
        if(size==0 && opc==1) {s='B';}
        else if(size==1 && opc==1) {s='H';}
        else if(size==2 && opc==1) {s='S';}
        else if(size==3 && opc==1) {s='D';}
        else if(size==0 && opc==3) {s='Q'; size = 4;}
        else if(size==0 && opc==0) {s='B'; op=1;}
        else if(size==1 && opc==0) {s='H'; op=1;}
        else if(size==2 && opc==0) {s='S'; op=1;}
        else if(size==3 && opc==0) {s='D'; op=1;}
        else if(size==0 && opc==2) {s='Q'; op=1; size = 4;}

        const char* extend[] = {"?0", "?1", "UXTW", "LSL", "?4", "?5", "SXTW", "SXTX"};
        int amount = size*a.S;
        if(option==3 && !amount)
            snprintf(buff, buf_size, "%s %c%d, [%s, %s]", op?"STR":"LDR", s, Rt, XtSp[Rn], ((option&1)==0)?Wt[Rm]:Xt[Rm]);
        else
            snprintf(buff, buf_size, "%s %c%d, [%s, %s, %s %d]", op?"STR":"LDR", s, Rt, XtSp[Rn], ((option&1)==0)?Wt[Rm]:Xt[Rm], extend[option], amount);
        return;
    }

    // FADD
    case A64_VFADD: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFADD %c%d.%d%c, %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d, s, Rm, n, d);
        return;
    }
    case A64_FADD: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FADD %c%d, %c%d, %c%d", s, Rd, s, Rn, s, Rm);
        return;
    }

    case A64_FCADD: {
        char element = sf?'D':'S';
        int lanes = sf?2:4;
        snprintf(buff, buf_size, "FCADD V%d.%d%c, V%d.%d%c, V%d.%d%c, #90", Rd, lanes, element, Rn, lanes, element, Rm, lanes, element);
        return;
    }

    // FSUB
    case A64_VFSUB: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFSUB %c%d.%d%c, %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d, s, Rm, n, d);
        return;
    }
    case A64_FSUB: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FSUB %c%d, %c%d, %c%d", s, Rd, s, Rn, s, Rm);
        return;
    }

    // FMUL
    case A64_VFMUL: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFMUL %c%d.%d%c, %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d, s, Rm, n, d);
        return;
    }
    case A64_FMUL: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FMUL %c%d, %c%d, %c%d", s, Rd, s, Rn, s, Rm);
        return;
    }

    // FDIV
    case A64_VFDIV: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFDIV %c%d.%d%c, %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d, s, Rm, n, d);
        return;
    }
    case A64_FDIV: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FDIV %c%d, %c%d, %c%d", s, Rd, s, Rn, s, Rm);
        return;
    }

    // FADDP
    case A64_VFADDP: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFADDP %c%d.%d%c, %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d, s, Rm, n, d);
        return;
    }
    case A64_FADDP: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FADDP %c%d, %c%d, %c%d", s, Rd, s, Rn, s, Rm);
        return;
    }

    // SQRT
    case A64_VSQRT: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VSQRT %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d);
        return;
    }
    case A64_FSQRT: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FSQRT %c%d, %c%d", s, Rd, s, Rn);
        return;
    }
    // FPRINTX
    case A64_VFRINTX: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFRINTX %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d);
        return;
    }
    case A64_FRINTX: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FRINTX %c%d, %c%d", s, Rd, s, Rn);
        return;
    }
    // FRINTI
    case A64_VFRINTI: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFRINTI %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d);
        return;
    }
    case A64_FRINTI: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FRINTI %c%d, %c%d", s, Rd, s, Rn);
        return;
    }
    // FRINTN
    case A64_VFRINTN: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFRINTN %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d);
        return;
    }
    case A64_FRINTN: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FRINTN %c%d, %c%d", s, Rd, s, Rn);
        return;
    }
    // FRINTM
    case A64_VFRINTM: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFRINTM %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d);
        return;
    }
    case A64_FRINTM: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FRINTM %c%d, %c%d", s, Rd, s, Rn);
        return;
    }
    // FRINTP
    case A64_VFRINTP: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFRINTP %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d);
        return;
    }
    case A64_FRINTP: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FRINTP %c%d, %c%d", s, Rd, s, Rn);
        return;
    }
    // FRINTZ
    case A64_VFRINTZ: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFRINTZ %c%d.%d%c, %c%d.%d%c", s, Rd, n, d, s, Rn, n, d);
        return;
    }
    case A64_FRINTZ: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FRINTZ %c%d, %c%d", s, Rd, s, Rn);
        return;
    }

    //CMP
    case A64_FCMP: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        if(opc==1)
            snprintf(buff, buf_size, "FCMP %c%d, #0.0", s, Rn);
        else
            snprintf(buff, buf_size, "FCMP %c%d, %c%d", s, Rn, s, Rm);
        return;
    }
    //FCMEQ
    case A64_FCMEQ: {
        char s = (sf==0)?'S':'D';
        snprintf(buff, buf_size, "FCMEQ %c%d, %c%d, %c%d", s, Rd, s, Rn, s, Rm);
        return;
    }
    //FCMP vector
    case A64_FCMP_2: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        int n = (sf==0)?2:1;
        n *= a.Q?2:1;
        int op = (a.c<<1) | (a.U);
        const char* OP[] = {"EQ", "GE", "??", "GT"};
        snprintf(buff, buf_size, "FCMP%s%s V%d.%d%c, V%d.%d%c, V%d.%d%c", OP[op], a.Q?"Q":"", Rd, n, s, Rn, n, s, Rm, n, s);
        return;
    }
    //FMIN/FMAX
    case A64_FMIN_MAX: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "F%s %c%d, %c%d, %c%d", (option==3)?"MINNM":((option==2)?"MAXNM":((!option)?"MAX":"MIN")), s, Rd, s, Rn, s, Rm);
        return;
    }
    case A64_VFMUL_ACCUMULATE: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        int n = (sf==0)?2:1;
        n *= a.Q?2:1;
        snprintf(buff, buf_size, "F%sNM%s%s V%d.%d%c, V%d.%d%c, V%d.%d%c", option?"MIN":"MAX", a.U?"P":"", a.Q?"Q":"", Rd, n, s, Rn, n, s, Rm, n, s);
        return;
    }
    case A64_VFMIN_MAX: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        int n = (sf==0)?2:1;
        n *= a.Q?2:1;
        snprintf(buff, buf_size, "F%s%s%s V%d.%d%c, V%d.%d%c, V%d.%d%c", option?"MIN":"MAX", a.U?"P":"", a.Q?"Q":"", Rd, n, s, Rn, n, s, Rm, n, s);
        return;
    }
    // FMADD
    case A64_FM: {
        char s = (a.t==0b00)?'S':((a.t==0b01)?'D':'?');
        int n = (a.t==0)?1:2;
        snprintf(buff, buf_size, "FM%s V%d.%d%c, V%d.%d%c, V%d.%d%c, V%d.%d%c", option?"SUB":"ADD", Rd, n, s, Ra, n, s, Rn, n, s, Rm, n, s);
        return;
    }
    // FNMADD
    case A64_FNMUL_ACCUMULATE: {
        char s = (a.t==0b00)?'S':((a.t==0b01)?'D':'?');
        int n = (a.t==0)?1:2;
        snprintf(buff, buf_size, "FNM%s V%d.%d%c, V%d.%d%c, V%d.%d%c, V%d.%d%c", option?"SUB":"ADD", Rd, n, s, Ra, n, s, Rn, n, s, Rm, n, s);
        return;
    }
    // FMLA
    case A64_FML: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        int n = (sf==0)?2:1;
        n *= a.Q?2:1;
        snprintf(buff, buf_size, "FML%s%s V%d.%d%c, V%d.%d%c, V%d.%d%c", option?"S":"A", a.Q?"Q":"", Rd, n, s, Rn, n, s, Rm, n, s);
        return;
    }
    // NEG
    case A64_NEG: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "NEG%s V%d.%s, V%d.%s", a.Q?"Q":"", Rd, Vd, Rn, Vd);
        return;
    }
    // SSHL vector
    case A64_SHL: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "%c%s%sSHL%s V%d.%s, V%d.%s, V%d.%s", a.U?'U':'S', a.r?"R":"", a.S?"Q":"", a.Q?"Q":"", Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }

    // FCVT
    case A64_FCVTA: {
        int type = a.p;
        char s = (type==0)?'S':((type==1)?'D':'?');
        snprintf(buff, buf_size, "FCVTA%c %s, %c%d", a.U?'U':'S', sf?Xt[Rd]:Wt[Rd], s, Rn);
        return;
    }
    case A64_FCVTA_2: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        snprintf(buff, buf_size, "FCVTA%c %c%d, %c%d", a.U?'U':'S', s, Rd, s, Rn);
        return;
    }
    case A64_VFCVTA: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "VFCVTA%c %c%d.%d%c, %c%d.%d%c", a.U?'U':'S', s, Rd, n, d, s, Rn, n, d);
        return;
    }

    case A64_SCVTF: {
        int type = a.p;
        char s = (type==0)?'S':((type==1)?'D':'?');
        snprintf(buff, buf_size, "SCVTF %c%d, %s", s, Rd, sf?Xt[Rn]:Wt[Rn]);
        return;
    }
    case A64_CVTF: {
        char s = a.Q?'V':'D';
        char d = sf?'D':'S';
        int n = (a.Q && !sf)?4:2;
        snprintf(buff, buf_size, "%cCVTF %c%d.%d%c, %c%d.%d%c", a.U?'U':'S', s, Rd, n, d, s, Rn, n, d);
        return;
    }

    case A64_FCVT: {
        snprintf(buff, buf_size, "FCVT D%d, S%d", Rd, Rn);
        return;
    }
    case A64_FCVT_2: {
        snprintf(buff, buf_size, "FCVT S%d, D%d", Rd, Rn);
        return;
    }
    case A64_FCVTL: {
        snprintf(buff, buf_size, "FCVTL%s V%d.2D, V%d.%dS", a.Q?"2":"", Rd, Rn, a.Q?4:2);
        return;
    }
    case A64_FCVTXN: {
        snprintf(buff, buf_size, "FCVTXN%s V%d.%dS, V%d.2D", a.Q?"2":"", Rd, a.Q?4:2, Rn);
        return;
    }
    case A64_FCVT_3: {
        char s = (sf==0)?'S':((sf==1)?'D':'?');
        const char* roundings[] = {"N", "M", "P", "Z"};
        snprintf(buff, buf_size, "FCVT%s%s %c%d, %c%d", roundings[option], a.U?"U":"", s, Rd, s, Rn);
        return;
    }
    case A64_FCVTS: {
        char s = (option==0)?'S':((option==1)?'D':'?');
        const char* roundings[] = {"N", "P", "M", "Z"};
        snprintf(buff, buf_size, "FCVT%sS %s, %c%d", roundings[a.c], sf?Xt[Rd]:Wt[Rd], s, Rn);
        return;
    }
    case A64_VFCVT: {
        const char* Y[] = {"2S", "4S", "??", "2D"};
        const char* Z[] = {"S", "S", "??", "D"};
        const char* Vd = Y[(sf<<1) | a.Q];
        const char* roundings[] = {"N", "M", "P", "Z"};
        snprintf(buff, buf_size, "VFCVT%s%s%s%s V%d.%s, V%d.%s", roundings[option], a.U?"U":"S", a.Q?"Q":"", Z[(sf<<1)|a.Q], Rd, Vd, Rn, Vd);
        return;
    }

    // FMOV
    case A64_FMOV: {
        int type = a.p;
        char s = (type==0)?'S':((type==1)?'D':'?');
        snprintf(buff, buf_size, "FMOV %c%d, %c%d", s, Rd, s, Rn);
        return;
    }
    case A64_FMOV_2: {
        int type = a.p;
        int rmode = a.x;
        int opcd = 6+a.c;
             if(sf==0 && type==0 && rmode==0 && opcd==7) {snprintf(buff, buf_size, "FMOV S%d, %s", Rd, Wt[Rn]);}
        else if(sf==0 && type==0 && rmode==0 && opcd==6) {snprintf(buff, buf_size, "FMOV %s, S%d", Wt[Rn], Rd);}
        else if(sf==1 && type==1 && rmode==0 && opcd==7) {snprintf(buff, buf_size, "FMOV D%d, %s", Rd, Xt[Rn]);}
        else if(sf==1 && type==2 && rmode==1 && opcd==7) {snprintf(buff, buf_size, "FMOV V%d.D[1], %s", Rd, Xt[Rn]);}
        else if(sf==1 && type==1 && rmode==0 && opcd==6) {snprintf(buff, buf_size, "FMOV %s, D%d", Xt[Rd], Rn);}
        else if(sf==1 && type==2 && rmode==1 && opcd==6) {snprintf(buff, buf_size, "FMOV %s, V%d.D[1]", Xt[Rd], Rn);}
        else snprintf(buff, buf_size, "FMOV ????");
        return;
    }

    // TBL / TBX
    case A64_TB: {
        char X = (option)?'X':'L';
        const char* Y = (a.Q)?"16B":"8B";
        if(sf==0)
            snprintf(buff, buf_size, "TB%c V%d.%s, {V%d.16B}, V%d.%s", X, Rd, Y, Rn, Rm, Y);
        else if(sf==1)
            snprintf(buff, buf_size, "TB%c V%d.%s, {V%d.16B, V%d.16B}, V%d.%s", X, Rd, Y, Rn, Rn+1, Rm, Y);
        else if(sf==2)
            snprintf(buff, buf_size, "TB%c V%d.%s, {V%d.16B, V%d.16B, V%d.16B}, V%d.%s", X, Rd, Y, Rn, Rn+1, Rn+2, Rm, Y);
        else
            snprintf(buff, buf_size, "TB%c V%d.%s, {V%d.16B, V%d.16B, V%d.16B, V%d.16B}, V%d.%s", X, Rd, Y, Rn, Rn+1, Rn+2, Rn+3, Rm, Y);
        return;
    }

    // ZIP / UZP
    case A64_ZIPD: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "ZIP%d V%d.%s, V%d.%s, V%d.%s", a.o+1, Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }
    case A64_UZPD: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Vd = Y[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "UZP%d V%d.%s, V%d.%s, V%d.%s", a.o+1, Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }

    // EXT
    case A64_EXT: {
        const char* Y[] = {"8B", "16B"};
        const char* Vd = Y[a.Q];
        snprintf(buff, buf_size, "EXT V%d.%s, V%d.%s, V%d.%s, #%d", Rd, Vd, Rn, Vd, Rm, Vd, imm);
        return;
    }

    // Absolute Difference
    // SABA / SABD / UABA / UABD
    case A64_AB: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "???"};
        const char* Vd = Y[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "%cAB%c V%d.%s, V%d.%s, V%d.%s", a.U?'U':'S', a.c?'A':'D', Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }
    case A64_ABL: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "???"};
        const char* Vd = Y[(sf<<1) | a.Q];
        const char* Z[] = {"8H", "4S", "2D", "?"};
        const char* Va = Z[(sf<<1)];
        snprintf(buff, buf_size, "%cAB%cL%s V%d.%s, V%d.%s, V%d.%s", a.U?'U':'S', a.c?'A':'D', a.Q?"2":"", Rd, Va, Rn, Vd, Rm, Vd);
        return;
    }
    // Add pair / across vector
    case A64_ADLP: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "???"};
        const char* Vd = Y[(sf<<1) | a.Q];
        const char* Z[] = {"4H", "8H", "2S", "4S", "1D", "2D", "??", "???"};
        const char* Va = Z[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "%cAD%cLP V%d.%s, V%d.%s", a.U?'U':'S', a.c?'A':'D', Rd, Va, Rn, Vd);
        return;
    }
    case A64_ADDLV: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "???"};
        const char* Vd = Y[(sf<<1) | a.Q];
        const char* Z[] = {"H", "S", "D", "?"};
        snprintf(buff, buf_size, "%cADDLV V%d.%s, V%d.%s", a.U?'U':'S', Rd, Z[sf], Rn, Vd);
        return;
    }
    // HADD
    case A64_HADD: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "???"};
        const char* Vd = Y[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "%cHADD V%d.%s, V%d.%s, V%d.%s", a.U?'U':'S', Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }
    case A64_RHADD: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "???"};
        const char* Vd = Y[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "%cRHADD V%d.%s, V%d.%s, V%d.%s", a.U?'U':'S', Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }
    //S/URSHR
    case A64_RSHR: {
        int shft = 0;
        int sz = 0;
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        if(imm&0b1000000) {
            sz = 3;
            shft = imm&0b111111;
        } else if(imm&0b100000) {
            sz = 2;
            shft = imm&0b1111;
        } else if(imm&0b10000) {
            sz = 1;
            shft = imm&0b111;
        } else if(imm&0b1000) {
            sz = 0;
            shft = imm&0b111;
        }
        const char* Vd = Y[(sz<<1) | a.Q];
        snprintf(buff, buf_size, "%cRSHR V%d.%s, V%d.%s, #%d", a.U?'U':'S', Rd, Vd, Rn, Vd, shft);
        return;
    }
    //SQ(R)DMULH
    case A64_SQDMULH: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "???"};
        const char* Vd = Y[(sf<<1) | a.Q];
        snprintf(buff, buf_size, "SQ%sDMULH V%d.%s, V%d.%s, V%d.%s", a.U?"R":"", Rd, Vd, Rn, Vd, Rm, Vd);
        return;
    }

    // LD1/ST1 single structure
    case A64_LD1R: {
        int scale = a.c;
        int idx = 0;
        const char* Y[] = {"B", "H", "S", "D"};
        switch(scale) {
            case 3: scale = sf; /* rep = 1; */ idx=(8*(a.Q+1))>>scale; break;
            case 0: idx = (a.Q<<3) | (a.S<<2) | sf; break;
            case 1: idx = (a.Q<<2) | (a.S<<1) | (sf>>1); break;
            case 2: if(!(sf&1))
                        idx = (a.Q<<1) | a.S;
                    else {
                        scale = 3;
                        idx = a.Q;
                    }
                    break;
        }
        if(!option && a.L && scale==3)
            snprintf(buff, buf_size, "LD1R {V%d.%d%s}, [%s]", Rt, idx, Y[scale], XtSp[Rn]);
        else
            snprintf(buff, buf_size, "%s1 {V%d.%s}[%d], [%s]", a.L?"LD":"ST", Rt, Y[scale], idx, XtSp[Rn]);
        return;
    }
    // LDUR/STUR
    case A64_VECTOR_MEM_UNSCALED_OFFSET: {
        const char* Y[] = {"B", "H", "S", "D", "Q"};
        int sz = sf;
        if(sz==0 && a.c)
            sz = 4;
        int offset = signExtend(imm, 9);
        if(!offset)
            snprintf(buff, buf_size, "%sUR %s%d, [%s]", a.L?"LD":"ST", Y[sz], Rt, XtSp[Rn]);
        else
            snprintf(buff, buf_size, "%sUR %s%d, [%s, %s0x%x]", a.L?"LD":"ST", Y[sz], Rt, XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    // LDAPUR/STLUR
    case A64_VECTOR_MEM_INDEXED: {
        const char* Y[] = {"B", "H", "S", "D", "Q"};
        int sz = sf;
        if(sz==0 && a.c)
            sz = 4;
        int offset = signExtend(imm, 9);
        if(!offset)
            snprintf(buff, buf_size, "%sUR %s%d, [%s]", a.L?"LDAP":"STL", Y[sz], Rt, XtSp[Rn]);
        else
            snprintf(buff, buf_size, "%sUR %s%d, [%s, %s0x%x]", a.L?"LDAP":"STL", Y[sz], Rt, XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }
    // LDR/STR vector immediate
    case A64_R: {
        const char* Y[] = {"B", "H", "S", "D", "Q"};
        int sz = sf;
        if(sz==0 && a.c)
            sz = 4;
        int offset = imm<<sz;
        if(!offset)
            snprintf(buff, buf_size, "%sR %s%d, [%s]", a.L?"LD":"ST", Y[sz], Rt, XtSp[Rn]);
        else
            snprintf(buff, buf_size, "%sR %s%d, [%s, %+d]", a.L?"LD":"ST", Y[sz], Rt, XtSp[Rn], imm);
        return;
    }
    // LDP/STP vector
    case A64_P: {
        const char* Y[] = {"S", "D", "Q", "?"};
        int sz = sf;
        int offset = signExtend(imm, 7)<<(2+sz);
        if(!offset)
            snprintf(buff, buf_size, "%sP %s%d, %s%d, [%s]", a.L?"LD":"ST", Y[sz], Rt, Y[sz], Rt2, XtSp[Rn]);
        else
            snprintf(buff, buf_size, "%sP %s%d, %s%d, [%s, %s0x%x]", a.L?"LD":"ST", Y[sz], Rt, Y[sz], Rt2, XtSp[Rn], (offset<0)?"-":"", abs(offset));
        return;
    }

    // (S/U)QXT(U)N
    case A64_SQXTUN: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "?", "??"};
        const char* Vd = Y[(sf<<1) | a.Q];
        const char* Z[] = {"8H", "4S", "2D", "?"};
        const char* Va = Z[sf];
        snprintf(buff, buf_size, "SQXTUN%s V%d.%s, V%d.%s", a.Q?"2":"", Rd, Vd, Rn, Va);
        return;
    }
    case A64_QXTN: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "?", "??"};
        const char* Vd = Y[(sf<<1) | a.Q];
        const char* Z[] = {"8H", "4S", "2D", "?"};
        const char* Va = Z[sf];
        snprintf(buff, buf_size, "%cQXTN%s V%d.%s, V%d.%s", a.U?'U':'S', a.Q?"2":"", Rd, Vd, Rn, Va);
        return;
    }
    case A64_SQXTN: {
        const char Z[] = {'B', 'H', 'S', 'D', '?'};
        snprintf(buff, buf_size, "SQXT%sN %c%d, %c%d", a.U?"U":"", Z[sf], Rd, Z[sf+1], Rn);
        return;
    }

    // (S/U)SSHL(2) / (U/S)XTL(2)
    case A64_XTL: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "?", "??"};
        const char* Z[] = {"8H", "4S", "2D", "?"};
        int sz = 3;
        if((a.h&0b1111)==0b0001) sz=0;
        else if((a.h&0b1110)==0b0010) sz=1;
        else if((a.h&0b1100)==0b0100) sz=2;
        int sh=(((a.h)<<3)|(imm)) - (8<<sz);
        const char* Vd = Y[(sz<<1)|a.Q];
        const char* Va = Z[sz];
        if(!sh)
            snprintf(buff, buf_size, "%cXTL%s V%d.%s, V%d.%s", a.U?'U':'S', a.Q?"2":"", Rd, Va, Rn, Vd);
        else
            snprintf(buff, buf_size, "%cSHLL%s V%d.%s, V%d.%s, #%d", a.U?'U':'S', a.Q?"2":"", Rd, Va, Rn, Vd, sh);
        return;
    }
    case A64_SHL_2: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        int sz = 3;
        if((a.h&0b1111)==0b0001) sz=0;
        else if((a.h&0b1110)==0b0010) sz=1;
        else if((a.h&0b1100)==0b0100) sz=2;
        int sh=(((a.h)<<3)|(imm)) - (8<<sz);
        const char* Vd = Y[(sz<<1)|a.Q];
        snprintf(buff, buf_size, "SHL%s V%d.%s, V%d.%s, #%d", a.Q?"Q":"", Rd, Vd, Rn, Vd, sh);
        return;
    }

    // CNT
    case A64_CNT: {
        const char* Y[] = {"8B", "16B"};
        const char* Vd = Y[a.Q];
        const char* Va = Y[a.Q];
        snprintf(buff, buf_size, "CNT V%d.%s, V%d.%s", Rd, Vd, Rn, Va);
        return;
    }

    // DUP
    case A64_DUP: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        const char* Z[] = {"B", "H", "S", "D"};
        int sz = 3;
        if((imm&0b0001)==0b0001) sz=0;
        else if((imm&0b0011)==0b0010) sz=1;
        else if((imm&0b0111)==0b0100) sz=2;
        int sh=(imm>>sz) - 1;
        const char* Vd = Y[(sz<<1)|a.Q];
        const char* Vn = Z[sz];
        snprintf(buff, buf_size, "DUP V%d.%s, V%d.%s[%d]", Rd, Vd, Rn, Vn, sh);
        return;
    }

    case A64_DUP_2: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        int sz = 3;
        if((imm&0b0001)==0b0001) sz=0;
        else if((imm&0b0011)==0b0010) sz=1;
        else if((imm&0b0111)==0b0100) sz=2;
        const char* Vd = Y[(sz<<1)|a.Q];
        snprintf(buff, buf_size, "DUP V%d.%s, X%d", Rd, Vd, Rn);
        return;
    }

    // AES
    case A64_AES: {
        snprintf(buff, buf_size, "AES%c V%d.16B, V%d.16B", sf?'D':'E', Rd, Rn);
        return;
    }
    case A64_AESMC: {
        snprintf(buff, buf_size, "AES%sMC V%d.16B, V%d.16B", sf?"I":"", Rd, Rn);
        return;
    }
    // PMULL
    case A64_PMULL: {
        const char* Y[] = {"8B", "16B", "??", "??", "??", "??", "1D", "2D"};
        const char* Z[] = {"8H", "??", "??", "1Q"};
        int sz = sf;
        const char* Vn = Y[(sz<<1)|a.Q];
        const char* Vd = Z[sz];
        snprintf(buff, buf_size, "PMULL%s V%d.%s, V%d.%s, V%d.%s", a.Q?"2":"", Rd, Vd, Rn, Vn, Rm, Vn);
        return;
    }
    // [S/U]MULL
    case A64_MULL_2: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "??"};
        const char* Z[] = {"8H", "4S", "2D", "??"};
        int sz = sf;
        const char* Vn = Y[(sz<<1)|a.Q];
        const char* Vd = Z[sz];
        snprintf(buff, buf_size, "%cMULL%s V%d.%s, V%d.%s, V%d.%s", a.U?'U':'S', a.Q?"2":"", Rd, Vd, Rn, Vn, Rm, Vn);
        return;
    }
    //XTN(2)
    case A64_XTN: {
        const char* Y[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "??"};
        const char* Z[] = {"8H", "4S", "2D", "??"};
        int sz = sf;
        const char* Vd = Y[(sz<<1)|a.Q];
        const char* Vn = Z[sz];
        snprintf(buff, buf_size, "XTN%s V%d.%s, V%d.%s", a.Q?"2":"", Rd, Vd, Rn, Vn);
        return;
    }

    // DMB
    case A64_DMB: {
        const char* barrier[] = {
            "???", "???", "???", "???", // 0-3
            "???", "???", "???", "???", // 4-7
            "???", "ISHLD", "ISHST", "ISH", // 8-11
            "???", "LD", "ST", "SY"  // 12-15
        };
        snprintf(buff, buf_size, "DMB %s", barrier[Rn]);
        return;
    }
    // DSB
    case A64_DSB: {
        const char* barrier[] = {
            "???", "???", "???", "???", // 0-3
            "???", "???", "???", "???", // 4-7
            "???", "ISHLD", "ISHST", "ISH", // 8-11
            "???", "LD", "ST", "SY"  // 12-15
        };
        snprintf(buff, buf_size, "DSB %s", barrier[Rn]);
        return;
    }

    // CASxw
    case A64_CAS: {
        snprintf(buff, buf_size, "CAS%s%s %s, %s, [%s]", a.o?"A":"", a.L?"L":"", sf?Xt[Rs]:Wt[Rs], sf?Xt[Rt]:Wt[Rt], XtSp[Rn]);
        return;
    }
    // CAS B/H
    case A64_CAS_2: {
        snprintf(buff, buf_size, "CAS%s%s%s %s, %s, [%s]", a.o?"A":"", a.L?"L":"", sf?"H":"B", Xt[Rs], Xt[Rt], XtSp[Rn]);
        return;
    }
    // CASPxw
    case A64_CASP: {
        snprintf(buff, buf_size, "CASP%s%s %s,%s, %s,%s, [%s]", a.o?"A":"", a.L?"L":"", sf?Xt[Rs]:Wt[Rs], sf?Xt[Rs+1]:Wt[Rs+1], sf?Xt[Rt]:Wt[Rt], sf?Xt[Rt+1]:Wt[Rt+1], XtSp[Rn]);
        return;
    }
    // SWPxw
    case A64_SWP: {
        snprintf(buff, buf_size, "SWP%s%s %s, %s, [%s]", a.A?"A":"", a.R?"L":"", sf?Xt[Rs]:Wt[Rs], sf?Xt[Rt]:Wt[Rt], XtSp[Rn]);
        return;
    }
    // SWP B/H
    case A64_SWP_2: {
        snprintf(buff, buf_size, "SWP%s%s%s %s, %s, [%s]", a.A?"A":"", a.R?"L":"", sf?"H":"B", Xt[Rs], Xt[Rt], XtSp[Rn]);
        return;
    }
    // LDXXXxw
    case A64_LSE_RMW: {
        const char* ops[] = { "ADD", "CLR", "EOR", "SET", "SMAX, SMIN", "UMAX", "UMIN" };
        if((Rt == 0b11111) && !a.A) {
            snprintf(buff, buf_size, "ST%s%s %s, [%s]", ops[a.o], a.R?"L":"", sf?Xt[Rs]:Wt[Rs], XtSp[Rn]);
        } else {
            snprintf(buff, buf_size, "LD%s%s%s %s, %s, [%s]", ops[a.o], a.A?"A":"", a.R?"L":"", sf?Xt[Rs]:Wt[Rs], sf?Xt[Rt]:Wt[Rt], XtSp[Rn]);
        }
        return;
    }
    // LDXXX B/H
    case A64_LSE_RMW_NARROW: {
        const char* ops[] = { "ADD", "CLR", "EOR", "SET", "SMAX, SMIN", "UMAX", "UMIN" };
        if((Rt == 0b11111) && !a.A) {
            snprintf(buff, buf_size, "ST%s%s%s %s, [%s]", ops[a.o], a.R?"L":"", sf?"H":"B", Xt[Rs], XtSp[Rn]);
        } else {
            snprintf(buff, buf_size, "LD%s%s%s%s %s, %s, [%s]", ops[a.o], a.A?"A":"", a.R?"L":"", sf?"H":"B", Xt[Rs], Xt[Rt], XtSp[Rn]);
        }
        return;
    }
    // AXFLAG
    case A64_AXFLAG: {
        snprintf(buff, buf_size, "AXFLAG");
        return;
    }
    // XAFLAG
    case A64_XAFLAG: {
        snprintf(buff, buf_size, "XAFLAG");
        return;
    }
    // CFINV
    case A64_CFINV: {
        snprintf(buff, buf_size, "CFINV");
        return;
    }
    // RMIF
    case A64_RMIF: {
        snprintf(buff, buf_size, "RMIF %s, #%d, #0x%x", Xt[Rn], imm, opc);
        return;
    }
    // SETF
    case A64_SETFD: {
        snprintf(buff, buf_size, "SETF%d %s", 8<<sf, Xt[Rn]);
        return;
    }
    // REV64 / REV32
    case A64_REV_VECTOR: {
        const char* T[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "??"};
        int sz = sf;
        const char* Vn = T[(sz<<1)|a.Q];
        const char* Vd = T[(sz<<1)|a.Q];
        snprintf(buff, buf_size, "REV%d V%d.%s, V%d.%s", a.U ? 32 : 64, Rd, Vd, Rn, Vn);
        return;
    }
    //TRNx
    case A64_TRND: {
        const char* T[] = {"8B", "16B", "4H", "8H", "2S", "4S", "??", "2D"};
        int sz = sf;
        const char* Vn = T[(sz<<1)|a.Q];
        const char* Vm = T[(sz<<1)|a.Q];
        const char* Vd = T[(sz<<1)|a.Q];
        snprintf(buff, buf_size, "TRN%d V%d.%s, V%d.%s, V%d.%s", a.o+1, Rd, Vd, Rn, Vn, Rm, Vm);
        return;
    }
    // SHA1 instructions
    case A64_SHA1H: {
        snprintf(buff, buf_size, "SHA1H S%d, S%d", Rd, Rn);
        return;
    }
    case A64_SHA1SU1: {
        snprintf(buff, buf_size, "SHA1SU1 V%d.4S, V%d.4S", Rd, Rn);
        return;
    }
    case A64_SHA1C: {
        snprintf(buff, buf_size, "SHA1C Q%d, S%d, V%d.4S", Rd, Rn, Rm);
        return;
    }
    case A64_SHA1M: {
        snprintf(buff, buf_size, "SHA1M Q%d, S%d, V%d.4S", Rd, Rn, Rm);
        return;
    }
    case A64_SHA1P: {
        snprintf(buff, buf_size, "SHA1P Q%d, S%d, V%d.4S", Rd, Rn, Rm);
        return;
    }
    // SHA256 instructions
    case A64_SHA256SU0: {
        snprintf(buff, buf_size, "SHA256SU0 V%d.4S, V%d.4S", Rd, Rn);
        return;
    }
    case A64_SHA256SU1: {
        snprintf(buff, buf_size, "SHA256SU1 V%d.4S, V%d.4S, V%d.4S", Rd, Rn, Rm);
        return;
    }
    case A64_SHA256H: {
        snprintf(buff, buf_size, "SHA256H Q%d, Q%d, V%d.4S", Rd, Rn, Rm);
        return;
    }
    case A64_SHA256H2: {
        snprintf(buff, buf_size, "SHA256H2 Q%d, Q%d, V%d.4S", Rd, Rn, Rm);
        return;
    }
    // UDF
    case A64_UDF: {
        snprintf(buff, buf_size, "UDF 0x%x", a.i);
        return;
    }

    default:
        snprintf(buff, buf_size, "%08X ???", __builtin_bswap32(insn->encoding));
        return;
    }
    #undef Rn
    #undef Rt
    #undef Rt2
    #undef Rm
    #undef Rd
    #undef Ra
    #undef Rs
    #undef sf
    #undef imm
    #undef option
    #undef shift
    #undef hw
    #undef cond
    #undef immr
    #undef imms
    #undef opc
}

const char* arm64_print(uint32_t opcode, uintptr_t addr)
{
    static char buff[200];
    arm64_insn_t insn;
    arm64_disasm_one(opcode, &insn);
    arm64_insn_to_str(&insn, addr, buff, sizeof(buff));
    return buff;
}
