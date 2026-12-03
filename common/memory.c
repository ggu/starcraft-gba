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
void *memcpy(void *dst,const void *src,size_t n) { u8*d=dst; const u8*s=src; while(n--) *d++=*s++; return dst; }
void *memmove(void *dst,const void *src,size_t n) { u8*d=dst; const u8*s=src; if(d<s) {while(n--)*d++=*s++;}else{d+=n;s+=n;while(n--)*--d=*--s;}return dst; }
int memcmp(const void *a,const void *b,size_t n) {const u8*x=a,*y=b;while(n--){if(*x!=*y)return *x-*y;x++;y++;}return 0;}
size_t strlen(const char*s) {size_t n=0;while(s[n])n++;return n;}
void __aeabi_memcpy(void*d,const void*s,size_t n){memcpy(d,s,n);}
void __aeabi_memcpy4(void*d,const void*s,size_t n){memcpy(d,s,n);}
void __aeabi_memcpy8(void*d,const void*s,size_t n){memcpy(d,s,n);}
void __aeabi_memset(void*d,size_t n,int v){memset(d,v,n);}
void __aeabi_memclr(void*d,size_t n){memset(d,0,n);}
void __aeabi_memclr4(void*d,size_t n){memset(d,0,n);}
