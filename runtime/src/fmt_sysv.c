/*
 * fmt_sysv.c - Clean System V AMD64 variadic / va_list printf & scanf formatter.
 *
 * Works identically on Linux x86-64 host and Android ARM64 because guest code
 * always constructs x86-64 SysV va_list structs:
 *   struct { uint32_t gp_offset; uint32_t fp_offset; void *overflow_arg_area; void *reg_save_area; };
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "ol.h"
#include <ctype.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

typedef struct {
    uint32_t gp_offset;
    uint32_t fp_offset;
    uint8_t *overflow_arg_area;
    uint8_t *reg_save_area;
} sysv_valist_t;

typedef struct {
    int is_va;
    sysv_valist_t va;      /* copy so we advance cleanly */
    const SeCpu *cpu;
    int gp_idx;
    int fp_idx;
} arg_cursor_t;

static void cursor_from_cpu(arg_cursor_t *cur, const SeCpu *c, int first_gp, int first_fp)
{
    memset(cur, 0, sizeof *cur);
    cur->is_va = 0;
    cur->cpu = c;
    cur->gp_idx = first_gp;
    cur->fp_idx = first_fp;
}

static void cursor_from_va(arg_cursor_t *cur, const void *va_ptr)
{
    memset(cur, 0, sizeof *cur);
    cur->is_va = 1;
    if (va_ptr) memcpy(&cur->va, va_ptr, sizeof cur->va);
}

static uint64_t next_gp(arg_cursor_t *cur)
{
    if (!cur->is_va) return ol_arg(cur->cpu, cur->gp_idx++);
    uint64_t v = 0;
    if (cur->va.gp_offset <= 40 && cur->va.reg_save_area) {
        memcpy(&v, cur->va.reg_save_area + cur->va.gp_offset, 8);
        cur->va.gp_offset += 8;
    } else if (cur->va.overflow_arg_area) {
        memcpy(&v, cur->va.overflow_arg_area, 8);
        cur->va.overflow_arg_area += 8;
    }
    return v;
}

static double next_fp(arg_cursor_t *cur)
{
    if (!cur->is_va) return ol_argd(cur->cpu, cur->fp_idx++);
    double v = 0.0;
    if (cur->va.fp_offset <= 160 && cur->va.reg_save_area) {
        memcpy(&v, cur->va.reg_save_area + cur->va.fp_offset, 8);
        cur->va.fp_offset += 16;
    } else if (cur->va.overflow_arg_area) {
        memcpy(&v, cur->va.overflow_arg_area, 8);
        cur->va.overflow_arg_area += 8;
    }
    return v;
}

