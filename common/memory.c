#include "gba.h"

typedef u32 MemoryWord __attribute__((may_alias));

/* Keep the expanded RAM fill in ROM, including profiles that place small
 * memory helpers in IWRAM. Other regions, including SRAM, use byte stores. */
#if defined(__arm__) && !defined(GBA_HOST)
__attribute__((section(".text.gba_memset")))
#endif
void *
memset(void *dst, int value, size_t n)
{
    u8 *d = dst;
    u8 byte = (u8)value;
    uintptr_t address = (uintptr_t)d;
    if (n >= 16 &&
        ((address >= 0x02000000u && address < 0x02040000u && n <= 0x02040000u - address) ||
         (address >= 0x03000000u && address < 0x03008000u && n <= 0x03008000u - address))) {
        while ((uintptr_t)d & 3u) {
            *d++ = byte;
            --n;
        }
        MemoryWord *words = (MemoryWord *)d;
        u32 pattern = (u32)byte * 0x01010101u;
        while (n >= 32) {
            words[0] = pattern;
            words[1] = pattern;
            words[2] = pattern;
            words[3] = pattern;
            words[4] = pattern;
            words[5] = pattern;
            words[6] = pattern;
            words[7] = pattern;
            words += 8;
            n -= 32;
        }
        if (n >= 16) {
            words[0] = pattern;
            words[1] = pattern;
            words[2] = pattern;
            words[3] = pattern;
            words += 4;
            n -= 16;
        }
        while (n >= 4) {
            *words++ = pattern;
            n -= 4;
        }
        d = (u8 *)words;
    }
    while (n--) *d++ = byte;
    return dst;
}
#if defined(GBA_WORD_MEMORY) && defined(__arm__) && !defined(GBA_HOST)
/* Frontier only: word loops when both pointers are word aligned and the
 * whole range lies in work RAM (or, for a source, cartridge ROM). Any other
 * case, including SRAM and unaligned data, takes the byte loops below, so
 * results are identical to the byte versions. */
static int gba_word_ram(uintptr_t address, size_t n)
{
    return (address >= 0x02000000u && address < 0x02040000u && n <= 0x02040000u - address) ||
           (address >= 0x03000000u && address < 0x03008000u && n <= 0x03008000u - address);
}
void *memcpy(void *dst,const void *src,size_t n)
{
    u8 *d = dst;
    const u8 *s = src;
    uintptr_t da = (uintptr_t)d, sa = (uintptr_t)s;
    if (n >= 8 && !((da | sa) & 3u) && gba_word_ram(da, n) &&
        (gba_word_ram(sa, n) || (sa >= 0x08000000u && sa < 0x0a000000u && n <= 0x0a000000u - sa))) {
        MemoryWord *dw = (MemoryWord *)d;
        const MemoryWord *sw = (const MemoryWord *)s;
        while (n >= 16) {
            u32 a = sw[0], b = sw[1], c = sw[2], e = sw[3];
            dw[0] = a; dw[1] = b; dw[2] = c; dw[3] = e;
            dw += 4; sw += 4; n -= 16;
        }
        while (n >= 4) { *dw++ = *sw++; n -= 4; }
        d = (u8 *)dw;
        s = (const u8 *)sw;
    }
    while (n--) *d++ = *s++;
    return dst;
}
int memcmp(const void *a,const void *b,size_t n)
{
    const u8 *x = a, *y = b;
    uintptr_t xa = (uintptr_t)x, ya = (uintptr_t)y;
    if (n >= 8 && !((xa | ya) & 3u) && gba_word_ram(xa, n) && gba_word_ram(ya, n)) {
        const MemoryWord *xw = (const MemoryWord *)x, *yw = (const MemoryWord *)y;
        while (n >= 4 && *xw == *yw) { ++xw; ++yw; n -= 4; }
        x = (const u8 *)xw;
        y = (const u8 *)yw;
    }
    while (n--) { if (*x != *y) return *x - *y; x++; y++; }
    return 0;
}
#else
void *memcpy(void *dst,const void *src,size_t n) { u8*d=dst; const u8*s=src; while(n--) *d++=*s++; return dst; }
#endif
void *memmove(void *dst,const void *src,size_t n) { u8*d=dst; const u8*s=src; if(d<s) {while(n--)*d++=*s++;}else{d+=n;s+=n;while(n--)*--d=*--s;}return dst; }
#if !(defined(GBA_WORD_MEMORY) && defined(__arm__) && !defined(GBA_HOST))
int memcmp(const void *a,const void *b,size_t n) {const u8*x=a,*y=b;while(n--){if(*x!=*y)return *x-*y;x++;y++;}return 0;}
#endif
size_t strlen(const char*s) {size_t n=0;while(s[n])n++;return n;}
void __aeabi_memcpy(void*d,const void*s,size_t n){memcpy(d,s,n);}
void __aeabi_memcpy4(void*d,const void*s,size_t n){memcpy(d,s,n);}
void __aeabi_memcpy8(void*d,const void*s,size_t n){memcpy(d,s,n);}
void __aeabi_memset(void*d,size_t n,int v){memset(d,v,n);}
void __aeabi_memclr(void*d,size_t n){memset(d,0,n);}
void __aeabi_memclr4(void*d,size_t n){memset(d,0,n);}
