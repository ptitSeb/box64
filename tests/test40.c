// SPDX-License-Identifier: MIT
// Build with: gcc -O2 -Wall -Wextra -no-pie test40.c -o test40
#include <stdint.h>
#include <stdio.h>
#include <math.h>

int main(void)
{
    const struct { double input; uint64_t expected; unsigned invalid; } cases[] = {
        {0x1p63, UINT64_C(0x8000000000000000), 1},
        {-0x1p63, UINT64_C(0x8000000000000000), 0},
        {0x1.fffffffffffffp62, UINT64_C(0x7ffffffffffffc00), 0},
        {-0x1.0000000000001p63, UINT64_C(0x8000000000000000), 1},
        {INFINITY, UINT64_C(0x8000000000000000), 1},
        {-INFINITY, UINT64_C(0x8000000000000000), 1},
        {NAN, UINT64_C(0x8000000000000000), 1},
        {0.0, 0, 0},
        {1.75, 1, 0},
        {-1.75, UINT64_MAX, 0},
    };
    unsigned failures = 0;
    uint16_t saved, cw;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    for (unsigned mode = 0; mode < 4; ++mode) {
        cw = (saved & ~0x0c00u) | (mode << 10) | 0x3f;
        __asm__ volatile("fldcw %0" : : "m"(cw));
        for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i) {
            uint64_t result;
            uint16_t sw;
            __asm__ volatile("fnclex\n\tfldl %2\n\tfisttpll %0\n\tfnstsw %1"
                : "=m"(result), "=m"(sw) : "m"(cases[i].input) : "st");
            printf("mode=%u case=%u result=%016llx IE=%u\n",
                mode, i, (unsigned long long)result, sw & 1u);
            if (result != cases[i].expected || (sw & 1u) != cases[i].invalid) {
                fprintf(stderr, "FISTTP failed: mode=%u case=%u result=%016llx IE=%u\n",
                    mode, i, (unsigned long long)result, sw & 1u);
                ++failures;
            }
        }
    }
    __asm__ volatile("fnclex\n\tfldcw %0" : : "m"(saved));
    printf("FISTTP m64: %u failures / 40 cases\n", failures);
    return failures != 0;
}