/* Format a single narrow printf specification into out[0..cap) */
int ol_sysv_vsnprintf(char *out, size_t cap, const char *fmt, arg_cursor_t *cur)
{
    size_t pos = 0;
    if (!fmt) fmt = "";
    const char *p = fmt;

    while (*p) {
        if (*p != '%') {
            if (pos + 1 < cap) out[pos] = *p;
            pos++;
            p++;
            continue;
        }
        const char *spec_start = p++;
        if (*p == '%') {
            if (pos + 1 < cap) out[pos] = '%';
            pos++;
            p++;
            continue;
        }

        /* Rebuild normalized spec string (resolving '*' width/precision) */
        char spec[64];
        size_t sl = 0;
        spec[sl++] = '%';

        /* Flags */
        while (*p && strchr("-+ #0'", *p)) {
            if (sl < 50) spec[sl++] = *p;
            p++;
        }
        /* Width */
        if (*p == '*') {
            int w = (int)next_gp(cur);
            sl += (size_t)snprintf(spec + sl, sizeof(spec) - sl, "%d", w);
            p++;
        } else {
            while (isdigit((unsigned char)*p)) { if (sl < 50) spec[sl++] = *p; p++; }
        }
        /* Precision */
        if (*p == '.') {
            if (sl < 50) spec[sl++] = *p;
            p++;
            if (*p == '*') {
                int pr = (int)next_gp(cur);
                sl += (size_t)snprintf(spec + sl, sizeof(spec) - sl, "%d", pr);
                p++;
            } else {
                while (isdigit((unsigned char)*p)) { if (sl < 50) spec[sl++] = *p; p++; }
            }
        }
        /* Length modifier */
        int len_mod = 0; /* 0=none, 1=hh, 2=h, 3=l, 4=ll, 5=z/t/j */
        if (*p == 'h') {
            p++;
            if (*p == 'h') { len_mod = 1; p++; } else len_mod = 2;
        } else if (*p == 'l') {
            p++;
            if (*p == 'l') { len_mod = 4; p++; } else len_mod = 3;
        } else if (*p == 'z' || *p == 't' || *p == 'j') {
            len_mod = 5; p++;
        } else if (*p == 'L') {
            len_mod = 6; p++;
        }

        char conv = *p ? *p++ : 0;
        if (!conv) break;

        char tmp[1024];
        char *heap_tmp = NULL;
        const char *piece = tmp;
        int n = 0;

        switch (conv) {
        case 'd': case 'i': {
            int64_t v = (len_mod >= 3) ? (int64_t)next_gp(cur) : (int64_t)(int32_t)next_gp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "ll%c", conv);
            n = snprintf(tmp, sizeof tmp, spec, (long long)v);
            break;
        }
        case 'u': case 'x': case 'X': case 'o': {
            uint64_t v = (len_mod >= 3) ? next_gp(cur) : (uint64_t)(uint32_t)next_gp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "ll%c", conv);
            n = snprintf(tmp, sizeof tmp, spec, (unsigned long long)v);
            break;
        }
        case 'p': {
            void *v = (void *)(uintptr_t)next_gp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "p");
            n = snprintf(tmp, sizeof tmp, spec, v);
            break;
        }
        case 'c': {
            int v = (int)next_gp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "c");
            n = snprintf(tmp, sizeof tmp, spec, v);
            break;
        }
        case 's': {
            if (len_mod == 3) {
                const wchar_t *ws = (const wchar_t *)(uintptr_t)next_gp(cur);
                if (!ws) ws = L"(null)";
                size_t wl = wcslen(ws);
                size_t bcap = wl * 4 + 16;
                heap_tmp = malloc(bcap);
                size_t k = 0;
                for (size_t i = 0; i < wl && k + 4 < bcap; i++) {
                    uint32_t ch = (uint32_t)ws[i];
                    if (ch < 0x80) heap_tmp[k++] = (char)ch;
                    else if (ch < 0x800) { heap_tmp[k++] = (char)(0xC0 | (ch >> 6)); heap_tmp[k++] = (char)(0x80 | (ch & 0x3F)); }
                    else { heap_tmp[k++] = '?'; }
                }
                heap_tmp[k] = 0;
                piece = heap_tmp;
                n = (int)k;
            } else {
                const char *s = (const char *)(uintptr_t)next_gp(cur);
                if (!s) s = "(null)";
                snprintf(spec + sl, sizeof(spec) - sl, "s");
                n = snprintf(NULL, 0, spec, s);
                if (n >= (int)sizeof(tmp)) {
                    heap_tmp = malloc((size_t)n + 1);
                    snprintf(heap_tmp, (size_t)n + 1, spec, s);
                    piece = heap_tmp;
                } else {
                    snprintf(tmp, sizeof tmp, spec, s);
                }
            }
            break;
        }
        case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'a': case 'A': {
            double v = next_fp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "%c", conv);
            n = snprintf(tmp, sizeof tmp, spec, v);
            break;
        }
        case 'n': {
            int *np = (int *)(uintptr_t)next_gp(cur);
            if (np) *np = (int)pos;
            n = 0;
            break;
        }
        default: {
            size_t raw = (size_t)(p - spec_start);
            if (raw >= sizeof tmp) raw = sizeof(tmp) - 1;
            memcpy(tmp, spec_start, raw);
            tmp[raw] = 0;
            n = (int)raw;
            break;
        }
        }

        if (n > 0) {
            if (pos + 1 < cap) {
                size_t avail = cap - 1 - pos;
                size_t copy = (size_t)n < avail ? (size_t)n : avail;
                memcpy(out + pos, piece, copy);
            }
            pos += (size_t)n;
        }
        free(heap_tmp);
    }

    if (cap > 0) out[pos < cap ? pos : cap - 1] = '\0';
    return (int)pos;
}

