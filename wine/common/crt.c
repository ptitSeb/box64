// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <fenv.h>
#include <limits.h>
#include <stdint.h>
#include <windows.h>
#include <ntstatus.h>
#include <winternl.h>

#include "os.h"

int __mingw_sprintf(char* buffer, const char* format, ...)
{
    va_list args;
    int ret;

    va_start(args, format);
    ret = vsprintf(buffer, format, args);
    va_end(args);

    return ret;
}

int __isnanf(float x)
{
    union { float x; unsigned int i; } u = { x };
    return (u.i & 0x7fffffff) > 0x7f800000;
}

int __isnan(double x)
{
    union { double x; unsigned __int64 i; } u = { x };
    return (u.i & ~0ull >> 1) > 0x7ffull << 52;
}

double math_error(int type, const char *name, double arg1, double arg2, double retval)
{
    return retval;
}

int __fpclassify(double x)
{
	union {double f; uint64_t i;} u = {x};
	int e = u.i>>52 & 0x7ff;
	if (!e) return u.i<<1 ? FP_SUBNORMAL : FP_ZERO;
	if (e==0x7ff) return u.i<<12 ? FP_NAN : FP_INFINITE;
	return FP_NORMAL;
}

int __fpclassifyf(float x)
{
	union {float f; uint32_t i;} u = {x};
	int e = u.i>>23 & 0xff;
	if (!e) return u.i<<1 ? FP_SUBNORMAL : FP_ZERO;
	if (e==0xff) return u.i<<9 ? FP_NAN : FP_INFINITE;
	return FP_NORMAL;
}

int fegetround (void)
{
#if defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
    uint64_t fpcr;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
    switch ((fpcr >> 22) & 3u) {
        case 0: return FE_TONEAREST;
        case 1: return FE_UPWARD;
        case 2: return FE_DOWNWARD;
        case 3: return FE_TOWARDZERO;
    }
#endif
    return FE_TONEAREST;
}

int fesetround (int __rounding_direction)
{
#if defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
    uint64_t rmode;
    switch (__rounding_direction) {
        case FE_TONEAREST:  rmode = 0; break;
        case FE_UPWARD:     rmode = 1; break;
        case FE_DOWNWARD:   rmode = 2; break;
        case FE_TOWARDZERO: rmode = 3; break;
        default:            return -1;
    }
    uint64_t fpcr;
    __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
    uint64_t next = (fpcr & ~(3ULL << 22)) | (rmode << 22);
    if (next != fpcr)
        __asm__ __volatile__("msr fpcr, %0" :: "r"(next));
    return 0;
#else
    (void)__rounding_direction;
    return 0;
#endif
}

div_t __cdecl div(int num, int denom)
{
    div_t ret;

    ret.quot = num / denom;
    ret.rem = num % denom;
    return ret;
}

ldiv_t __cdecl ldiv(long num, long denom)
{
    ldiv_t ret;

    ret.quot = num / denom;
    ret.rem = num % denom;
    return ret;
}

lldiv_t __cdecl lldiv(long long num, long long denom)
{
    lldiv_t ret;

    ret.quot = num / denom;
    ret.rem = num % denom;
    return ret;
}

void _assert (const char *_Message, const char *_File, unsigned _Line)
{
    // NYI
}

char* strerror(int e)
{
    return "error";
}

int snprintf(char* restrict s, size_t n, const char* restrict fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = _vsnprintf(s, n, fmt, args);
    va_end(args);
    return result;
}

char* strdup(const char* s)
{
    char* buf = (char*)RtlAllocateHeap(GetProcessHeap(), 0, strlen(s) + 1);
    if (buf) strcpy(buf, s);
    return buf;
}

long long strtoll(const char* restrict str, char** restrict str_end, int base)
{
    if (!str) {
        if (str_end) *str_end = NULL;
        return 0;
    }
    const char* p = str;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v')
        p++;

    int neg = 0;
    if (*p == '-') {
        neg = 1;
        p++;
    } else if (*p == '+') {
        p++;
    }

    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        const char* h = p + 2;
        int c = (unsigned char)*h;
        int d = (c >= '0' && c <= '9') ? (c - '0')
              : (c >= 'a' && c <= 'f') ? (c - 'a' + 10)
              : (c >= 'A' && c <= 'F') ? (c - 'A' + 10) : -1;
        if (d >= 0) {
            base = 16;
            p = h;
        } else if (base == 0) {
            base = 10;
        }
    } else if (base == 0) {
        base = (*p == '0') ? 8 : 10;
    }

    if (base < 2 || base > 36) {
        if (str_end) *str_end = (char*)str;
        return 0;
    }

    uint64_t cutoff = neg ? ((uint64_t)LLONG_MAX + 1ULL) : (uint64_t)LLONG_MAX;
    uint64_t cutlim = cutoff % (uint64_t)base;
    cutoff /= (uint64_t)base;

    uint64_t acc = 0;
    int any = 0;
    int ovf = 0;
    for (; *p; ++p) {
        int c = (unsigned char)*p;
        int d = (c >= '0' && c <= '9') ? (c - '0')
              : (c >= 'a' && c <= 'z') ? (c - 'a' + 10)
              : (c >= 'A' && c <= 'Z') ? (c - 'A' + 10) : -1;
        if (d < 0 || d >= base)
            break;
        any = 1;
        if (ovf || acc > cutoff || (acc == cutoff && (uint64_t)d > cutlim)) {
            ovf = 1;
        } else {
            acc = acc * (uint64_t)base + (uint64_t)d;
        }
    }

    if (str_end)
        *str_end = (char*)(any ? p : str);
    if (!any)
        return 0;
    if (ovf)
        return neg ? LLONG_MIN : LLONG_MAX;
    return neg ? (long long)(0ULL - acc) : (long long)acc;
}

