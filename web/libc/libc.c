/* Allocator (power-of-two size classes on wasm linear memory), mem* functions, and trig
 * imported from JavaScript's Math. Enough for core/. MIT licence. */
#include <stddef.h>
#include "stdlib.h"
#include "string.h"

__attribute__((import_module("env"), import_name("sin"))) double js_sin(double);
__attribute__((import_module("env"), import_name("cos"))) double js_cos(double);
__attribute__((import_module("env"), import_name("tan"))) double js_tan(double);
double sin(double x) { return js_sin(x); }
double cos(double x) { return js_cos(x); }
double tan(double x) { return js_tan(x); }

extern unsigned char __heap_base;
static unsigned char *top;
static void *freelist[32];

static int cls(size_t n) { int c = 4; while (((size_t)1 << c) < n + 8) c++; return c; }

void *malloc(size_t n)
{
    int c = cls(n);
    size_t sz = (size_t)1 << c;
    unsigned char *p;
    if (freelist[c]) { p = freelist[c]; freelist[c] = *(void **)(p + 8); }
    else {
        size_t need;
        if (!top) top = (unsigned char *)(((size_t)&__heap_base + 15) & ~(size_t)15);
        need = (size_t)(top + sz);
        while (need > (size_t)__builtin_wasm_memory_size(0) * 65536)
            if (__builtin_wasm_memory_grow(0, 64) == (size_t)-1) return 0;
        p = top; top += sz;
    }
    *(size_t *)p = (size_t)c;
    return p + 8;
}

void free(void *q)
{
    unsigned char *p;
    int c;
    if (!q) return;
    p = (unsigned char *)q - 8;
    c = (int)*(size_t *)p;
    *(void **)(p + 8) = freelist[c];
    freelist[c] = p;
}

void *calloc(size_t n, size_t k) { void *p = malloc(n * k); if (p) memset(p, 0, n * k); return p; }

void *realloc(void *q, size_t n)
{
    void *r;
    size_t old;
    if (!q) return malloc(n);
    old = ((size_t)1 << *(size_t *)((unsigned char *)q - 8)) - 8;
    if (n <= old) return q;
    r = malloc(n);
    if (!r) return 0;
    memcpy(r, q, old);
    free(q);
    return r;
}

void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = a, *q = b;
    for (; n; n--, p++, q++) if (*p != *q) return *p - *q;
    return 0;
}