/* Wide vswprintf (Linux wchar_t = 32-bit UTF-32; UE3 uses %ls / %s / %d / %f heavily!) */
int ol_sysv_vswprintf(wchar_t *out, size_t cap, const wchar_t *wfmt, arg_cursor_t *cur)
{
    if (!wfmt) wfmt = L"";
    size_t pos = 0;
    const wchar_t *p = wfmt;

    while (*p) {
        if (*p != L'%') {
            if (pos + 1 < cap) out[pos] = *p;
            pos++;
            p++;
            continue;
        }
        p++;
        if (*p == L'%') {
            if (pos + 1 < cap) out[pos] = L'%';
            pos++;
            p++;
            continue;
        }

        char spec[64];
        size_t sl = 0;
        spec[sl++] = '%';
        while (*p && (*p == L'-' || *p == L'+' || *p == L' ' || *p == L'#' || *p == L'0')) {
            if (sl < 50) spec[sl++] = (char)*p;
            p++;
        }
        int width = 0, has_width = 0, left_align = 0;
        for (size_t i = 1; i < sl; i++) if (spec[i] == '-') left_align = 1;
        if (*p == L'*') {
            width = (int)next_gp(cur);
            has_width = 1;
            sl += (size_t)snprintf(spec + sl, sizeof(spec) - sl, "%d", width);
            p++;
        } else {
            while (*p >= L'0' && *p <= L'9') {
                has_width = 1;
                width = width * 10 + (int)(*p - L'0');
                if (sl < 50) spec[sl++] = (char)*p;
                p++;
            }
        }
        int prec = -1;
        if (*p == L'.') {
            if (sl < 50) spec[sl++] = '.';
            p++;
            if (*p == L'*') {
                prec = (int)next_gp(cur);
                sl += (size_t)snprintf(spec + sl, sizeof(spec) - sl, "%d", prec);
                p++;
            } else {
                prec = 0;
                while (*p >= L'0' && *p <= L'9') {
                    prec = prec * 10 + (int)(*p - L'0');
                    if (sl < 50) spec[sl++] = (char)*p;
                    p++;
                }
            }
        }
        int len_mod = 0;
        if (*p == L'h') { p++; if (*p == L'h') { len_mod = 1; p++; } else len_mod = 2; }
        else if (*p == L'l') { p++; if (*p == L'l') { len_mod = 4; p++; } else len_mod = 3; }
        else if (*p == L'z' || *p == L't' || *p == L'j') { len_mod = 5; p++; }

        wchar_t conv = *p ? *p++ : 0;
        if (!conv) break;

        if (conv == L'S' || (conv == L's' && len_mod == 3)) {
            const wchar_t *ws = (const wchar_t *)(uintptr_t)next_gp(cur);
            if (!ws) ws = L"(null)";
            size_t wl = wcslen(ws);
            if (prec >= 0 && (size_t)prec < wl) wl = (size_t)prec;
            size_t pad = (has_width && (size_t)width > wl) ? ((size_t)width - wl) : 0;
            if (!left_align) for (size_t i = 0; i < pad; i++) { if (pos + 1 < cap) out[pos] = L' '; pos++; }
            for (size_t i = 0; i < wl; i++) { if (pos + 1 < cap) out[pos] = ws[i]; pos++; }
            if (left_align)  for (size_t i = 0; i < pad; i++) { if (pos + 1 < cap) out[pos] = L' '; pos++; }
            continue;
        }
        if (conv == L'C' || (conv == L'c' && len_mod == 3)) {
            wchar_t wc = (wchar_t)next_gp(cur);
            if (pos + 1 < cap) out[pos] = wc;
            pos++;
            continue;
        }

        char tmp[1024];
        char *heap_tmp = NULL;
        const char *piece = tmp;
        int n = 0;
        switch (conv) {
        case L'd': case L'i': {
            int64_t v = (len_mod >= 3) ? (int64_t)next_gp(cur) : (int64_t)(int32_t)next_gp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "ll%c", (char)conv);
            n = snprintf(tmp, sizeof tmp, spec, (long long)v);
            break;
        }
        case L'u': case L'x': case L'X': case L'o': {
            uint64_t v = (len_mod >= 3) ? next_gp(cur) : (uint64_t)(uint32_t)next_gp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "ll%c", (char)conv);
            n = snprintf(tmp, sizeof tmp, spec, (unsigned long long)v);
            break;
        }
        case L'p': {
            void *v = (void *)(uintptr_t)next_gp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "p");
            n = snprintf(tmp, sizeof tmp, spec, v);
            break;
        }
        case L'c': {
            int v = (int)next_gp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "c");
            n = snprintf(tmp, sizeof tmp, spec, v);
            break;
        }
        case L's': {
            const char *s = (const char *)(uintptr_t)next_gp(cur);
            if (!s) s = "(null)";
            snprintf(spec + sl, sizeof(spec) - sl, "s");
            n = snprintf(NULL, 0, spec, s);
            if (n >= (int)sizeof(tmp)) {
                heap_tmp = malloc((size_t)n + 1);
                snprintf(heap_tmp, (size_t)n + 1, spec, s);
                piece = heap_tmp;
            } else {
                snprintf(tmp, sizeof tmp, spec, s);
            }
            break;
        }
        case L'f': case L'F': case L'e': case L'E': case L'g': case L'G': {
            double v = next_fp(cur);
            snprintf(spec + sl, sizeof(spec) - sl, "%c", (char)conv);
            n = snprintf(tmp, sizeof tmp, spec, v);
            break;
        }
        default:
            tmp[0] = (char)conv; tmp[1] = 0; n = 1;
            break;
        }
        for (int i = 0; i < n; i++) {
            if (pos + 1 < cap) out[pos] = (wchar_t)(unsigned char)piece[i];
            pos++;
        }
        free(heap_tmp);
    }

    if (cap > 0) out[pos < cap ? pos : cap - 1] = L'\0';
    return (pos < cap) ? (int)pos : -1;
}

