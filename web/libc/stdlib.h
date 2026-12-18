/* Minimal freestanding libc for the WebAssembly build of Conduit. MIT licence. */
#ifndef CW_STDLIB_H
#define CW_STDLIB_H
#include <stddef.h>
void *malloc(size_t n);
void *calloc(size_t n, size_t k);
void *realloc(void *p, size_t n);
void free(void *p);
#endif
