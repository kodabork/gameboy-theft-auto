/* Minimal freestanding memset/memcpy for the GBA build. */
typedef unsigned int size_t;
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
void *memmove(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s;
    if (p < q) while (n--) *p++ = *q++; else { p += n; q += n; while (n--) *--p = *--q; } return d; }
void __aeabi_memset(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n) { memcpy(d, s, n); }

/* 64-bit multiply for Thumb code (ARM code uses umull/smull directly): built from 16-bit halves so
   nothing here needs a long multiply itself. Used by ground_base (render.c) in a VRAM gap. */
unsigned long long __aeabi_lmul(unsigned long long a, unsigned long long b)
{
    unsigned int al = (unsigned int)a, ah = (unsigned int)(a >> 32), bl = (unsigned int)b, bh = (unsigned int)(b >> 32);
    unsigned int a0 = al & 0xFFFF, a1 = al >> 16, b0 = bl & 0xFFFF, b1 = bl >> 16;
    unsigned int p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
    unsigned int mid = (p00 >> 16) + (p01 & 0xFFFF) + (p10 & 0xFFFF);
    unsigned int lo = (p00 & 0xFFFF) | (mid << 16);
    unsigned int hi = p11 + (p01 >> 16) + (p10 >> 16) + (mid >> 16) + al * bh + ah * bl;
    return ((unsigned long long)hi << 32) | lo;
}