unsigned long long strtoull(const char* restrict str, char** restrict str_end, int base)
{
    if (!str) {
        if (str_end) *str_end = NULL;
        return 0;
    }
    const char* p = str;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v')
        p++;

    int neg = 0;
    if (*p == '-') {
        neg = 1;
        p++;
    } else if (*p == '+') {
        p++;
    }

    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        const char* h = p + 2;
        int c = (unsigned char)*h;
        int d = (c >= '0' && c <= '9') ? (c - '0')
              : (c >= 'a' && c <= 'f') ? (c - 'a' + 10)
              : (c >= 'A' && c <= 'F') ? (c - 'A' + 10) : -1;
        if (d >= 0) {
            base = 16;
            p = h;
        } else if (base == 0) {
            base = 10;
        }
    } else if (base == 0) {
        base = (*p == '0') ? 8 : 10;
    }

    if (base < 2 || base > 36) {
        if (str_end) *str_end = (char*)str;
        return 0;
    }

    uint64_t cutoff = ULLONG_MAX;
    uint64_t cutlim = cutoff % (uint64_t)base;
    cutoff /= (uint64_t)base;

    uint64_t acc = 0;
    int any = 0;
    int ovf = 0;
    for (; *p; ++p) {
        int c = (unsigned char)*p;
        int d = (c >= '0' && c <= '9') ? (c - '0')
              : (c >= 'a' && c <= 'z') ? (c - 'a' + 10)
              : (c >= 'A' && c <= 'Z') ? (c - 'A' + 10) : -1;
        if (d < 0 || d >= base)
            break;
        any = 1;
        if (ovf || acc > cutoff || (acc == cutoff && (uint64_t)d > cutlim)) {
            ovf = 1;
        } else {
            acc = acc * (uint64_t)base + (uint64_t)d;
        }
    }

    if (str_end)
        *str_end = (char*)(any ? p : str);
    if (!any)
        return 0;
    if (ovf)
        return ULLONG_MAX;
    return neg ? (0ULL - acc) : acc;
}

long long atoll(const char* str)
{
    return strtoll(str, NULL, 10);
}

int strcasecmp(const char *s1, const char *s2)
{
    while (*s1 && *s2) {
        int diff = tolower(*s1) - tolower(*s2);
        if (diff) return diff;
        s1++;
        s2++;
    }
    return tolower(*s1) - tolower(*s2);
}

BOXFILE* box_fopen(const char* filename, const char* mode)
{
    DWORD dwDesiredAccess = 0;
    DWORD dwCreationDisposition = 0;

    if (strcmp(mode, "r") == 0) {
        dwDesiredAccess = GENERIC_READ;
        dwCreationDisposition = OPEN_EXISTING;
    } else if (strcmp(mode, "w") == 0) {
        dwDesiredAccess = GENERIC_WRITE;
        dwCreationDisposition = CREATE_ALWAYS;
    } else if (strcmp(mode, "a") == 0) {
        dwDesiredAccess = FILE_APPEND_DATA;
        dwCreationDisposition = OPEN_ALWAYS;
    } else {
        return NULL;
    }

    HANDLE hFile = CreateFileA(
        filename,
        dwDesiredAccess,
        FILE_SHARE_READ,
        NULL,
        dwCreationDisposition,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
        NULL);

    if (hFile == INVALID_HANDLE_VALUE) return NULL;

    BOXFILE* file = (BOXFILE*)WinMalloc(sizeof(BOXFILE));
    if (!file) {
        CloseHandle(hFile);
        return NULL;
    }

    file->hFile = hFile;
    file->buf_pos = 0;
    file->buf_size = 0;
    file->eof = 0;

    return file;
}

char* box_fgets(char* str, int num, BOXFILE* stream)
{
    if (stream == NULL || str == NULL || num <= 0 || stream->eof) return NULL;

    int i = 0;
    while (i < num - 1) {
        if (stream->buf_pos >= stream->buf_size) {
            DWORD bytesRead;
            if (!ReadFile(stream->hFile, stream->buffer, BOXFILE_BUFSIZE, &bytesRead, NULL) || bytesRead == 0) {
                stream->eof = 1;
                break;
            }
            stream->buf_size = bytesRead;
            stream->buf_pos = 0;
        }

        char c = stream->buffer[stream->buf_pos++];
        str[i++] = c;

        if (c == '\n')
            break;
    }

    if (i == 0) return NULL;

    str[i] = '\0';
    return str;
}

int box_fclose(BOXFILE* stream)
{
    if (stream == NULL) return EOF;
    BOOL closed = CloseHandle(stream->hFile);
    WinFree(stream);
    return closed ? 0 : EOF;
}