/* Public stub entrypoints called by libc_bridge.c */
void ol_imp_printf(SeCpu *c)
{
    arg_cursor_t cur; cursor_from_cpu(&cur, c, 1, 0);
    char buf[4096];
    int n = ol_sysv_vsnprintf(buf, sizeof buf, AS(0), &cur);
    if (n > 0) fwrite(buf, 1, (size_t)(n < (int)sizeof(buf) ? n : (int)sizeof(buf) - 1), stdout);
    RET(n);
}

void ol_imp_printf_chk(SeCpu *c)
{
    /* __printf_chk(int flag, const char *fmt, ...) */
    arg_cursor_t cur; cursor_from_cpu(&cur, c, 2, 0);
    char buf[4096];
    int n = ol_sysv_vsnprintf(buf, sizeof buf, AS(1), &cur);
    if (n > 0) fwrite(buf, 1, (size_t)(n < (int)sizeof(buf) ? n : (int)sizeof(buf) - 1), stdout);
    RET(n);
}

void ol_imp_fprintf(SeCpu *c)
{
    FILE *f = (FILE *)AP(0);
    arg_cursor_t cur; cursor_from_cpu(&cur, c, 2, 0);
    char buf[4096];
    int n = ol_sysv_vsnprintf(buf, sizeof buf, AS(1), &cur);
    if (f && n > 0) fwrite(buf, 1, (size_t)(n < (int)sizeof(buf) ? n : (int)sizeof(buf) - 1), f);
    RET(n);
}

void ol_imp_sprintf(SeCpu *c)
{
    arg_cursor_t cur; cursor_from_cpu(&cur, c, 2, 0);
    int n = ol_sysv_vsnprintf((char *)AP(0), 1u << 20, AS(1), &cur);
    RET(n);
}

void ol_imp_snprintf(SeCpu *c)
{
    arg_cursor_t cur; cursor_from_cpu(&cur, c, 3, 0);
    int n = ol_sysv_vsnprintf((char *)AP(0), (size_t)A(1), AS(2), &cur);
    RET(n);
}

void ol_imp_vsprintf(SeCpu *c)
{
    arg_cursor_t cur; cursor_from_va(&cur, AP(2));
    int n = ol_sysv_vsnprintf((char *)AP(0), 1u << 20, AS(1), &cur);
    RET(n);
}

void ol_imp_vsnprintf(SeCpu *c)
{
    arg_cursor_t cur; cursor_from_va(&cur, AP(3));
    int n = ol_sysv_vsnprintf((char *)AP(0), (size_t)A(1), AS(2), &cur);
    RET(n);
}

void ol_imp_vswprintf(SeCpu *c)
{
    arg_cursor_t cur; cursor_from_va(&cur, AP(3));
    int n = ol_sysv_vswprintf((wchar_t *)AP(0), (size_t)A(1), (const wchar_t *)AP(2), &cur);
    RET(n);
}

/* sscanf / swscanf forwarding (up to 12 pointer args) */
void ol_imp_sscanf(SeCpu *c)
{
    const char *s = AS(0), *fmt = AS(1);
    void *p[12];
    for (int i = 0; i < 12; i++) p[i] = AP(2 + i);
    int r = sscanf(s ? s : "", fmt ? fmt : "",
                   p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11]);
    RET(r);
}

void ol_imp_swscanf(SeCpu *c)
{
    const wchar_t *s = (const wchar_t *)AP(0), *fmt = (const wchar_t *)AP(1);
    void *p[12];
    for (int i = 0; i < 12; i++) p[i] = AP(2 + i);
    int r = swscanf(s ? s : L"", fmt ? fmt : L"",
                    p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11]);
    RET(r);
}

int ol_vsnprintf_sysv(char *dst, size_t n, const char *fmt, SeCpu *c, int first_gp, int first_fp)
{
    arg_cursor_t cur; cursor_from_cpu(&cur, c, first_gp, first_fp);
    return ol_sysv_vsnprintf(dst, n, fmt, &cur);
}

int ol_vsnprintf_va(char *dst, size_t n, const char *fmt, void *va_ptr)
{
    arg_cursor_t cur; cursor_from_va(&cur, va_ptr);
    return ol_sysv_vsnprintf(dst, n, fmt, &cur);
}

int ol_vswprintf_sysv(wchar_t *dst, size_t n, const wchar_t *fmt, SeCpu *c, int first_gp, int first_fp)
{
    arg_cursor_t cur; cursor_from_cpu(&cur, c, first_gp, first_fp);
    return ol_sysv_vswprintf(dst, n, fmt, &cur);
}

int ol_vswprintf_va(wchar_t *dst, size_t n, const wchar_t *fmt, void *va_ptr)
{
    arg_cursor_t cur; cursor_from_va(&cur, va_ptr);
    return ol_sysv_vswprintf(dst, n, fmt, &cur);
}
