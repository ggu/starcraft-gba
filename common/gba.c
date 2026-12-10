#include "gba.h"
#ifdef SC64_SOFT_FOG
#include "gba_fog_palette.h"
#endif
#include "audio_mixer.h"
#if defined(SC64_NATIVE_MELEE_STARTS) && defined(SC64_IMPORTED_SKIRMISH)
#include "gba_elapsed_clock.h"
#ifndef GBA_HOST
static GbaElapsedClock gba_elapsed_clock;
#else
static u32 gba_host_elapsed_ms;
#endif
#endif
#if defined(SC64_LATE_TERRAN_STORAGE) || defined(GBA_PRESENT_DEADLINE) || \
    defined(GBA_PRESENT_VBLANK_EPOCH)
#include "gba_present.h"
#endif
#ifdef GBA_HOST
#include <stdio.h>
_Alignas(u32) static u16 host_fb[2][19200];
u8 gba_vram_scratch[GBA_VRAM_SCRATCH_BYTES] __attribute__((aligned(4)));
static u8 host_save[32768];
/* A fresh emulated cartridge has erased SRAM. Initialize once at process
 * startup, not in gba_init: subsequent game boots must preserve saves, and
 * callers may stage an existing image before the first gba_init. */
__attribute__((constructor)) static void host_save_initialize(void) {
 for (unsigned i=0;i<sizeof(host_save);++i) host_save[i]=0xff;
}
static u16 host_palette[256];
#endif
#define REG16(a) (*(volatile u16 *)(a))
#define REG32(a) (*(volatile u32 *)(a))
/* GBA_IWRAM_NOINLINE (Frontier link-time optimization) keeps the IWRAM
 * ARM functions of this file out of line, so a ROM caller in another file
 * cannot pull their bodies into ROM. Other builds are unchanged. */
#ifdef GBA_IWRAM_NOINLINE
#define GBA_IWRAM_KEEP ,noinline
#else
#define GBA_IWRAM_KEEP
#endif
#ifdef GBA_HOST
#define HOT
#else
#define HOT __attribute__((section(".iwram"),long_call,target("arm") GBA_IWRAM_KEEP))
#endif
/* The same holds for the Frontier residents of this file (gba.h's
 * FRONTIER_HOT): they stay out of line, like HOT above. */
#if defined(GBA_IWRAM_NOINLINE) && defined(SC_ORIGINAL_SKIRMISH) && !defined(GBA_HOST)
#undef FRONTIER_HOT
#define FRONTIER_HOT GBA_HOT __attribute__((noinline))
#endif
/* Frontier leaves these optional sprite and cache helpers unreferenced.
 * Isolate their sections so the cartridge link can discard them. */
#if defined(SC_ORIGINAL_SKIRMISH) && !defined(GBA_HOST)
#define FRONTIER_OPTIONAL_HOT(name) __attribute__((section(".iwram." #name),long_call,target("arm") GBA_IWRAM_KEEP))
#else
#define FRONTIER_OPTIONAL_HOT(name) HOT
#endif
#if defined(SC64_TILE_RENDERER) && !defined(GBA_HOST)
#define FRONTIER_OPTIONAL_HOT_MODE4(name)
#else
#define FRONTIER_OPTIONAL_HOT_MODE4(name) FRONTIER_OPTIONAL_HOT(name)
#endif
#if defined(SC64_TILE_RENDERER) && !defined(GBA_HOST)
#define HOT_MODE4
#else
#define HOT_MODE4 HOT
#endif
#define RGB(r,g,b) ((r)|((g)<<5)|((b)<<10))
/* Direct GBA mode-4 double buffering. All framebuffer stores are halfwords. */
#ifdef GBA_HOST
static volatile u16 *pixels=host_fb[1];
#else
static volatile u16 *pixels=(volatile u16*)0x0600a000;
#endif
/* GBA_ASYNC_PRESENT takes effect in ROMs that have the sampled-audio VBlank
 * interrupt and mode-4 pages; other builds keep the polled present gate. */
#if defined(GBA_ASYNC_PRESENT) && !defined(GBA_HOST) && \
    defined(SC64_AUDIO_IMPORTED) && !defined(SC64_TILE_RENDERER)
#define GBA_ASYNC_PRESENT_ACTIVE 1
#endif
#if defined(GBA_PRESENT_VBLANK_EPOCH) && !defined(GBA_HOST)
/* This counter owns the IRQ only in the software Mode 4 build without
 * sampled audio. Tile uploads and the audio IRQ keep their own pacing. */
#if defined(SC64_AUDIO_IMPORTED) || defined(SC64_TILE_RENDERER)
#error "The standalone VBlank epoch counter needs software Mode 4 without sampled audio"
#endif
#define GBA_PRESENT_VBLANK_EPOCH_ACTIVE 1
static volatile u32 vblank_epoch;
static u32 last_flip_epoch;
#ifdef SC_FRONTIER_PACING_PROBE
u32 frontier_pacing_flip_epoch(void)
{
    return last_flip_epoch;
}
#endif

/* The BIOS enters the callback in ARM state. Only VBlank is enabled. */
__attribute__((target("arm"), noinline)) static void present_epoch_irq(void)
{
    ++vblank_epoch;
    REG16(0x04000202) = 1;
    *(volatile u16 *)0x03007ff8 |= 1;
}

static void present_epoch_init(void)
{
    vblank_epoch = 0;
    last_flip_epoch = (u32)-2; /* Allow the first page in the first safe blank. */
    *(volatile u32 *)0x03007ffc = (u32)present_epoch_irq;
    REG16(0x04000202) = 1;
    REG16(0x04000004) |= 8;
    REG16(0x04000200) = 1;
    REG16(0x04000208) = 1;
}

static u32 present_wait_epoch(void)
{
    for (;;) {
        u32 epoch = vblank_epoch;
        u16 line = REG16(0x04000006);
        /* The interrupt may begin between either read. Count the new epoch
         * before admitting a line in its VBlank. */
        if (gba_present_epoch_ready(epoch, last_flip_epoch, line) &&
            !(REG16(0x04000202) & 1) && epoch == vblank_epoch)
            return epoch;
    }
}
#endif
#ifdef GBA_ASYNC_PRESENT_ACTIVE
/* The VBlank interrupt performs the page flip that gfx_end queues, so the
 * next update runs while the finished page waits for VBlank. Flips stay at
 * least two hardware frames apart, the same 30 Hz cap as the polled gate.
 * gfx_begin waits for a queued flip before it draws into the page that is
 * still on screen. Drawing and simulation are unchanged; only the time at
 * which a finished page appears moves. */
static volatile u16 front;
static volatile u8 flip_pending;
static volatile u8 vblanks_since_flip;
/* Hardware frames each presented page stayed on screen; slot 7 is 7+. */
volatile u32 gba_present_intervals[8];
static void __attribute__((noinline)) present_vblank(void) {
 unsigned since=vblanks_since_flip;
 if(since<255)vblanks_since_flip=(u8)++since;
 if(flip_pending&&since>=2) {
  u16 next=(u16)(front^1);
  front=next;
  REG16(0x04000000)=(u16)(0x0404|(next?16:0));
  gba_present_intervals[since<7?since:7]++;
  vblanks_since_flip=0;
  flip_pending=0;
 }
}
static void __attribute__((noinline)) wait_flip(void) {
 while(flip_pending){}
}
#else
static u16 front;
#endif
static u8 backbuffer_index;
static u32 clear_generation[2];
#ifdef GBA_SCENE_CLIP
static u8 gfx_clip_top, gfx_clip_bottom;
#endif
static int tone_frames, noise_frames;
volatile u32 gfx_draw_cycles;
static u32 draw_start;
#ifdef SC64_TILE_RENDERER
#ifdef GBA_HOST
u16 gfx_host_vram[49152];
u16 gfx_host_io[64];
static u16 host_obj_palette[256];
static u16 host_oam[512];
#define GFX_OAM16 ((volatile u16 *)host_oam)
#define GFX_OBJ_PAL16 ((volatile u16 *)host_obj_palette)
#define GFX_BG_PAL16 ((volatile u16 *)host_palette)
#else
#define GFX_OAM16 ((volatile u16 *)0x07000000)
#define GFX_OBJ_PAL16 ((volatile u16 *)0x05000200)
#define GFX_BG_PAL16 ((volatile u16 *)0x05000000)
#endif
static u8 gfx_tile_buffer[240*160] __attribute__((aligned(4)));
u32 gfx_tile_dirty[20], gfx_tile_drawn[20], gfx_tile_art_marks[20];
u8 gfx_tile_band_top, gfx_tile_band_bottom;
void (*gfx_tile_present_hook)(void);
static u8 gfx_tile_on, gfx_tile_zero, gfx_tile_capture;
#define GFX_TILE_COLOR(c) ((c) ? (c) : gfx_tile_zero)
#define GFX_TILE_TOUCH(x0,y0,x1,y1) do { if (gfx_tile_on) gfx_tile_touch((x0),(y0),(x1),(y1)); } while (0)
/* Mark the 8x8 tiles covered by [x0,x1) x [y0,y1). Art capture records a
 * separate map so the static-art pass never reaches the sprite overlay. */
static HOT void gfx_tile_touch(int x0,int y0,int x1,int y1) {
    if(x0<0)x0=0; if(y0<0)y0=0; if(x1>240)x1=240; if(y1>160)y1=160;
    if(x0>=x1||y0>=y1)return;
    if(y0<GFX_TILE_WORLD_TOP)gfx_tile_band_top=1;
    if(y1>GFX_TILE_WORLD_BOTTOM)gfx_tile_band_bottom=1;
    u32 mask=((2u<<((x1-1)>>3))-1u)&~((1u<<(x0>>3))-1u);
    for(int ty=y0>>3;ty<=(y1-1)>>3;ty++) {
        if(gfx_tile_capture)gfx_tile_art_marks[ty]|=mask;
        else {gfx_tile_dirty[ty]|=mask;gfx_tile_drawn[ty]|=mask;}
    }
}
int gfx_tile_active(void){return gfx_tile_on;}
u8 *gfx_tile_buffer_pixels(void){return gfx_tile_buffer;}
void gfx_tile_art_capture(int enable){
    gfx_tile_capture=(u8)(enable!=0);
    if(enable)for(int i=0;i<20;i++)gfx_tile_art_marks[i]=0;
}
/* Clear last frame's dynamic pixels in the world rows only; the HUD bands
 * persist and are redrawn when something drew over them. */
HOT void gfx_tile_clear_world(void) {
    for(int ty=GFX_TILE_WORLD_TOP>>3;ty<GFX_TILE_WORLD_BOTTOM>>3;ty++) {
        u32 m=gfx_tile_drawn[ty];
        if(!m)continue;
        int y0=ty*8<GFX_TILE_WORLD_TOP?GFX_TILE_WORLD_TOP:ty*8;
        u32 *base=(u32*)(gfx_tile_buffer+y0*240);
        int rows=ty*8+8-y0;
        for(u32 bits=m,tx=0;bits;bits>>=1,tx++) if(bits&1) {
            u32 *row=base+2*tx;
            for(int y=0;y<rows;y++,row+=60){row[0]=0;row[1]=0;}
        }
        gfx_tile_dirty[ty]|=m;
        gfx_tile_drawn[ty]=0;
    }
}
static void gfx_tile_palette_sync(void) {
    for(int i=0;i<256;i++)GFX_OBJ_PAL16[i]=GFX_BG_PAL16[i];
    GFX_BG_PAL16[GFX_TILE_BLACK_INDEX]=GFX_BG_PAL16[0];
    GFX_OBJ_PAL16[GFX_TILE_BLACK_INDEX]=GFX_BG_PAL16[0];
}
void gfx_tile_enter(void) {
    volatile u16 *vram=GFX_VRAM16;
    for(int i=0;i<49152;i++)vram[i]=0;
    for(int i=0;i<32;i++){vram[GFX_TILE_FOG*32+i]=0;}
    /* Solid fog and opaque-black tiles for the fog layer. */
    for(int i=0;i<32;i++){
        vram[GFX_TILE_FOG*32+i]=(u16)(C_FOG|(C_FOG<<8));
        vram[GFX_TILE_BLACK*32+i]=(u16)(GFX_TILE_BLACK_INDEX|(GFX_TILE_BLACK_INDEX<<8));
    }
    for(int ty=15;ty<20;ty++)for(int tx=0;tx<30;tx++)
        vram[GFX_TILE_SBB_HUD*1024+ty*32+tx]=(u16)(GFX_TILE_HUD_FIRST+(ty-15)*30+tx);
    for(int i=0;i<128;i++){GFX_OAM16[i*4]=0x0200;GFX_OAM16[i*4+1]=0;GFX_OAM16[i*4+2]=0;}
    for(int k=0;k<8;k++){
        GFX_OAM16[k*4]=(u16)(((k>>2)*64)|0x2000);
        GFX_OAM16[k*4+1]=(u16)(((k&3)*64)|0xC000);
        GFX_OAM16[k*4+2]=(u16)(k*128);
    }
    for(int i=0;i<240*160/4;i++)((u32*)gfx_tile_buffer)[i]=0;
    for(int i=0;i<20;i++)gfx_tile_dirty[i]=gfx_tile_drawn[i]=gfx_tile_art_marks[i]=0;
    gfx_tile_band_top=gfx_tile_band_bottom=1;
    gfx_tile_palette_sync();
    GFX_IO16(0x08)=(u16)(0x0080|(GFX_TILE_SBB_HUD<<8));
    GFX_IO16(0x0a)=(u16)(0x0081|(GFX_TILE_SBB_ART<<8));
    GFX_IO16(0x0c)=(u16)(0x0082|(GFX_TILE_SBB_FOG<<8));
    GFX_IO16(0x0e)=(u16)(0x0083|(GFX_TILE_SBB_TERRAIN<<8));
    for(int r=0x10;r<0x20;r+=2)GFX_IO16(r)=0;
    GFX_IO16(0x40)=240; /* WIN0H: x 0..240 */
    GFX_IO16(0x44)=(u16)((GFX_TILE_WORLD_TOP<<8)|GFX_TILE_WORLD_BOTTOM);
    GFX_IO16(0x48)=0x001f; /* inside WIN0: BG0-3 and OBJ */
    GFX_IO16(0x4a)=0x0011; /* HUD bands: BG0 and OBJ over the backdrop */
    GFX_IO16(0x00)=0x3f40; /* mode 0, BG0-3, OBJ 1D, WIN0 */
    gfx_tile_on=1;gfx_tile_zero=GFX_TILE_BLACK_INDEX;gfx_tile_capture=0;
    pixels=(volatile u16*)gfx_tile_buffer;
}
void gfx_tile_leave(void) {
    gfx_tile_on=0;gfx_tile_zero=0;gfx_tile_capture=0;
    GFX_IO16(0x00)=(u16)(0x0404|(front?16:0));
#ifdef GBA_HOST
    pixels=host_fb[front^1];
#else
    pixels=(volatile u16*)(front?0x06000000:0x0600a000);
#endif
}
/* Copy changed tiles top to bottom; rows convert faster than they scan out. */
static HOT void gfx_tile_present_tiles(void) {
    volatile u16 *vram=GFX_VRAM16;
    for(int ty=0;ty<20;ty++) {
        u32 m=gfx_tile_dirty[ty];
        if(!m)continue;
        gfx_tile_dirty[ty]=0;
        for(int tx=0;m;m>>=1,tx++) if(m&1) {
            volatile u32 *dst;
            if(ty<15) {
                int sprite=(ty>>3)*4+(tx>>3);
                dst=(volatile u32*)(vram+0x8000+(sprite*64+(ty&7)*8+(tx&7))*32);
            } else dst=(volatile u32*)(vram+(GFX_TILE_HUD_FIRST+(ty-15)*30+tx)*32);
            const u32 *src=(const u32*)(gfx_tile_buffer+ty*8*240+tx*8);
            for(int r=0;r<8;r++){dst[r*2]=src[r*60];dst[r*2+1]=src[r*60+1];}
        }
    }
}
#ifdef GBA_HOST
static u16 host_rgb[2][38400];
static u8 host_rgb_valid[2];
static int host_bg_pixel(int bg,int x,int y,u8 *out) {
    u16 cnt=GFX_IO16(0x08+bg*2);
    int bx=(x+GFX_IO16(0x10+bg*4))&255,by=(y+GFX_IO16(0x12+bg*4))&255;
    u16 e=gfx_host_vram[((cnt>>8)&31)*1024+(by>>3)*32+(bx>>3)];
    int px=bx&7,py=by&7;
    if(e&0x400)px=7-px;
    if(e&0x800)py=7-py;
    int byte=((cnt>>2)&3)*16384+(e&1023)*64+py*8+px;
    u16 pair=gfx_host_vram[byte>>1];
    *out=(u8)(byte&1?pair>>8:pair);
    return *out!=0;
}
static u8 host_obj_list[128],host_obj_count;
static int host_obj_pixel(int x,int y,u8 *out) {
    for(int n=0;n<host_obj_count;n++) {
        int k=host_obj_list[n];
        u16 a0=host_oam[k*4],a1=host_oam[k*4+1],a2=host_oam[k*4+2];
        int oy=a0&255,ox=a1&511;
        if(x<ox||x>=ox+64||y<oy||y>=oy+64)continue;
        int sx=x-ox,sy=y-oy;
        int byte=0x10000+(a2&1023)*32+((sy>>3)*8+(sx>>3))*64+(sy&7)*8+(sx&7);
        u16 pair=gfx_host_vram[byte>>1];
        *out=(u8)(byte&1?pair>>8:pair);
        if(*out)return 1;
    }
    return 0;
}
/* Compose the emulated mode-0 layers exactly as configured above. */
static void host_tile_compose(u16 *rgb) {
    host_obj_count=0;
    for(int k=0;k<128;k++)if(!(host_oam[k*4]&0x0200))host_obj_list[host_obj_count++]=(u8)k;
    for(int y=0;y<160;y++)for(int x=0;x<240;x++) {
        int inside=x>=(GFX_IO16(0x40)>>8)&&x<(GFX_IO16(0x40)&255)&&
                   y>=(GFX_IO16(0x44)>>8)&&y<(GFX_IO16(0x44)&255);
        u16 enable=(inside?GFX_IO16(0x48):GFX_IO16(0x4a))&(GFX_IO16(0x00)>>8);
        u16 color=GFX_BG_PAL16[0];
        u8 index;
        int done=0;
        for(int prio=0;prio<4&&!done;prio++) {
            if(prio==0&&(enable&0x10)&&host_obj_pixel(x,y,&index)){color=host_obj_palette[index];done=1;break;}
            for(int bg=0;bg<4;bg++)
                if((enable&(1<<bg))&&(GFX_IO16(0x08+bg*2)&3)==prio&&host_bg_pixel(bg,x,y,&index)){
                    color=host_palette[index];done=1;break;
                }
        }
        rgb[y*240+x]=color;
    }
}
#endif
#else
#define GFX_TILE_COLOR(c) (c)
#define GFX_TILE_TOUCH(x0,y0,x1,y1) ((void)0)
#endif
#ifdef GBA_HOST
/* RGB555 of the frame currently on screen, in either presentation mode. */
void gfx_host_frame_rgb(u16 *rgb) {
#ifdef SC64_TILE_RENDERER
    if(host_rgb_valid[front]){for(int i=0;i<38400;i++)rgb[i]=host_rgb[front][i];return;}
#endif
    for(int i=0;i<38400;i++){u16 a=host_fb[front][i/2];rgb[i]=host_palette[(i&1)?a>>8:a&255];}
}
#endif
#if !defined(GBA_ASYNC_PRESENT_ACTIVE) && !defined(GBA_PRESENT_VBLANK_EPOCH_ACTIVE)
static u32 previous_present;
#endif
#ifdef SC64_UNIT_WORD_SPRITE_DIAGNOSTICS
volatile u32 gfx_sprite_words_calls;
#endif
static const u16 colors[32]={
 RGB(1,1,2),RGB(30,30,28),RGB(13,15,17),RGB(3,5,8),RGB(8,12,15),
 RGB(30,5,5),RGB(12,2,3),RGB(7,28,12),RGB(2,10,5),RGB(6,14,30),RGB(2,5,15),
 RGB(31,25,9),RGB(14,10,3),RGB(9,28,29),RGB(22,10,28),RGB(31,15,4),
 RGB(14,9,5),RGB(8,7,5),RGB(12,13,13),RGB(5,10,6),RGB(20,18,11),RGB(21,23,24),
 RGB(27,19,13),RGB(2,3,3),RGB(9,17,26),RGB(19,8,17),RGB(29,23,12),RGB(28,8,1),
 RGB(12,1,2),RGB(2,3,5),RGB(8,11,12),RGB(31,31,18)
};
/* Cartridge backup signature used by emulator/flash-cart save-type detection. */
#ifdef SC64_Q8_FLASH_ARM_PROBE
__attribute__((used,aligned(4))) const char gba_save_signature[]="FLASH1M_V103";
#else
__attribute__((used)) const char gba_save_signature[]="SRAM_V113";
#endif
#if defined(SC64_AUDIO_IMPORTED) && !defined(GBA_HOST)
static void audio_hw_init(void);
#endif
void gba_init(void) {
#ifdef GBA_SCENE_CLIP
 gfx_clip_top=0; gfx_clip_bottom=160;
#endif
#ifdef GBA_HOST
 front=0; backbuffer_index=1; clear_generation[0]=clear_generation[1]=0;
 pixels=host_fb[1];
 for(int i=0;i<32;i++)host_palette[i]=colors[i];
#else
 REG16(0x04000208)=0;
 REG16(0x04000000)=0x0404;
#ifdef GBA_ASYNC_PRESENT_ACTIVE
 flip_pending=0; vblanks_since_flip=2;
#endif
 REG16(0x04000204)=0x4317;
#ifdef GBA_EWRAM_ONE_WAIT
 /* Measurement only; no build enables it. 0x0E selects one EWRAM wait
  * state. GBATEK: GBA and GBA SP only; a Game Boy Micro locks up, and the
  * DS family in GBA mode has no such register. */
 REG32(0x04000800)=0x0E000020u;
#endif
 volatile u16 *pal=(volatile u16*)0x05000000;
 for(int i=0;i<32;i++)pal[i]=colors[i];
 REG16(0x04000084)=0x0080;
 REG16(0x04000080)=0x9977;
 REG16(0x04000082)=0x0002;
#if defined(SC64_NATIVE_MELEE_STARTS) && defined(SC64_IMPORTED_SKIRMISH)
 gba_elapsed_clock=(GbaElapsedClock){0};
#endif
 REG16(0x04000108)=0; REG16(0x0400010c)=0;
 REG16(0x0400010e)=0x0084; REG16(0x0400010a)=0x0080;
 front=0; backbuffer_index=1; clear_generation[0]=clear_generation[1]=0;
#ifdef SC64_AUDIO_IMPORTED
 audio_hw_init();
#endif
#ifdef GBA_PRESENT_VBLANK_EPOCH_ACTIVE
 present_epoch_init();
#endif
#endif
}
#ifdef GBA_SCENE_CLIP
void gfx_set_clip_y(int top,int bottom) {
 if(top<0||top>bottom||bottom>160)return;
 gfx_clip_top=(u8)top; gfx_clip_bottom=(u8)bottom;
}
FRONTIER_HOT u16 gfx_get_clip_y(void) {
 return (u16)(gfx_clip_top|((u16)gfx_clip_bottom<<8));
}
#endif
u8 gfx_backbuffer_index(void) { return backbuffer_index; }
u32 gfx_clear_generation(u8 buffer_index) {
 return buffer_index < 2 ? clear_generation[buffer_index] : 0;
}
void gfx_set_palette(int first,int count,const u16 *rgb555) {
 if(first<0||count<0||first+count>256||!rgb555)return;
#ifdef GBA_HOST
 for(int i=0;i<count;i++)host_palette[first+i]=rgb555[i];
#else
 volatile u16 *pal=(volatile u16*)0x05000000;
 for(int i=0;i<count;i++)pal[first+i]=rgb555[i];
#endif
#ifdef SC64_TILE_RENDERER
 if(gfx_tile_on)gfx_tile_palette_sync();
#endif
}
#ifdef SC64_SOFT_FOG
/* Palette changes are rare. Build once from the installed LCD/UI colors;
 * live fog drawing only performs a byte lookup. VRAM accepts halfword
 * writes, so stage the map on the stack and commit pairs explicitly. */
void gfx_fog_palette_prepare(volatile u16 *destination128)
{
 u16 palette[256];
 u8 lookup[256];
 if(!destination128||((uintptr_t)destination128&1u))return;
 for(unsigned i=0;i<256;i++) {
#ifdef GBA_HOST
  palette[i]=host_palette[i];
#else
  palette[i]=((volatile const u16*)0x05000000)[i];
#endif
 }
 gba_fog_palette_make(palette,lookup);
 for(unsigned i=0;i<128;i++)destination128[i]=(u16)(lookup[2*i]|((u16)lookup[2*i+1]<<8));
}
#endif
u32 gba_clock(void){
#ifdef GBA_HOST
return 0;
#else
u16 hi,lo;do{hi=REG16(0x0400010c);lo=REG16(0x04000108);}while(hi!=REG16(0x0400010c));return ((u32)hi<<16)|lo;
#endif
}
#if defined(SC64_NATIVE_MELEE_STARTS) && defined(SC64_IMPORTED_SKIRMISH)
void gba_elapsed_clock_sample(u32 cycles)
{
#ifdef GBA_HOST
 (void)cycles;
#else
 gba_elapsed_observe(&gba_elapsed_clock,cycles);
#endif
}
u32 gba_elapsed_milliseconds(void)
{
#ifdef GBA_HOST
 return gba_host_elapsed_ms;
#else
 gba_elapsed_clock_sample(gba_clock());
 return gba_elapsed_milliseconds_at(&gba_elapsed_clock);
#endif
}
#ifdef GBA_HOST
void gba_test_set_elapsed_milliseconds(u32 milliseconds) { gba_host_elapsed_ms=milliseconds; }
#endif
#endif
u16 gba_keys(void){
#ifdef GBA_HOST
return 0;
#else
return (~REG16(0x04000130))&1023;
#endif
}
#if !defined(GBA_HOST) && !defined(SC64_LATE_TERRAN_STORAGE) && !defined(GBA_PRESENT_DEADLINE) && \
    !defined(GBA_ASYNC_PRESENT_ACTIVE) && !defined(GBA_PRESENT_VBLANK_EPOCH_ACTIVE)
static void vblank(void){while(REG16(0x04000006)>=160){}while(REG16(0x04000006)<160){}}
#endif
void gfx_begin(u8 color) {
#ifdef GBA_SCENE_CLIP
 gfx_clip_top=0; gfx_clip_bottom=160;
#endif
#ifdef GBA_ASYNC_PRESENT_ACTIVE
 wait_flip();
#endif
 draw_start=gba_clock();
#ifdef SC64_TILE_RENDERER
 if(gfx_tile_on){gfx_rect(0,0,240,160,color);return;}
#endif
 backbuffer_index=(u8)(front^1);
 clear_generation[backbuffer_index]++;
#ifdef GBA_HOST
 pixels=host_fb[backbuffer_index];
 for(int i=0;i<19200;i++)pixels[i]=color|((u16)color<<8);
#else
 pixels=(volatile u16*)(front?0x06000000:0x0600a000);
 volatile u32 fill=color|((u32)color<<8)|((u32)color<<16)|((u32)color<<24);
 REG32(0x040000d4)=(u32)&fill;
 REG32(0x040000d8)=(u32)pixels;
 /* A 32-bit transfer clears four Mode 4 pixels per DMA beat. */
 REG32(0x040000dc)=0x85000000|9600;
 while(REG32(0x040000dc)&0x80000000){}
#endif
}
/* Select the next backbuffer without clearing it. Only renderers proven to
 * overwrite every pixel may use this; partial scenes need gfx_begin(). */
#if defined(SC64_NO_FRAME_CLEAR) || defined(SC_FRONTIER_WORLD_CLEAR) || defined(GBA_HOST)
void gfx_begin_preserve(void) {
#ifdef GBA_SCENE_CLIP
 gfx_clip_top=0; gfx_clip_bottom=160;
#endif
#ifdef GBA_ASYNC_PRESENT_ACTIVE
 wait_flip();
#endif
 draw_start=gba_clock();
#ifdef SC64_TILE_RENDERER
 if(gfx_tile_on)return;
#endif
 backbuffer_index=(u8)(front^1);
#ifdef GBA_HOST
 pixels=host_fb[backbuffer_index];
#else
 pixels=(volatile u16*)(front?0x06000000:0x0600a000);
#endif
}
#endif
/* Copy an exact full-width band between Mode 4 pixels and aligned linear
   indexed-pixel storage. The GBA DMA path uses whole 32-bit words only. */
static int gfx_band_valid(int y,int height,const void *buffer) {
 return buffer&&(((uintptr_t)buffer&3)==0)&&y>=0&&height>0&&height<=160&&y<=160-height;
}
#ifndef SC_ORIGINAL_SKIRMISH
FRONTIER_OPTIONAL_HOT_MODE4(gfx_read_band)
#endif
int gfx_read_band(int y,int height,u8 *dst) {
 if(!gfx_band_valid(y,height,dst))return 0;
#ifdef GBA_HOST
 for(int row=0;row<height;row++) {
  const volatile u16 *src=pixels+(y+row)*120;
  u8 *out=dst+row*240;
  for(int x=0;x<120;x++) {
   u16 pair=src[x];out[x*2]=(u8)pair;out[x*2+1]=(u8)(pair>>8);
  }
 }
#else
 REG32(0x040000d4)=(u32)(pixels+y*120);
 REG32(0x040000d8)=(u32)dst;
 REG32(0x040000dc)=0x84000000|(240*height/4);
 while(REG32(0x040000dc)&0x80000000){}
#endif
 return 1;
}
#ifndef SC_ORIGINAL_SKIRMISH
FRONTIER_OPTIONAL_HOT_MODE4(gfx_blit_band)
#endif
int gfx_blit_band(int y,int height,const u8 *src) {
 if(!gfx_band_valid(y,height,src))return 0;
 GFX_TILE_TOUCH(0,y,240,y+height);
#ifdef GBA_HOST
 for(int row=0;row<height;row++) {
  volatile u16 *out=pixels+(y+row)*120;
  const u8 *in=src+row*240;
  for(int x=0;x<120;x++)out[x]=in[x*2]|((u16)in[x*2+1]<<8);
 }
#else
 REG32(0x040000d4)=(u32)src;
 REG32(0x040000d8)=(u32)(pixels+y*120);
 REG32(0x040000dc)=0x84000000|(240*height/4);
 while(REG32(0x040000dc)&0x80000000){}
#endif
 return 1;
}
/* Both helpers stay in ROM: the canonical profiles have no IWRAM reserve left,
   and they move few pixels per frame. */
int gfx_copy_band_from_front(int y,int height) {
 if(y<0||height<=0||height>160||y>160-height)return 0;
 GFX_TILE_TOUCH(0,y,240,y+height);
#ifdef GBA_HOST
 const u16 *src=host_fb[backbuffer_index^1]+y*120;
 volatile u16 *out=pixels+y*120;
 for(int i=0;i<120*height;i++)out[i]=src[i];
#else
 /* pixels addresses the backbuffer; the other page is on screen. */
 REG32(0x040000d4)=(u32)((const u16*)(front?0x0600a000:0x06000000)+y*120);
 REG32(0x040000d8)=(u32)(pixels+y*120);
 REG32(0x040000dc)=0x84000000|(240*height/4);
 while(REG32(0x040000dc)&0x80000000){}
#endif
 return 1;
}
#ifdef GBA_HOST
volatile u16 *gfx_host_redirect(volatile u16 *target) {
 volatile u16 *old=pixels;
 if(target)pixels=target;
 return old;
}
#endif
#ifdef SC_ORIGINAL_SKIRMISH
/* Copy a backbuffer rectangle with even x and width to or from linear
 * halfword storage, one 16-bit DMA per row (VRAM takes no byte stores).
 * Frontier keeps its cached command list in the OBJ tile VRAM with these. */
static int gfx_rect16_valid(int x,int y,int width,int height,const void *buffer) {
 return buffer&&!((uintptr_t)buffer&1)&&!(x&1)&&!(width&1)&&x>=0&&y>=0&&width>0&&height>0&&
        x+width<=240&&y+height<=160;
}
int gfx_read_rect16(int x,int y,int width,int height,u16 *dst) {
 if(!gfx_rect16_valid(x,y,width,height,dst))return 0;
 volatile u16 *src=pixels+y*120+x/2;
 for(int row=0;row<height;row++,src+=120,dst+=width/2) {
#ifdef GBA_HOST
  for(int i=0;i<width/2;i++)dst[i]=src[i];
#else
  REG32(0x040000d4)=(u32)src;
  REG32(0x040000d8)=(u32)dst;
  REG32(0x040000dc)=0x80000000u|(u32)(width/2);
  while(REG32(0x040000dc)&0x80000000u){}
#endif
 }
 return 1;
}
int gfx_blit_rect16(int x,int y,int width,int height,const u16 *src) {
 if(!gfx_rect16_valid(x,y,width,height,src))return 0;
 volatile u16 *dst=pixels+y*120+x/2;
 for(int row=0;row<height;row++,dst+=120,src+=width/2) {
#ifdef GBA_HOST
  for(int i=0;i<width/2;i++)dst[i]=src[i];
#else
  REG32(0x040000d4)=(u32)src;
  REG32(0x040000d8)=(u32)dst;
  REG32(0x040000dc)=0x80000000u|(u32)(width/2);
  while(REG32(0x040000dc)&0x80000000u){}
#endif
 }
 return 1;
}
#endif
void gfx_blit_opaque(int x,int y,int width,int height,const u8 *src) {
 if(!src||width<=0||height<=0||width>256||height>256||x>=240||x+width<=0)return;
#ifdef GBA_SCENE_CLIP
 if(y>=gfx_clip_bottom||y+height<=gfx_clip_top)return;
 int top=y<gfx_clip_top?gfx_clip_top-y:0;
 int bottom=y+height>gfx_clip_bottom?gfx_clip_bottom-y:height;
#else
 if(y>=160||y+height<=0)return;
 int top=y<0?-y:0,bottom=y+height>160?160-y:height;
#endif
 GFX_TILE_TOUCH(x,y,x+width,y+height);
 /* When drawing aligned source bytes at x % 4 == 1, reuse each word load
    across two stores. Keep the neighboring pixels intact. */
 if(x>=0 && x<=240-width && (x&3)==1 && width>=8 && !(width&3) &&
    !(((uintptr_t)src|(uintptr_t)pixels)&3u)) {
  typedef u32 __attribute__((may_alias)) word;
  const word *in=(const word *)(src+top*width);
  int words=width/4;
  for(int row=top;row<bottom;++row,in+=words) {
   volatile word *out=(volatile word *)(pixels+(y+row)*120+(x>>1));
   word left=in[0];
   out[0]=(out[0]&255u)|(left<<8);
   for(int col=1;col<words;++col) {
    word right=in[col];
    out[col]=(left>>24)|(right<<8);
    left=right;
   }
   volatile u16 *tail=(volatile u16 *)(out+words);
   *tail=(*tail&0xff00u)|(u16)(left>>24);
  }
  return;
 }
 int left=x<0?-x:0,right=x+width>240?240-x:width;
 for(int row=top;row<bottom;row++) {
  int col=left;const u8*s=src+row*width;
  volatile u16*d=pixels+(y+row)*120+((x+col)>>1);
  if((x+col)&1){*d=(*d&255)|((u16)s[col]<<8);d++;col++;}
  for(;col+1<right;col+=2,d++)*d=s[col]|((u16)s[col+1]<<8);
  if(col<right)*d=(*d&0xff00)|s[col];
 }
}
#ifdef SC_FRONTIER_FACTION
/* Fixed 24x24 minimap at an odd x origin. Preserve the two neighboring
 * pixels and transfer the six interior words without an inner loop. */
void gfx_frontier_minimap_blit(const u32 *in)
{
#ifdef GBA_SCENE_CLIP
    if (gfx_clip_top > 129 || gfx_clip_bottom < 153) {
        gfx_blit_opaque(197, 129, 24, 24, (const u8 *)in);
        return;
    }
#endif
    GFX_TILE_TOUCH(197,129,221,153);
    typedef u32 __attribute__((may_alias)) word;
    volatile word *out = (volatile word *)(pixels + 129 * 120 + 98);
    for (int row = 0; row < 24; ++row) {
        u32 a = in[0], b = in[1], c = in[2], d = in[3], e = in[4], f = in[5];
        out[0] = (out[0] & 255u) | (a << 8);
        out[1] = (a >> 24) | (b << 8);
        out[2] = (b >> 24) | (c << 8);
        out[3] = (c >> 24) | (d << 8);
        out[4] = (d >> 24) | (e << 8);
        out[5] = (e >> 24) | (f << 8);
        volatile u16 *tail = (volatile u16 *)(out + 6);
        *tail = (*tail & 0xff00u) | (u16)(f >> 24);
        out += 60;
        in += 6;
    }
}
#endif

/* Opaque clipped 240-pixel window from aligned, padded source rows. Areas
   outside the source keep the framebuffer's current background. The shifted
   word path preserves every camera pixel without unaligned ARM7 loads. */
FRONTIER_OPTIONAL_HOT_MODE4(gfx_blit_window) int gfx_blit_window(int y,int height,const u8 *source,int stride,int rows,int left,int top) {
 if(!source||((uintptr_t)source&3)||stride<=0||(stride&3)||rows<=0||
    y<0||height<=0||height>160||y>160-height)return 0;
 GFX_TILE_TOUCH(0,y,240,y+height);
#ifdef GBA_WINDOW_BANDS
 /* A vertical scroll of a full-width cache is one contiguous transfer. Keep
    out-of-source rows untouched, just as the generic per-row path does. */
 if(stride==240 && left==0) {
  if(top>=rows || top<=-height)return 1;
  int first=top<0?-top:0,last=height;
  if(top>rows-height)last=rows-top;
  if(first<last)
   return gfx_blit_band(y+first,last-first,source+(top+first)*240);
  return 1;
 }
#endif
 for(int row=0;row<height;row++) {
  int sy=top+row;if(sy<0||sy>=rows)continue;
  int begin=left<0?-left:0,end=left+240>stride?stride-left:240;
  if(begin>=end||begin>=240||end<=0)continue;
  int col=begin;
  const u8 *in=source+sy*stride+left+col;
  volatile u16 *out=pixels+(y+row)*120+(col>>1);
  if(col&1){*out=(*out&255)|((u16)*in++<<8);out++;col++;}
  if(col+2<=end&&((uintptr_t)out&2)){
   *out++=in[0]|((u16)in[1]<<8);in+=2;col+=2;
  }
  int words=(end-col)/4;
  volatile u32 *wide=(volatile u32*)out;
  if(words) {
   const u32 *aligned=(const u32*)((uintptr_t)in&~(uintptr_t)3);
   int shift=((uintptr_t)in&3)*8;
   if(!shift) {
#ifdef GBA_HOST
    for(int n=0;n<words;n++)wide[n]=aligned[n];
#else
    /* Opaque, aligned source rows can move directly from EWRAM to VRAM.
       The edge pairs and byte-shifted rows retain their exact CPU path. */
    REG32(0x040000d4)=(u32)aligned;
    REG32(0x040000d8)=(u32)wide;
    REG32(0x040000dc)=0x84000000|(u32)words;
    while(REG32(0x040000dc)&0x80000000){}
#endif
   } else {
    u32 a=*aligned++;
    for(int n=0;n<words;n++){u32 b=*aligned++;wide[n]=(a>>shift)|(b<<(32-shift));a=b;}
   }
   in+=words*4;col+=words*4;out=(volatile u16*)(wide+words);
  }
  if(col+2<=end){*out++=in[0]|((u16)in[1]<<8);in+=2;col+=2;}
  if(col<end)*out=(*out&0xff00)|*in;
 }
 return 1;
}
/* Internal terrain-only window: caller must redraw exposed edge tiles before
 * presentation. Unlike gfx_blit_window, this may overwrite that dirty edge. */
int gfx_blit_terrain_window(int y,int height,const u8 *source,int stride,int rows,int left,int top) {
 if(!source||((uintptr_t)source&3)||stride!=240||rows<=0||y<0||height<=0||height>160||y>160-height||!left||(left&3)||left<=-240||left>=240)
  return gfx_blit_window(y,height,source,stride,rows,left,top);
#ifdef GBA_SCENE_CLIP
 /* Edge redraw must cover every row that the bulk copy may touch. */
 if(gfx_clip_top>y || gfx_clip_bottom<y+height)
  return gfx_blit_window(y,height,source,stride,rows,left,top);
#endif
 if(top>=rows||top<=-height)return 1;
 int first=top<0?-top:0,last=height;if(top>rows-height)last=rows-top;
 if(first>=last)return 1;
 int lo=first,hi=last;
 if((top+lo)*240+left<0)lo++;
 if((top+hi-1)*240+left+240>rows*240)hi--;
 if(lo>=hi)return gfx_blit_window(y,height,source,stride,rows,left,top);
 if(lo>first&&!gfx_blit_window(y+first,lo-first,source,stride,rows,left,top+first))return 0;
 if(hi<last&&!gfx_blit_window(y+hi,last-hi,source,stride,rows,left,top+hi))return 0;
 GFX_TILE_TOUCH(0,y+lo,240,y+hi);
 const u8 *in=source+(top+lo)*240+left;
#ifdef GBA_HOST
 volatile u16 *out=pixels+(y+lo)*120;
 for(int i=0;i<(hi-lo)*120;i++)out[i]=(u16)in[2*i]|((u16)in[2*i+1]<<8);
#else
 REG32(0x040000d4)=(u32)in;
 REG32(0x040000d8)=(u32)(pixels+(y+lo)*120);
 REG32(0x040000dc)=0x84000000|(u32)((hi-lo)*60);
 while(REG32(0x040000dc)&0x80000000){}
#endif
 return 1;
}
#if defined(D2_DEN_OF_EVIL) || defined(GBA_HOST)
/* Nearest-neighbour 2x opaque cache window. Each source pixel becomes a
   2x2 block; the caller's framebuffer fill supplies pixels beyond cache edges. */
HOT int gfx_blit_window_2x(int y,int height,const u8 *source,int stride,int rows,int left,int top) {
 if(!source||((uintptr_t)source&3)||stride<=0||(stride&3)||rows<=0||
    y<0||height<=0||(height&1)||height>160||y>160-height)return 0;
 int out_rows=height>>1;
 for(int row=0;row<out_rows;row++) {
  int sy=top+row;if(sy<0||sy>=rows)continue;
  int begin=left<0?-left:0,end=left+120>stride?stride-left:120;
  if(begin>=end||begin>=120||end<=0)continue;
  const u8 *in=source+sy*stride+left+begin;
  int col=begin;
  volatile u16 *out=pixels+(y+row*2)*120+col;
  volatile u16 *out2=out+120;
  for(;col<end;col++,in++,out++,out2++) {
   u16 doubled=*in|((u16)*in<<8);
   *out=doubled;*out2=doubled;
  }
 }
 return 1;
}
#endif
void gfx_end(void) {
    gfx_draw_cycles=gba_clock()-draw_start;
#ifdef GBA_ASYNC_PRESENT_ACTIVE
    /* The page is complete; the VBlank interrupt shows it. */
    flip_pending=1;
    return;
#else
#ifndef GBA_HOST
#if defined(GBA_PRESENT_VBLANK_EPOCH_ACTIVE)
    u32 epoch = present_wait_epoch();
#elif defined(SC64_LATE_TERRAN_STORAGE) || defined(GBA_PRESENT_DEADLINE)
    while (!gba_present_ready(gba_clock()-previous_present,
                              REG16(0x04000006))) {}
#else
    /* Target 30 updates/s without adding a third video frame when drawing
       already consumed more than one 59.73 Hz hardware frame. */
    u32 elapsed=gba_clock()-previous_present;
    vblank();
#endif
#endif
#ifdef SC64_TILE_RENDERER
    if(gfx_tile_on) {
#ifdef SC64_DIAGNOSTIC_TILES
        u32 present_start=gba_clock();
        extern volatile u32 sc64_tile_diag_present,sc64_tile_diag_tiles_out;
        for(int ty=0;ty<20;ty++)for(u32 m=gfx_tile_dirty[ty];m;m&=m-1)sc64_tile_diag_tiles_out++;
#endif
        if(gfx_tile_present_hook)gfx_tile_present_hook();
        gfx_tile_present_tiles();
#ifdef SC64_DIAGNOSTIC_TILES
        sc64_tile_diag_present+=gba_clock()-present_start;
#endif
        front^=1;
#ifdef GBA_HOST
        host_tile_compose(host_rgb[front]);host_rgb_valid[front]=1;
#else
        previous_present=gba_clock();
#endif
        return;
    }
#ifdef GBA_HOST
    host_rgb_valid[front^1]=0;
#endif
#endif
    front^=1;
#ifndef GBA_HOST
    REG16(0x04000000)=0x0404|(front?16:0);
#if defined(GBA_PRESENT_VBLANK_EPOCH_ACTIVE)
    last_flip_epoch = epoch;
#elif defined(SC64_LATE_TERRAN_STORAGE) || defined(GBA_PRESENT_DEADLINE)
    previous_present=gba_clock();
#else
    if(elapsed<280896u)vblank();
    previous_present=gba_clock();
#endif
#endif
#endif
}
HOT void gfx_pixel(int x,int y,u8 c){if((unsigned)x>=240)return;
#ifdef GBA_SCENE_CLIP
 if((unsigned)y-(unsigned)gfx_clip_top>=(unsigned)(gfx_clip_bottom-gfx_clip_top))return;
#else
 if((unsigned)y>=160)return;
#endif
 c=GFX_TILE_COLOR(c);GFX_TILE_TOUCH(x,y,x+1,y+1);
 volatile u16*p=pixels+y*120+(x>>1);u16 old=*p;*p=(x&1)?((old&255)|((u16)c<<8)):((old&0xff00)|c);}
FRONTIER_OPTIONAL_HOT_MODE4(gfx_blit16) void gfx_blit16(int x,int y,const u8 *src) {
 if(!src||x>=240||x<=-16)return;
#ifdef GBA_SCENE_CLIP
 if(y>=gfx_clip_bottom||y+16<=gfx_clip_top)return;
 int top=y<gfx_clip_top?gfx_clip_top-y:0;
 int bottom=y+16>gfx_clip_bottom?gfx_clip_bottom-y:16;
#else
 if(y>=160||y<=-16)return;
 int top=y<0?-y:0,bottom=y+16>160?160-y:16;
#endif
 GFX_TILE_TOUCH(x,y,x+16,y+16);
 if(x>=0&&x<=224&&!(x&3)&&!((uintptr_t)src&3)) {
  for(int row=top;row<bottom;row++) {
   const u32 *s=(const u32*)(src+row*16);
   volatile u32 *d=(volatile u32*)(pixels+(y+row)*120+x/2);
   d[0]=s[0];d[1]=s[1];d[2]=s[2];d[3]=s[3];
  }
 } else if(x>=0&&x<=224&&(x&3)==2&&!((uintptr_t)src&3)) {
  /* Camera offsets are commonly two pixels off a word boundary. Align the
     destination with a leading pixel pair, then join adjacent source words
     so the 12 middle pixels still use aligned 32-bit VRAM stores. */
  for(int row=top;row<bottom;row++) {
   const u32 *s=(const u32*)(src+row*16);
   u32 a=s[0],b=s[1],c=s[2],e=s[3];
   volatile u16 *d=pixels+(y+row)*120+x/2;
   *d++=(u16)a;
   volatile u32 *wide=(volatile u32*)d;
   wide[0]=(a>>16)|(b<<16);
   wide[1]=(b>>16)|(c<<16);
   wide[2]=(c>>16)|(e<<16);
   d=(volatile u16*)(wide+3);
   *d=(u16)(e>>16);
  }
 } else {
  int left=x<0?-x:0,right=x+16>240?240-x:16;
  for(int row=top;row<bottom;row++) {
   int col=left;
   volatile u16 *d=pixels+(y+row)*120+((x+col)>>1);
   if((x+col)&1){*d=(*d&255)|((u16)src[row*16+col]<<8);d++;col++;}
   for(;col+1<right;col+=2)*d++=src[row*16+col]|((u16)src[row*16+col+1]<<8);
   if(col<right)*d=(*d&0xff00)|src[row*16+col];
  }
 }
}
#ifdef SC64_SOFT_FOG
/* Rows [row0,row1) of a 16x16 opaque cell at (x,y), ignoring the scene clip:
 * the caller has already clipped to the rows it may draw. Word stores when the
 * destination and source allow, as gfx_blit16 does, but in ROM. */
void gfx_blit16_rows(int x,int y,const u8 *src,int row0,int row1) {
 if(!src||x>=240||x<=-16||row0<0||row1>16||row0>=row1||y+row0<0||y+row1>160)return;
 GFX_TILE_TOUCH(x,y+row0,x+16,y+row1);
 if(x>=0&&x<=224&&!(x&3)&&!((uintptr_t)src&3)) {
  for(int row=row0;row<row1;row++) {
   const u32 *s=(const u32*)(src+row*16);
   volatile u32 *d=(volatile u32*)(pixels+(y+row)*120+x/2);
   d[0]=s[0];d[1]=s[1];d[2]=s[2];d[3]=s[3];
  }
 } else {
  int left=x<0?-x:0,right=x+16>240?240-x:16;
  for(int row=row0;row<row1;row++) {
   int col=left;
   volatile u16 *d=pixels+(y+row)*120+((x+col)>>1);
   if((x+col)&1){*d=(*d&255)|((u16)src[row*16+col]<<8);d++;col++;}
   for(;col+1<right;col+=2)*d++=src[row*16+col]|((u16)src[row*16+col+1]<<8);
   if(col<right)*d=(*d&0xff00)|src[row*16+col];
  }
 }
}
#endif
#if (defined(GBA_SPRITE_WORDS) || defined(SC64_SHOWCASE_ENABLED)) && \
    !defined(GBA_DISABLE_SPRITE_ROW_WORDS)
#define GBA_SPRITE_ROW_WORDS 1
typedef u16 __attribute__((may_alias)) GbaSpriteHalfword;
static inline void gfx_sprite_store_pair(volatile u16 *dst, u16 pair) {
 if(!pair)return;
 if(!(pair&255u))pair|=*dst&255u;
 else if(pair<256u)pair|=*dst&0xff00u;
 *dst=pair;
}

#ifdef GBA_HOST
typedef u32 __attribute__((may_alias)) GbaSpriteWord;

static inline void gfx_sprite_store_word(volatile u32 *dst, u32 color) {
 if(!color)return;
 /* Remove the borrow matches on nonzero lanes before preserving VRAM. */
 u32 zero=(color-0x01010101u)&~(color|(color<<7))&0x80808080u;
 if(zero)color|=*dst&((zero<<1)-(zero>>7));
 *dst=color;
}
#endif
#endif
FRONTIER_OPTIONAL_HOT(gfx_blit_sprite) void gfx_blit_sprite(int x,int y,int width,int height,const u8 *src) {
 if(!src||width<=0||height<=0||width>256||height>256||x>=240||x+width<=0)return;
#ifdef GBA_SCENE_CLIP
 if(y>=gfx_clip_bottom||y+height<=gfx_clip_top)return;
 int top=y<gfx_clip_top?gfx_clip_top-y:0;
 int bottom=y+height>gfx_clip_bottom?gfx_clip_bottom-y:height;
#else
 if(y>=160||y+height<=0)return;
 int top=y<0?-y:0,bottom=y+height>160?160-y:height;
#endif
 GFX_TILE_TOUCH(x,y,x+width,y+height);
 int left=x<0?-x:0,right=x+width>240?240-x:width;
 for(int row=top;row<bottom;row++) {
  int col=left;const u8*s=src+row*width;
  volatile u16*d=pixels+(y+row)*120+((x+col)>>1);
  if((x+col)&1){if(s[col])*d=(*d&255)|((u16)s[col]<<8);d++;col++;}
#ifdef GBA_SPRITE_ROW_WORDS
  if(!((uintptr_t)(s+col)&1u)) {
   if(col+5<right&&((uintptr_t)d&2u)) {
    gfx_sprite_store_pair(d,*(const GbaSpriteHalfword *)(const void *)(s+col));
    col+=2;
    ++d;
   }
   if(col+3<right&&!((uintptr_t)d&3u)) {
    unsigned halfwords = (uintptr_t)(s+col)&2u;
#ifndef GBA_HOST
    const u8 *q=s+col;
    unsigned remaining=(unsigned)(right-col)>>2;
    col+=(int)(remaining*4);
    /* Load one aligned word or two aligned halfwords. The rest of the
     * loop preserves exactly the zero lanes and advances the same clip. */
    __asm__ volatile(
     "1: cmp %[halfwords], #0\n\t"
     "ldreq r2, [%[src]], #4\n\t"
     "ldrneh r2, [%[src]], #2\n\t"
     "ldrneh r3, [%[src]], #2\n\t"
     "orrne r2, r2, r3, lsl #16\n\t"
     "cmp r2, #0\n\t"
     "beq 2f\n\t"
     "sub r3, r2, %[ones]\n\t"
     "orr ip, r2, r2, lsl #7\n\t"
     "bic r3, r3, ip\n\t"
     "ands r3, r3, %[high]\n\t"
     "movne ip, r3, lsl #1\n\t"
     "subne r3, ip, r3, lsr #7\n\t"
     "ldrne ip, [%[dst]]\n\t"
     "andne ip, ip, r3\n\t"
     "orrne r2, r2, ip\n\t"
     "str r2, [%[dst]]\n"
     "2: add %[dst], %[dst], #4\n\t"
     "subs %[remaining], %[remaining], #1\n\t"
     "bne 1b"
     : [src] "+&r"(q), [dst] "+&r"(d), [remaining] "+&r"(remaining)
     : [halfwords] "r"(halfwords), [ones] "r"(0x01010101u), [high] "r"(0x80808080u)
     : "r2", "r3", "ip", "cc", "memory");
#else
    for(;col+3<right;col+=4,d+=2) {
     const u8 *q=s+col;
     u32 word;
     if(halfwords) {
      const GbaSpriteHalfword *pair=(const GbaSpriteHalfword *)(const void *)q;
      word=pair[0]|((u32)pair[1]<<16);
     } else {
      word=*(const GbaSpriteWord *)(const void *)q;
     }
     gfx_sprite_store_word((volatile u32 *)(void *)d,word);
    }
#endif
   }
  }
#else
#ifdef GBA_SPRITE_WORDS
  /* Advancing both pointers by two preserves their alignment difference. */
  int word_right=(((uintptr_t)d^(uintptr_t)(s+col))&3u)?0:right;
#endif
  for(;col+1<right;col+=2,d++){
#ifdef GBA_SPRITE_WORDS
   /* An aligned quad can use the pixels from its word load even when it
      contains transparent lanes. Detect zero independently in each byte. */
   if(col+3<word_right && !((uintptr_t)d&3u)) {
    u32 pixels32=*(const u32 *)(const void *)(s+col);
    if(pixels32) {
     /* A borrow from a lower byte can mark a byte of value 1 as
        zero. Clear those matches using the original low bits. */
     u32 zero_high=(pixels32-0x01010101u)&~(pixels32|(pixels32<<7))&0x80808080u;
     volatile u32 *dst=(volatile u32 *)(void *)d;
     if(zero_high) {
      u32 preserve=(zero_high<<1)-(zero_high>>7);
      pixels32|=*dst&preserve;
     }
     *dst=pixels32;
    }
    col+=2;
    ++d;
    continue;
   }
#endif
   u8 a=s[col],b=s[col+1];
   if(a&&b)*d=a|((u16)b<<8);
   else if(a)*d=(*d&0xff00)|a;
   else if(b)*d=(*d&255)|((u16)b<<8);
  }
#endif
#ifdef GBA_SPRITE_ROW_WORDS
#ifndef GBA_HOST
  unsigned pairs=(unsigned)(right-col)>>1;
  if(pairs) {
   const u8 *q=s+col;
   col+=(int)(pairs*2);
   /* A pair with only one nonzero byte preserves its other VRAM byte. */
   __asm__ volatile(
    "1: ldrb r2, [%[src]], #1\n\t"
    "ldrb r3, [%[src]], #1\n\t"
    "orrs r2, r2, r3, lsl #8\n\t"
    "beq 2f\n\t"
    "tst r2, #255\n\t"
    "ldreqh r3, [%[dst]]\n\t"
    "andeq r3, r3, #255\n\t"
    "orreq r2, r2, r3\n\t"
    "cmp r2, #255\n\t"
    "ldrlsh r3, [%[dst]]\n\t"
    "bicls r3, r3, #255\n\t"
    "orrls r2, r2, r3\n\t"
    "strh r2, [%[dst]]\n"
    "2: add %[dst], %[dst], #2\n\t"
    "subs %[pairs], %[pairs], #1\n\t"
    "bne 1b"
    : [src] "+&r"(q), [dst] "+&r"(d), [pairs] "+&r"(pairs)
    :
    : "r2", "r3", "cc", "memory");
  }
#else
  for(;col+1<right;col+=2,++d)
   gfx_sprite_store_pair(d,(u16)(s[col]|((u16)s[col+1]<<8)));
#endif
#endif
  if(col<right&&s[col])*d=(*d&0xff00)|s[col];
 }
}
/* dst[i] = src[n-1-i]. Source art lives in ROM, so the aligned middle is read
 * a word at a time from the end. Showcase runs it from IWRAM. */
#if defined(GBA_MAPPED_BLIT_IWRAM) && !defined(GBA_HOST)
HOT
#endif
void gfx_reverse_bytes(u8 *dst,const u8 *src,unsigned n) {
 typedef u32 __attribute__((may_alias)) word;
 const u8 *s=src+n;
 while(n&&((uintptr_t)s&3u)){*dst++=*--s;--n;}
 for(;n>=4;n-=4,dst+=4) {
  s-=4;
  u32 w=*(const word*)(const void*)s;
  dst[0]=(u8)(w>>24);dst[1]=(u8)(w>>16);dst[2]=(u8)(w>>8);dst[3]=(u8)w;
 }
 while(n){*dst++=*--s;--n;}
}
/* Keep this optional compositor in ROM: prepared profiles have little spare
 * IWRAM. Showcase, which draws many source weapon effects and has room, opts
 * into IWRAM with GBA_MAPPED_BLIT_IWRAM. Mode-4 VRAM requires halfword
 * stores, including odd clipped edges. */
#if defined(GBA_MAPPED_BLIT_IWRAM) && !defined(GBA_HOST)
HOT
#endif
void gfx_blit_sprite_mapped(int x,int y,int width,int height,const u8 *src,
                            const u8 *lookup,unsigned rows) {
 if(!src||!lookup||!rows||rows>255||width<=0||height<=0||width>256||height>256||
    x>=240||x<=-width)return;
#ifdef GBA_SCENE_CLIP
 int clip_top=gfx_clip_top,clip_bottom=gfx_clip_bottom;
#else
 int clip_top=0,clip_bottom=160;
#endif
 if(y>=clip_bottom||y<=clip_top-height)return;
 int top=y<clip_top?clip_top-y:0;
 int bottom=y>clip_bottom-height?clip_bottom-y:height;
 int left=x<0?-x:0,right=x>240-width?240-x:width;
 for(int row=top;row<bottom;++row) {
  const u8 *s=src+row*width;
  int col=left;
  volatile u16 *d=pixels+(y+row)*120+((x+col)>>1);
  if((x+col)&1) {
   unsigned a=s[col];
   if(a&&a<=rows) {u16 old=*d;*d=(old&255)|((u16)lookup[(a-1)*256+(old>>8)]<<8);}
   ++col;++d;
  }
  for(;col+1<right;col+=2,++d) {
   unsigned a=s[col],b=s[col+1];
   if((a&&a<=rows)||(b&&b<=rows)) {
    u16 old=*d;
    u8 lo=(u8)old,hi=(u8)(old>>8);
    if(a&&a<=rows)lo=lookup[(a-1)*256+lo];
    if(b&&b<=rows)hi=lookup[(b-1)*256+hi];
    *d=(u16)(lo|((u16)hi<<8));
   }
  }
  if(col<right) {
   unsigned a=s[col];
   if(a&&a<=rows) {u16 old=*d;*d=(old&0xff00)|lookup[(a-1)*256+(old&255)];}
  }
 }
}
#if defined(SC64_UNIT_WORD_SPRITES) || defined(SC_FRONTIER_PACKED_ACTORS)
/* Phase-aligned four-pixel raster for prepacked unit frames.
 * Transparent lanes are zero-padded at frame edges. */
#ifdef SC_FRONTIER_PACKED_ACTORS
/* The raster of a frame whose fields gfx_blit_sprite_words() accepts. */
static inline __attribute__((always_inline)) void
gfx_blit_sprite_words_valid(int x,int y,const GbaSpriteWordFrame *frame) {
 if(x>=240||x<=-(int)frame->width||y>=160||y<=-(int)frame->height)return;
#else
HOT void gfx_blit_sprite_words(int x,int y,const GbaSpriteWordFrame *frame) {
 if(!frame||!frame->width||!frame->height||frame->width>256||
    frame->height>256||x>=240||x<=-(int)frame->width||
    y>=160||y<=-(int)frame->height)return;
 if(!frame->phase_words[0]||!frame->phase_words[1]||
    !frame->phase_words[2]||!frame->phase_words[3])return;
#endif
#ifdef SC64_UNIT_WORD_SPRITE_DIAGNOSTICS
 ++gfx_sprite_words_calls;
#endif
 int width=frame->width,height=frame->height;
#ifdef GBA_SCENE_CLIP
 if(y>=gfx_clip_bottom||y<=gfx_clip_top-height)return;
 int top=y<gfx_clip_top?gfx_clip_top-y:0;
 int bottom=y+height>gfx_clip_bottom?gfx_clip_bottom-y:height;
#else
 int top=y<0?-y:0;
 int bottom=y+height>160?160-y:height;
#endif
 int left=x<0?0:x,right=x+width>240?240:x+width;
 if(left>=right||top>=bottom)return;
 int phase=(unsigned)x&3u;
 int origin=x-phase;
 int first=left&~3,last=(right+3)&~3;
 int groups=(phase+width+3)/4;
 /* Integer row addresses keep the terminal increment valid at clipped edges. */
 uintptr_t src_row=(uintptr_t)(frame->phase_words[phase]+top*groups*2+(first-origin)/4*2);
 uintptr_t dst_row=(uintptr_t)(pixels+(y+top)*120+first/2);
#ifndef GBA_HOST
 unsigned count=(unsigned)(last-first)>>2;
#endif
 typedef u32 __attribute__((may_alias)) word;
#if defined(SC_FRONTIER_PACKED_ACTORS) && !defined(GBA_HOST)
 /* Branch into the suffix that draws the visible groups. The last group
  * is one word before end, including when the sprite was clipped. */
 if(count <= 4) {
  /* Every row enters the same suffix, so its address is taken once: each
   * group is eight instructions, and the row loop jumps back to it. The
   * last group is one word before end. A clipped sprite skips the source
   * groups its rows leave out. */
  const u32 *src=(const u32 *)src_row;
  volatile word *end=(volatile word *)dst_row + count;
  unsigned rows=(unsigned)(bottom-top);
  unsigned skip=(unsigned)(groups-(int)count)*2u*sizeof(u32);
  unsigned entry=4u-count;
  __asm__ volatile(
   /* lr holds the entry group's address; no stack or call is involved. */
   "adr lr, 1f\n\t"
   "add lr, lr, %[entry], lsl #5\n\t"
   "bx lr\n"
   "1:\n\t"
   ".irp group,1,2,3,4\n\t"
   "ldmia %[src]!, {r2, r3}\n\t"
   "cmp r3, #0\n\t"
   "beq 9f\n\t"
   "cmn r3, #1\n\t"
   "ldrne ip, [%[end], #-(20 - 4 * \\group)]\n\t"
   "bicne ip, ip, r3\n\t"
   "orrne r2, r2, ip\n\t"
   "str r2, [%[end], #-(20 - 4 * \\group)]\n"
   "9:\n\t"
   ".endr\n\t"
   "add %[end], %[end], #240\n\t"
   "add %[src], %[src], %[skip]\n\t"
   "subs %[rows], %[rows], #1\n\t"
   "bxne lr"
   : [src] "+&r"(src), [end] "+&r"(end), [rows] "+&r"(rows)
   : [skip] "r"(skip), [entry] "r"(entry)
   : "r2", "r3", "ip", "lr", "cc", "memory");
  return;
 }
#endif
 for(int dy=top;dy<bottom;dy++) {
  volatile word *dst=(volatile word *)dst_row;
  const u32 *src=(const u32 *)src_row;
#ifndef GBA_HOST
  /* Load the packed word and opacity mask together. Read VRAM only
   * for mixed groups. */
  unsigned remaining=count;
  __asm__ volatile(
   "1: ldmia %[src]!, {r2, r3}\n\t"
   "cmp r3, #0\n\t"
   "beq 2f\n\t"
   "cmn r3, #1\n\t"
   "ldrne ip, [%[dst]]\n\t"
   "bicne ip, ip, r3\n\t"
   "orrne r2, r2, ip\n\t"
   "str r2, [%[dst]]\n"
   "2: add %[dst], %[dst], #4\n\t"
   "subs %[count], %[count], #1\n\t"
   "bne 1b"
   : [src] "+&r"(src), [dst] "+&r"(dst), [count] "+&r"(remaining)
   :
   : "r2", "r3", "ip", "cc", "memory");
#else
  for(int dx=first;dx<last;dx+=4,dst++,src+=2) {
   u32 mask=src[1];
   if(!mask)continue;
   u32 color=src[0];
   if(mask==0xffffffffu)*dst=color;
   else *dst=(*dst&~mask)|color;
  }
#endif
  src_row+=groups*2*sizeof(u32);
  dst_row+=240;
 }
}
#ifdef SC_FRONTIER_PACKED_ACTORS
HOT void gfx_blit_sprite_words(int x,int y,const GbaSpriteWordFrame *frame) {
 if(!frame||!frame->width||!frame->height||frame->width>256||frame->height>256)return;
 if(!frame->phase_words[0]||!frame->phase_words[1]||
    !frame->phase_words[2]||!frame->phase_words[3])return;
 gfx_blit_sprite_words_valid(x,y,frame);
}
/* The Frontier bodies are constant frames that meet those checks
 * (frontier_body_words.h asserts their sizes), so they skip the reads. */
HOT void gfx_blit_body_words(int x,int y,const GbaSpriteWordFrame *frame) {
 gfx_blit_sprite_words_valid(x,y,frame);
}
#endif
#endif
#if defined(D2_DEN_OF_EVIL) || defined(GBA_HOST)
/* Transparent nearest-neighbour 2x sprite expansion for the Den scene. */
HOT void gfx_blit_sprite_2x(int x,int y,int width,int height,const u8 *src) {
 if(!src||width<=0||height<=0||width>256||height>256||x>=240||y>=160||x+width*2<=0||y+height*2<=0)return;
 int top=y<0?(-y)/2:0,bottom=(y+height*2>160)?(160-y+1)/2:height;
 int left=x<0?(-x)/2:0,right=(x+width*2>240)?(240-x+1)/2:width;
 if(bottom>height)bottom=height;
 if(right>width)right=width;
 for(int row=top;row<bottom;row++) {
  const u8 *s=src+row*width;
  for(int col=left;col<right;col++)if(s[col]) {
   u8 c=s[col];int dx=x+col*2,dy=y+row*2;
   for(int yy=0;yy<2;yy++)if((unsigned)(dy+yy)<160
#ifdef GBA_SCENE_CLIP
                              &&dy+yy>=gfx_clip_top&&dy+yy<gfx_clip_bottom
#endif
                              ) {
    volatile u16 *d=pixels+(dy+yy)*120;
    if(dx>=0&&dx+1<240&&!(dx&1))d[dx>>1]=c|((u16)c<<8);
    else {if(dx>=0&&dx<240)gfx_pixel(dx,dy+yy,c);if(dx+1>=0&&dx+1<240)gfx_pixel(dx+1,dy+yy,c);}
   }
  }
 }
}
#endif
#ifdef SC64_UNIT_FACING
/* gfx_blit_sprite with each source row mirrored horizontally. */
void gfx_blit_sprite_hflip(int x,int y,int width,int height,const u8 *src) {
 if(!src||width<=0||height<=0||width>256||height>256||x>=240||x+width<=0)return;
#ifdef GBA_SCENE_CLIP
 if(y>=gfx_clip_bottom||y+height<=gfx_clip_top)return;
 int top=y<gfx_clip_top?gfx_clip_top-y:0;
 int bottom=y+height>gfx_clip_bottom?gfx_clip_bottom-y:height;
#else
 if(y>=160||y+height<=0)return;
 int top=y<0?-y:0,bottom=y+height>160?160-y:height;
#endif
 int left=x<0?-x:0,right=x+width>240?240-x:width;
 for(int row=top;row<bottom;row++) {
  const u8*s=src+row*width+width-1;
  int col=left;
  volatile u16*d=pixels+(y+row)*120+((x+col)>>1);
  if((x+col)&1){u8 a=s[-col];if(a)*d=(*d&255)|((u16)a<<8);d++;col++;}
  for(;col+1<right;col+=2,d++){
   u8 a=s[-col],b=s[-(col+1)];
   if(a&&b)*d=a|((u16)b<<8);
   else if(a)*d=(*d&0xff00)|a;
   else if(b)*d=(*d&255)|((u16)b<<8);
  }
  if(col<right){u8 a=s[-col];if(a)*d=(*d&0xff00)|a;}
 }
}
#endif
HOT void gfx_rect(int x,int y,int w,int h,u8 color) {
    if(w<=0||h<=0||x>=240||x+w<=0)return;
#ifdef GBA_SCENE_CLIP
    if(y>=gfx_clip_bottom||y+h<=gfx_clip_top)return;
    if(y<gfx_clip_top){h-=gfx_clip_top-y;y=gfx_clip_top;}
    if(y+h>gfx_clip_bottom)h=gfx_clip_bottom-y;
    if(h<=0)return;
#else
    if(y>=160||y+h<=0)return;
#endif
    if(x<0){w+=x;x=0;}
#ifndef GBA_SCENE_CLIP
    if(y<0){h+=y;y=0;}
#endif
    if(x+w>240)w=240-x;
#ifndef GBA_SCENE_CLIP
    if(y+h>160)h=160-y;
#endif
    color=GFX_TILE_COLOR(color);
    GFX_TILE_TOUCH(x,y,x+w,y+h);
    const u16 pair=color|((u16)color<<8);
    const u32 quad=(u32)pair|((u32)pair<<16);
    for(int row=y;row<y+h;row++) {
        int left=w,xx=x;
        volatile u16 *dst=pixels+row*120+(xx>>1);
        if(xx&1){*dst=(*dst&255)|((u16)color<<8);dst++;left--;xx++;}
        if((xx&2)&&left>=2){*dst++=pair;left-=2;}
        volatile u32 *wide=(volatile u32*)dst;
        while(left>=16){wide[0]=quad;wide[1]=quad;wide[2]=quad;wide[3]=quad;wide+=4;left-=16;}
        while(left>=4){*wide++=quad;left-=4;}
        dst=(volatile u16*)wide;
        if(left>=2){*dst++=pair;left-=2;}
        if(left)*dst=(*dst&0xff00)|color;
    }
}

static inline void gfx_outline_span(volatile u16 *row,int y,int left,int right,u16 color)
{
    (void)y;
    if (left < 0) left = 0;
    if (right > 240) right = 240;
    if (left >= right) return;
    GFX_TILE_TOUCH(left, y, right, y + 1);
    volatile u16 *dst = row + (left >> 1);
    if (left & 1) {
        *dst = (*dst & 255u) | (color & 0xff00u);
        ++dst;
        ++left;
    }
    for (; left + 2 <= right; left += 2) *dst++ = color;
    if (left < right) *dst = (*dst & 0xff00u) | (u8)color;
}

static void gfx_outline_symmetric(int x, int y, const u8 *half, int ry, u16 pair)
{
    volatile u16 *above = pixels + y * 120;
    volatile u16 *below = above;
    int outer = half[0], inner = half[1] + 1;
    if (inner > outer) inner = outer;
    gfx_outline_span(above, y, x - outer, x - inner + 1, pair);
    gfx_outline_span(above, y, x + inner, x + outer + 1, pair);
    for (int dy = 1; dy < ry; ++dy) {
        above -= 120;
        below += 120;
        outer = half[dy];
        inner = half[dy + 1] + 1;
        int left = x - outer, right = x + outer;
        if (inner >= outer) {
            GFX_TILE_TOUCH(left, y - dy, left + 1, y - dy + 1);
            GFX_TILE_TOUCH(right, y - dy, right + 1, y - dy + 1);
            GFX_TILE_TOUCH(left, y + dy, left + 1, y + dy + 1);
            GFX_TILE_TOUCH(right, y + dy, right + 1, y + dy + 1);
            unsigned shift = (left & 1) * 8;
            unsigned keep = 0xffffu ^ (255u << shift);
            unsigned ink = (unsigned)(u8)pair << shift;
            int first = left >> 1;
            int last = first + outer;
            above[first] = (above[first] & keep) | ink;
            above[last] = (above[last] & keep) | ink;
            below[first] = (below[first] & keep) | ink;
            below[last] = (below[last] & keep) | ink;
            continue;
        }
        gfx_outline_span(above, y - dy, left, x - inner + 1, pair);
        gfx_outline_span(above, y - dy, x + inner, right + 1, pair);
        gfx_outline_span(below, y + dy, left, x - inner + 1, pair);
        gfx_outline_span(below, y + dy, x + inner, right + 1, pair);
    }
    outer = half[ry];
    gfx_outline_span(above - 120, y - ry, x - outer, x + outer + 1, pair);
    gfx_outline_span(below + 120, y + ry, x - outer, x + outer + 1, pair);
}

/* Draw a full unobstructed outline with one clipping pass. The center
 * half width bounds the other rows, including the two flat ends. */
void gfx_ellipse_outline_rows(int x,int y,const u8 *half,int ry,int top,int bottom,u8 color)
{
#ifdef GBA_SCENE_CLIP
    if (top < gfx_clip_top) top = gfx_clip_top;
    if (bottom > gfx_clip_bottom) bottom = gfx_clip_bottom;
#else
    if (top < 0) top = 0;
    if (bottom > 160) bottom = 160;
#endif
    if (top < y - ry) top = y - ry;
    if (bottom > y + ry + 1) bottom = y + ry + 1;
    if (top >= bottom) return;
    color = GFX_TILE_COLOR(color);
    const u16 pair = color | ((u16)color << 8);
    if (ry > 0 && top == y - ry && bottom == y + ry + 1 &&
        x >= half[0] && x + half[0] < 240) {
        gfx_outline_symmetric(x, y, half, ry, pair);
        return;
    }
    volatile u16 *row = pixels + top * 120;
    for (int py = top; py < bottom; ++py, row += 120) {
        int dy = py < y ? y - py : py - y;
        int outer = half[dy];
        if (dy == ry) {
            gfx_outline_span(row, py, x - outer, x + outer + 1, pair);
        } else {
            int inner = half[dy + 1] + 1;
            if (inner >= outer) {
                int left = x - outer;
                int right = x + outer;
                if (left >= 0 && right < 240) {
                    /* Both outline pixels occupy the same halfword lane. */
                    GFX_TILE_TOUCH(left, py, left + 1, py + 1);
                    GFX_TILE_TOUCH(right, py, right + 1, py + 1);
                    volatile u16 *first = row + (left >> 1);
                    volatile u16 *last = first + outer;
                    unsigned shift = (left & 1) * 8;
                    unsigned keep = 0xffffu ^ (255u << shift);
                    unsigned ink = (unsigned)color << shift;
                    *first = (*first & keep) | ink;
                    *last = (*last & keep) | ink;
                    continue;
                }
                inner = outer;
            }
            gfx_outline_span(row, py, x - outer, x - inner + 1, pair);
            gfx_outline_span(row, py, x + inner, x + outer + 1, pair);
        }
    }
}

#ifdef SC_ORIGINAL_SKIRMISH
static inline void frontier_ring_pixel(volatile u16 *row, int x, u16 pair)
{
    unsigned shift = (unsigned)(x & 1) * 8u;
    unsigned ink = 255u << shift;
    volatile u16 *dst = row + (x >> 1);
    *dst = (*dst & ~ink) | (pair & ink);
}

static inline void frontier_ring_pair(volatile u16 *row, int x, u16 pair)
{
    if (x & 1) {
        frontier_ring_pixel(row, x, pair);
        frontier_ring_pixel(row, x + 1, pair);
    } else row[x >> 1] = pair;
}

static inline void frontier_ring_cap(volatile u16 *row, int x, u16 pair)
{
    unsigned edge = (unsigned)(x & 1);
    frontier_ring_pixel(row, x + 4 * (int)(1 - edge), pair);
    volatile u16 *dst = row + ((x + (int)edge) >> 1);
    dst[0] = pair;
    dst[1] = pair;
}

HOT void gfx_frontier_unit_ring(int x, int y, u8 color)
{
    int top = 12, bottom = 120;
#ifdef GBA_SCENE_CLIP
    if (top < gfx_clip_top) top = gfx_clip_top;
    if (bottom > gfx_clip_bottom) bottom = gfx_clip_bottom;
#endif
    if (x < 5 || x > 234 || y - 3 < top || y + 3 >= bottom) {
        static const u8 half[4] = {5, 4, 4, 2};
        gfx_ellipse_outline_rows(x, y, half, 3, top, bottom, color);
        return;
    }

    /* Interior outline has a five-pixel cap, two two-pixel shoulders,
     * and two separated points on each of the middle three rows. */
    u16 pair = color | ((u16)color << 8);
    volatile u16 *mid = pixels + y * 120;
    frontier_ring_pixel(mid, x - 5, pair);
    frontier_ring_pixel(mid, x + 5, pair);
    for (int sign = -1; sign <= 1; sign += 2) {
        frontier_ring_pixel(mid + sign * 120, x - 4, pair);
        frontier_ring_pixel(mid + sign * 120, x + 4, pair);
        frontier_ring_pair(mid + sign * 240, x - 4, pair);
        frontier_ring_pair(mid + sign * 240, x + 3, pair);
        frontier_ring_cap(mid + sign * 360, x - 2, pair);
    }
}
#endif

#ifdef SC_FRONTIER_PACKED_ACTORS
#include "frontier_vital_words.h"
/* The caller admits only fully visible 13-by-4 unit bars. A black
 * border uses the same opaque footprint as the two packed shade rows. */
HOT void gfx_frontier_unit_vitals(int x, int y, unsigned band, unsigned fill)
{
    unsigned phase = (unsigned)x & 3u;
    unsigned offset = phase * 8;
    u32 keep_left = (1u << offset) - 1u;
    u32 keep_right = phase == 3 ? 0 : UINT32_MAX << (8 + offset);
    typedef u32 __attribute__((may_alias)) word;
    volatile word *dst = (volatile word *)(pixels + y * 120 + (x & ~3) / 2);
    const u32 (*rows)[4][4] = frontier_vital_words[band][fill];
    dst[0] &= keep_left;
    dst[1] = 0;
    dst[2] = 0;
    dst[3] &= keep_right;
    for (unsigned row = 0; row < 2; ++row) {
        dst += 60;
        const u32 *words = rows[row][phase];
        dst[0] = (dst[0] & keep_left) | words[0];
        dst[1] = words[1];
        dst[2] = words[2];
        dst[3] = (dst[3] & keep_right) | words[3];
    }
    dst += 60;
    dst[0] &= keep_left;
    dst[1] = 0;
    dst[2] = 0;
    dst[3] &= keep_right;
}
#endif

#ifdef SC_ORIGINAL_SKIRMISH
/* The fixed ring cut to the scene rows, from ROM: the rows the fast path
 * would refuse at the top and bottom of the field. Each row holds the same
 * pixels as in the whole ring; x must leave the ring horizontally whole.
 * FRONTIER_ROM keeps link-time optimization from inlining this rare path
 * into the IWRAM unit pass. */
FRONTIER_ROM void gfx_frontier_unit_ring_rows(int x, int y, u8 color)
{
    int top = 12, bottom = 120;
#ifdef GBA_SCENE_CLIP
    if (top < gfx_clip_top) top = gfx_clip_top;
    if (bottom > gfx_clip_bottom) bottom = gfx_clip_bottom;
#endif
    if (x < 5 || x > 234) {
        static const u8 half[4] = {5, 4, 4, 2};
        gfx_ellipse_outline_rows(x, y, half, 3, top, bottom, color);
        return;
    }
    u16 pair = color | ((u16)color << 8);
    volatile u16 *mid = pixels + y * 120;
    if (y >= top && y < bottom) {
        frontier_ring_pixel(mid, x - 5, pair);
        frontier_ring_pixel(mid, x + 5, pair);
    }
    for (int sign = -1; sign <= 1; sign += 2) {
        if (y + sign >= top && y + sign < bottom) {
            frontier_ring_pixel(mid + sign * 120, x - 4, pair);
            frontier_ring_pixel(mid + sign * 120, x + 4, pair);
        }
        if (y + 2 * sign >= top && y + 2 * sign < bottom) {
            frontier_ring_pair(mid + sign * 240, x - 4, pair);
            frontier_ring_pair(mid + sign * 240, x + 3, pair);
        }
        if (y + 3 * sign >= top && y + 3 * sign < bottom)
            frontier_ring_cap(mid + sign * 360, x - 2, pair);
    }
}
#endif

#ifdef SC_FRONTIER_PACKED_ACTORS
/* The packed meter cut to the scene rows, from ROM, for bars the fast
 * path refuses at the top and bottom of the field. 6 <= x + 6 < 240. */
void gfx_frontier_unit_vitals_rows(int x, int y, unsigned band, unsigned fill)
{
    int top = 0, bottom = 160;
#ifdef GBA_SCENE_CLIP
    top = gfx_clip_top;
    bottom = gfx_clip_bottom;
#endif
    unsigned phase = (unsigned)x & 3u;
    unsigned offset = phase * 8;
    u32 keep_left = (1u << offset) - 1u;
    u32 keep_right = phase == 3 ? 0 : UINT32_MAX << (8 + offset);
    typedef u32 __attribute__((may_alias)) word;
    const u32 (*rows)[4][4] = frontier_vital_words[band][fill];
    for (int row = 0; row < 4; ++row) {
        if (y + row < top || y + row >= bottom) continue;
        volatile word *dst = (volatile word *)(pixels + (y + row) * 120 + (x & ~3) / 2);
        if (row == 0 || row == 3) {
            dst[0] &= keep_left;
            dst[1] = 0;
            dst[2] = 0;
            dst[3] &= keep_right;
        } else {
            const u32 *words = rows[row - 1][phase];
            dst[0] = (dst[0] & keep_left) | words[0];
            dst[1] = words[1];
            dst[2] = words[2];
            dst[3] = (dst[3] & keep_right) | words[3];
        }
    }
}
#endif


/* Three two-pixel stores repeat a three-pixel cell without a divider test
 * for each pixel. The phase is measured from the unclipped meter origin. */
static inline void gfx_meter_span(volatile u16 *row, int origin, int left, int right,
                                  u8 divider, u8 shade)
{
    if (left >= right) return;
    unsigned phase = (unsigned)(left - origin) % 3u;
    volatile u16 *dst = row + (left >> 1);
    if (left & 1) {
        u8 pixel = phase ? shade : divider;
        *dst = (*dst & 255u) | ((u16)pixel << 8);
        ++dst;
        ++left;
        phase = phase == 2 ? 0 : phase + 1;
    }
    const u16 pairs[3] = {
        divider | ((u16)shade << 8),
        shade | ((u16)shade << 8),
        shade | ((u16)divider << 8),
    };
    u16 first = pairs[phase];
    u16 second = pairs[phase == 0 ? 2 : phase - 1];
    u16 third = pairs[phase == 2 ? 0 : phase + 1];
    for (; left + 6 <= right; left += 6) {
        dst[0] = first;
        dst[1] = second;
        dst[2] = third;
        dst += 3;
    }
    if (left + 2 <= right) {
        *dst++ = first;
        left += 2;
        first = second;
        second = third;
    }
    if (left + 2 <= right) {
        *dst++ = first;
        left += 2;
        first = second;
    }
    if (left < right) *dst = (*dst & 0xff00u) | (u8)first;
}

void gfx_meter_row(int x,int y,int width,int fill,u8 filled,u8 empty)
{
    if (width <= 0 || x >= 240 || x + width <= 0) return;
#ifdef GBA_SCENE_CLIP
    if (y < gfx_clip_top || y >= gfx_clip_bottom) return;
#else
    if ((unsigned)y >= 160) return;
#endif
    int left = x < 0 ? 0 : x;
    int right = x + width > 240 ? 240 : x + width;
    int middle = x + fill;
    if (middle < left) middle = left;
    if (middle > right) middle = right;
    GFX_TILE_TOUCH(left, y, right, y + 1);
    volatile u16 *row = pixels + y * 120;
    const u8 divider = GFX_TILE_COLOR(C_BLACK);
    gfx_meter_span(row, x, left, middle, divider, GFX_TILE_COLOR(filled));
    gfx_meter_span(row, x, middle, right, divider, GFX_TILE_COLOR(empty));
}

#ifdef SC_FRONTIER_TERRAIN_BANDS
/* Copy a completed 240-pixel scanline into consecutive framebuffer rows. */
FRONTIER_HOT void gfx_repeat_scanline(int y, int height, const u32 *source)
{
    if (!source || y < 0 || height < 1 || height > 160 || y > 160 - height) return;
#ifdef GBA_SCENE_CLIP
    int bottom = y + height;
    if (bottom > gfx_clip_bottom) bottom = gfx_clip_bottom;
    if (y < gfx_clip_top) y = gfx_clip_top;
    height = bottom - y;
#endif
    volatile u16 *row = pixels + y * 120;
#ifdef GBA_HOST
    for (int i = 0; i < height; ++i, row += 120) {
        for (int x = 0; x < 120; ++x)
            row[x] = (u16)(source[x / 2] >> ((x & 1) * 16));
    }
#else
    if (height <= 0) return;
    /* Column by column: load eight words of the scanline once and store
     * them to every row, then the last four. A word store to VRAM costs
     * what the DMA's write costs, without its source read or its setup. */
    const u32 *src = source;
    volatile u16 *dst = row;
    __asm__ volatile(
        "mov r3, #7\n"
        "1: ldmia %[src]!, {r4-r11}\n\t"
        "mov ip, %[dst]\n\t"
        "mov lr, %[height]\n"
        "2: stmia ip, {r4-r11}\n\t"
        "add ip, ip, #240\n\t"
        "subs lr, lr, #1\n\t"
        "bne 2b\n\t"
        "add %[dst], %[dst], #32\n\t"
        "subs r3, r3, #1\n\t"
        "bne 1b\n\t"
        "ldmia %[src], {r4-r7}\n"
        "3: stmia %[dst], {r4-r7}\n\t"
        "add %[dst], %[dst], #240\n\t"
        "subs %[height], %[height], #1\n\t"
        "bne 3b"
        : [src] "+&r"(src), [dst] "+&r"(dst), [height] "+&r"(height)
        :
        : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "ip", "lr", "cc", "memory");
#endif
}
#endif

void gfx_fill_rows(int y, int height, u8 color)
{
#if defined(GBA_HOST)
    gfx_rect(0, y, 240, height, color);
#else
#ifdef SC64_TILE_RENDERER
    if (gfx_tile_on) {
        gfx_rect(0, y, 240, height, color);
        return;
    }
#endif
#ifdef GBA_SCENE_CLIP
    int top = gfx_clip_top, bottom = gfx_clip_bottom;
#else
    int top = 0, bottom = 160;
#endif
    if (height <= 0 || y >= bottom || y + height <= top) return;
    int end = y + height < bottom ? y + height : bottom;
    if (y < top) y = top;
    if (y >= end) return;

    /* Like the other synchronous Mode 4 transfers, use aligned words and
     * keep the fixed source on the stack through DMA completion. */
    volatile u32 fill = (u32)color * 0x01010101u;
    REG32(0x040000d4) = (u32)&fill;
    REG32(0x040000d8) = (u32)(pixels + y * 120);
    REG32(0x040000dc) = 0x85000000u | (u32)((end - y) * 60);
    while (REG32(0x040000dc) & 0x80000000u) {}
#endif
}

#if defined(GBA_SHAPES_ROM_ARM) && !defined(GBA_HOST)
#define SHAPE_HOT __attribute__((long_call,target("arm")))
#else
#define SHAPE_HOT HOT
#endif
#if defined(SC_ORIGINAL_SKIRMISH) && !defined(GBA_HOST) && !defined(GBA_SHAPES_ROM_ARM)
#define SHAPE_RARE FRONTIER_ROM
#else
#define SHAPE_RARE SHAPE_HOT
#endif
/* Clip the vertical edges together. Their row loop stays in ROM to
 * preserve the shared IWRAM shape budget, except on the Frontier
 * cartridges, whose selection frames and HUD boxes draw it every frame. */
static void FRONTIER_HOT __attribute__((noinline))
gfx_frame_sides(int x0, int x1, int y, int height, u8 color)
{
#ifdef GBA_SCENE_CLIP
    int top = gfx_clip_top, bottom = gfx_clip_bottom;
#else
    int top = 0, bottom = 160;
#endif
    if (height <= 0 || y >= bottom || y + height <= top) return;
    int end = y + height < bottom ? y + height : bottom;
    if (y < top) y = top;
    if (y >= end) return;

    int draw_left = (unsigned)x0 < 240u;
    int draw_right = (unsigned)x1 < 240u;
    if (!draw_left && !draw_right) return;
    color = GFX_TILE_COLOR(color);
    if (draw_left) GFX_TILE_TOUCH(x0, y, x0 + 1, end);
    if (draw_right) GFX_TILE_TOUCH(x1, y, x1 + 1, end);

    unsigned left_mask = (x0 & 1) ? 0x00ffu : 0xff00u;
    unsigned right_mask = (x1 & 1) ? 0x00ffu : 0xff00u;
    unsigned left_color = (x0 & 1) ? (unsigned)color << 8 : color;
    unsigned right_color = (x1 & 1) ? (unsigned)color << 8 : color;
    unsigned left_column = (unsigned)x0 >> 1;
    unsigned right_column = (unsigned)x1 >> 1;
    volatile u16 *row = pixels + y * 120;
    int rows = end - y;
    /* One pointer per edge and a counted loop: the ROM loop no longer
     * retests either edge or rebuilds its address on each row. Within a
     * row the left edge is still written first. */
    if (draw_left && draw_right) {
        volatile u16 *left = row + left_column, *right = row + right_column;
        do {
            *left = (u16)((*left & left_mask) | left_color);
            *right = (u16)((*right & right_mask) | right_color);
            left += 120;
            right += 120;
        } while (--rows);
        return;
    }
    if (!draw_left) {
        left_column = right_column;
        left_mask = right_mask;
        left_color = right_color;
    }
    row += left_column;
    do {
        *row = (u16)((*row & left_mask) | left_color);
        row += 120;
    } while (--rows);
}

SHAPE_RARE void gfx_frame(int x, int y, int width, int height, u8 color)
{
    gfx_rect(x, y, width, 1, color);
    gfx_rect(x, y + height - 1, width, 1, color);
    gfx_frame_sides(x, x + width - 1, y, height, color);
}
int absi(int x){return x<0?-x:x;}
int clampi(int x,int lo,int hi){return x<lo?lo:(x>hi?hi:x);}
SHAPE_RARE void gfx_line(int x0,int y0,int x1,int y1,u8 c){
#ifdef GBA_SHAPES_ROM_ARM
 if(y0==y1){
    if((unsigned)y0>=160)return;
    int lo=x0<x1?x0:x1,hi=x0<x1?x1:x0;
    if(hi<0||lo>=240)return;
    if(lo<0)lo=0;
    if(hi>239)hi=239;
    gfx_rect(lo,y0,hi-lo+1,1,c);return;
 }
 if(x0==x1){
    if((unsigned)x0>=240)return;
    int lo=y0<y1?y0:y1,hi=y0<y1?y1:y0;
    if(hi<0||lo>=160)return;
    if(lo<0)lo=0;
    if(hi>159)hi=159;
    gfx_rect(x0,lo,1,hi-lo+1,c);return;
 }
#endif
 int dx=absi(x1-x0),sx=x0<x1?1:-1,dy=-absi(y1-y0),sy=y0<y1?1:-1,err=dx+dy;for(;;){gfx_pixel(x0,y0,c);if(x0==x1&&y0==y1)break;int e=2*err;if(e>=dy){err+=dy;x0+=sx;}if(e<=dx){err+=dx;y0+=sy;}}}
#if (defined(SC64_P3_RUNTIME) && defined(SC64_VISIBILITY_SPANS)) || defined(SC64_T4_RUNTIME) || defined(SC64_Z5_CONSUME_ENABLED)
/* These imported profiles render from source sprites and do not call this
 * fallback. Keep it in ROM to reserve IWRAM for visibility updates. */
void gfx_circle(int x,int y,int r,u8 c){if(r<0||r>240)return;for(int yy=-r;yy<=r;yy++)for(int xx=-r;xx<=r;xx++)if(xx*xx+yy*yy<=r*r)gfx_pixel(x+xx,y+yy,c);}
#else
FRONTIER_OPTIONAL_HOT(gfx_circle) void gfx_circle(int x,int y,int r,u8 c){if(r<0||r>240)return;for(int yy=-r;yy<=r;yy++)for(int xx=-r;xx<=r;xx++)if(xx*xx+yy*yy<=r*r)gfx_pixel(x+xx,y+yy,c);}
#endif
/* Small diamonds fit eight half-widths in one word. Compute their exact
 * row spans at compile time and keep larger radii on the scalar path. */
#define DIAMOND_NIBBLE(x, y, row) (((u32)(((x) * (row) / (y)) & 15u)) << (4u * (row)))
#define DIAMOND_WORD(x, y) (DIAMOND_NIBBLE(x, y, 1) | DIAMOND_NIBBLE(x, y, 2) | \
    DIAMOND_NIBBLE(x, y, 3) | DIAMOND_NIBBLE(x, y, 4) | DIAMOND_NIBBLE(x, y, 5) | \
    DIAMOND_NIBBLE(x, y, 6) | DIAMOND_NIBBLE(x, y, 7))
#define DIAMOND_ROW(y) { DIAMOND_WORD(0, y), DIAMOND_WORD(1, y), DIAMOND_WORD(2, y), \
    DIAMOND_WORD(3, y), DIAMOND_WORD(4, y), DIAMOND_WORD(5, y), DIAMOND_WORD(6, y), \
    DIAMOND_WORD(7, y), DIAMOND_WORD(8, y), DIAMOND_WORD(9, y), DIAMOND_WORD(10, y), \
    DIAMOND_WORD(11, y), DIAMOND_WORD(12, y), DIAMOND_WORD(13, y), DIAMOND_WORD(14, y), \
    DIAMOND_WORD(15, y) }
static const u32 gfx_diamond_spans[7][16] = {
    DIAMOND_ROW(1), DIAMOND_ROW(2), DIAMOND_ROW(3), DIAMOND_ROW(4),
    DIAMOND_ROW(5), DIAMOND_ROW(6), DIAMOND_ROW(7)
};
#undef DIAMOND_ROW
#undef DIAMOND_WORD
#undef DIAMOND_NIBBLE

#if !defined(GBA_DIAMOND_ROM) && !defined(GBA_HOST)
__attribute__((section(".iwram"),long_call,target("thumb"),optimize("Os")))
#endif
void gfx_diamond(int x,int y,int rx,int ry,u8 color) {
#ifdef GBA_SCENE_CLIP
    const int clip_top = gfx_clip_top, clip_bottom = gfx_clip_bottom;
#else
    const int clip_top = 0, clip_bottom = 160;
#endif
    if ((unsigned)rx > 480u || (unsigned)ry > 320u ||
        x < -rx || x >= 240 + rx || y < -ry || y >= 160 + ry) return;
    if (!ry) {
        gfx_rect(x-rx,y,rx*2+1,1,color);
        return;
    }
    color = GFX_TILE_COLOR(color);
    GFX_TILE_TOUCH(x-rx,y-ry,x+rx+1,y+ry+1);
    int top = y - ry, bottom = y + ry + 1;
    if (top < clip_top) top = clip_top;
    if (bottom > clip_bottom) bottom = clip_bottom;

    const u32 spans = (rx < 16 && ry <= 7) ? gfx_diamond_spans[ry - 1][rx] : 0;
    const u16 pair = color | ((u16)color << 8);
    for (int row = top; row < bottom; ++row) {
        int span = ry - absi(row - y);
        int half;
        if (spans) half = (int)((spans >> (4u * (unsigned)span)) & 15u);
        else if (rx == ry) half = span;
        else if (rx == 2 * ry) half = span * 2;
        else half = rx * span / ry;
        int left = x - half, right = x + half;
        if (right < 0 || left >= 240) continue;
        if (left < 0) left = 0;
        if (right > 239) right = 239;
        volatile u16 *dst = pixels + row * 120 + (left >> 1);
        if (left & 1) {
            *dst = (*dst & 255) | ((u16)color << 8);
            ++dst;
            ++left;
        }
        for (; left + 1 <= right; left += 2) *dst++ = pair;
        if (left <= right) *dst = (*dst & 0xff00) | color;
    }
}
static const u8 font[96][7]={
 [33]={14,17,17,31,17,17,17},
 [34]={30,17,17,30,17,17,30},
 [35]={15,16,16,16,16,16,15},
 [36]={30,17,17,17,17,17,30},
 [37]={31,16,16,30,16,16,31},
 [38]={31,16,16,30,16,16,16},
 [39]={15,16,16,23,17,17,15},
 [40]={17,17,17,31,17,17,17},
 [41]={31,4,4,4,4,4,31},
 [42]={7,2,2,2,18,18,12},
 [43]={17,18,20,24,20,18,17},
 [44]={16,16,16,16,16,16,31},
 [45]={17,27,21,21,17,17,17},
 [46]={17,25,25,21,19,19,17},
 [47]={14,17,17,17,17,17,14},
 [48]={30,17,17,30,16,16,16},
 [49]={14,17,17,17,21,18,13},
 [50]={30,17,17,30,20,18,17},
 [51]={15,16,16,14,1,1,30},
 [52]={31,4,4,4,4,4,4},
 [53]={17,17,17,17,17,17,14},
 [54]={17,17,17,17,17,10,4},
 [55]={17,17,17,21,21,21,10},
 [56]={17,17,10,4,10,17,17},
 [57]={17,17,10,4,4,4,4},
 [58]={31,1,2,4,8,16,31},
 [16]={14,17,19,21,25,17,14},
 [17]={4,12,4,4,4,4,14},
 [18]={14,17,1,2,4,8,31},
 [19]={30,1,1,14,1,1,30},
 [20]={2,6,10,18,31,2,2},
 [21]={31,16,16,30,1,1,30},
 [22]={14,16,16,30,17,17,14},
 [23]={31,1,2,4,8,8,8},
 [24]={14,17,17,14,17,17,14},
 [25]={14,17,17,15,1,1,14},
 [26]={0,4,4,0,4,4,0},
 [15]={1,2,2,4,8,8,16},
 [13]={0,0,0,31,0,0,0},
 [11]={0,4,4,31,4,4,0},
 [14]={0,0,0,0,0,6,6},
 [12]={0,0,0,0,6,6,4},
 [1]={4,4,4,4,4,0,4},
 [31]={14,17,1,2,4,0,4},
 [29]={0,0,31,0,31,0,0},
 [59]={14,8,8,8,8,8,14},
 [61]={14,2,2,2,2,2,14},
 [8]={2,4,8,8,8,4,2},
 [9]={8,4,2,2,2,4,8},
 [5]={25,26,2,4,8,11,19},
 [30]={16,8,4,2,4,8,16},
 [28]={1,2,4,8,4,2,1},
 [10]={0,21,14,31,14,21,0},
 [63]={0,0,0,0,0,0,31},
 [7]={4,4,0,0,0,0,0},
};

static __attribute__((noinline)) void glyph_row_clipped(int x,int y,u8 bits,u8 color) {
#ifdef GBA_SCENE_CLIP
    if ((unsigned)y-(unsigned)gfx_clip_top>=(unsigned)(gfx_clip_bottom-gfx_clip_top)) return;
#else
    if ((unsigned)y>=160) return;
#endif
    int col=0;
    /* Start on a halfword boundary, then update pairs with a single store. */
    if (x%2) {
        int px=x;
        if ((unsigned)px<240 && (bits&16)) {
            volatile u16 *dst=pixels+y*120+(px>>1);
            *dst=(*dst&255)|((u16)color<<8);
        }
        col=1;
    }
    for (;col+1<5;col+=2) {
        int px=x+col;
        if ((unsigned)px>=240 || px+1>=240) continue;
        int first=(bits&(16>>col))!=0;
        int second=(bits&(16>>(col+1)))!=0;
        if (!first&&!second) continue;
        volatile u16 *dst=pixels+y*120+(px>>1);
        if (first&&second) *dst=color|((u16)color<<8);
        else if (first) *dst=(*dst&0xff00)|color;
        else *dst=(*dst&255)|((u16)color<<8);
    }
    if (col<5) {
        int px=x+col;
        if ((unsigned)px<240 && (bits&(16>>col))) {
            volatile u16 *dst=pixels+y*120+(px>>1);
            *dst=(*dst&0xff00)|color;
        }
    }
}
HOT void gfx_text(int x, int y, const char *text, u8 color)
{
    int origin = x;
#ifdef SC64_TILE_RENDERER
    if (gfx_tile_on) {
        color = GFX_TILE_COLOR(color);
        int width = 0, height = 1, line = 0;
        for (const char *ch = text; *ch; ++ch) {
            if (*ch == '\n') {
                ++height;
                line = 0;
            } else if (++line > width) {
                width = line;
            }
        }
        gfx_tile_touch(x, y, x + width * 6, y + (height - 1) * 9 + 7);
    }
#endif
    for (; *text; ++text) {
        u8 ch = (u8)*text;
        if (ch == '\n') {
            x = origin;
            y += 9;
            continue;
        }
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        /* A space advances and is included in tile coverage. */
        if (ch > 32 && ch < 128 && x > -6 && x < 240) {
            const u8 *glyph = font[ch - 32];
#ifdef GBA_SCENE_CLIP
            int top = gfx_clip_top, bottom = gfx_clip_bottom;
#else
            int top = 0, bottom = 160;
#endif
            if ((unsigned)x <= 235 && y >= top && y <= bottom - 7) {
                volatile u16 *dst = pixels + y * 120 + (x >> 1);
                int odd = x & 1;
                u16 both = color | ((u16)color << 8);
                for (int row = 0; row < 7; ++row) {
                    if (row) dst += 120;
                    u8 bits = glyph[row];
                    /* Odd starts have one unpaired column on the left. */
                    if (odd) {
                        if (bits & 16) dst[0] = (dst[0] & 255) | ((u16)color << 8);
                        bits <<= 1;
                    }
                    for (int pair = 0; pair < 2; ++pair) {
                        int mask = (bits >> (3 - pair * 2)) & 3;
                        volatile u16 *word = dst + pair + odd;
                        if (mask == 3) *word = both;
                        else if (mask == 2) *word = (*word & 0xff00) | color;
                        else if (mask == 1) *word = (*word & 255) | ((u16)color << 8);
                    }
                    if (!odd && (bits & 1)) dst[2] = (dst[2] & 0xff00) | color;
                }
            } else {
                for (int row = 0; row < 7; ++row)
                    glyph_row_clipped(x, y + row, glyph[row], color);
            }
        }
        x += 6;
    }
}

#if defined(SC64_ZP_FULL_STORAGE) || defined(GBA_SCENE_CLIP)
/* Later campaign actors need the hot-code reserve; number formatting can
 * run from ROM while glyph drawing stays in IWRAM. Scene clipping also uses
 * this cold formatter placement to stay within the canonical IWRAM reserve. */
void gfx_num(
#else
HOT void gfx_num(
#endif
int x,int y,int n,u8 c){char b[12];int i=0;u32 v;if(n<0){gfx_text(x,y,"-",c);x+=6;v=0u-(u32)n;}else v=(u32)n;do{b[i++]='0'+v%10;v/=10;}while(v&&i<11);for(int j=0;j<i;j++){char z[2]={b[i-j-1],0};gfx_text(x+j*6,y,z,c);}}
#if (defined(SC64_ZP_CAMPAIGN_STORAGE) && defined(SC64_TARGET_OCCUPANCY)) || defined(SC_ORIGINAL_SKIRMISH)
/* Reserve IWRAM for the expanded actor targeting loop in this profile.
 * Frontier draws a few bars per frame and spends the bytes on its actor loop. */
void gfx_bar(
#else
HOT void gfx_bar(
#endif
int x,int y,int w,int h,int v,int max,u8 c,u8 empty){
    if(max<=0||v<=0){gfx_rect(x,y,w,h,empty);return;}
    /* A full bar is just the foreground rectangle; the empty fill is entirely
       covered, so skip both the overdraw and the old width multiplication. */
    if(v>=max){gfx_rect(x,y,w,h,c);return;}
    gfx_rect(x,y,w,h,empty);
    gfx_rect(x,y,w*clampi(v,0,max)/max,h,c);
}
u32 rng_next(u32*s){u32 x=*s;if(!x)x=0x6d2b79f5u;x^=x<<13;x^=x>>17;x^=x<<5;*s=x;return x;}
static u32 hash_bytes(const u8*p,u32 n){u32 h=2166136261u;while(n--){h^=*p++;h*=16777619u;}return h;}
#ifdef GBA_HOST
#define SRAM_BASE host_save
#elif defined(SC_FRONTIER_PACING_PROBE)
/* The standalone probe never addresses cartridge SRAM. */
extern u8 frontier_pacing_save[32768];
#define SRAM_BASE frontier_pacing_save
#else
#define SRAM_BASE ((u8*)0x0e000000)
#endif
static void sram_put32(volatile u8*p,u32 v){for(int i=0;i<4;i++)p[i]=(u8)(v>>(8*i));}
static u32 sram_get32(volatile const u8*p){u32 v=0;for(int i=0;i<4;i++)v|=(u32)p[i]<<(8*i);return v;}
/* Two alternating 16 KiB records preserve the previous save if power is
   lost during a write. Commit the tag last; a checksum covers the payload. */
#define SAVE_SLOT_SIZE 16384u
#define SAVE_PAYLOAD_MAX (SAVE_SLOT_SIZE-16u)
#ifdef SC_FRONTIER_FACTION
#include "frontier_campaign_save.h"
#endif
/* A zero len accepts any stored payload length; slot alternation and the
   sequence clock are shared by every record with the same tag. */
static int valid_record(volatile const u8 *p,u32 len,u32 tag) {
    u32 stored=sram_get32(p+4);
    if(sram_get32(p)!=tag||!stored||stored>SAVE_PAYLOAD_MAX||(len&&stored!=len)||
       !sram_get32(p+12))return 0;
    u32 h=2166136261u;
    for(u32 i=0;i<stored;i++){h^=p[16+i];h*=16777619u;}
    return h==sram_get32(p+8);
}
static int newest_record(u32 len,u32 tag) {
    volatile const u8 *base=(volatile const u8*)SRAM_BASE;
    int a=valid_record(base,len,tag),b=valid_record(base+SAVE_SLOT_SIZE,len,tag);
    if(!a&&!b)return -1;
    if(!a)return 1;
    if(!b)return 0;
    return (s32)(sram_get32(base+SAVE_SLOT_SIZE+12)-sram_get32(base+12))>0?1:0;
}
void save_write(const void *data,u32 len,u32 tag) {
    if(!len||len>SAVE_PAYLOAD_MAX||!tag)return;
    volatile u8 *base=(volatile u8*)SRAM_BASE;
    int newest=newest_record(0,tag);
    u32 sequence=newest<0?1:sram_get32(base+newest*SAVE_SLOT_SIZE+12)+1;
    if(!sequence)sequence=1;
    volatile u8 *p=base+(newest==0?SAVE_SLOT_SIZE:0);
    const u8 *src=data;
    sram_put32(p,0);
    sram_put32(p+4,len);
    sram_put32(p+8,hash_bytes(src,len));
    sram_put32(p+12,sequence);
    for(u32 i=0;i<len;i++)p[16+i]=src[i];
    sram_put32(p,tag);
}
#ifdef SC64_SHARED_TRANSPORT
/* The normal journal protocol, with a short trailer held outside its large
 * shared save scratch. Both spans are covered by one checksum and tag. */
int save_write_parts(const void *data,u32 len,const void *tail,u32 tail_len,u32 tag) {
    if(!data||!tail||!len||!tail_len||len>SAVE_PAYLOAD_MAX||
       tail_len>SAVE_PAYLOAD_MAX-len||!tag)return 0;
    const u8 *a=data,*b=tail;u32 h=2166136261u;
    for(u32 i=0;i<len;i++){h^=a[i];h*=16777619u;}
    for(u32 i=0;i<tail_len;i++){h^=b[i];h*=16777619u;}
    volatile u8 *base=(volatile u8*)SRAM_BASE;
    int newest=newest_record(0,tag);
    u32 seq=newest<0?1:sram_get32(base+newest*SAVE_SLOT_SIZE+12)+1;
    if(!seq)seq=1;
    volatile u8 *p=base+(newest==0?SAVE_SLOT_SIZE:0);
    sram_put32(p,0);sram_put32(p+4,len+tail_len);sram_put32(p+8,h);sram_put32(p+12,seq);
    for(u32 i=0;i<len;i++)p[16+i]=a[i];
    for(u32 i=0;i<tail_len;i++)p[16+len+i]=b[i];
    sram_put32(p,tag);return 1;
}
int save_read_parts(void *data,u32 len,void *tail,u32 tail_len,u32 tag) {
    if(!data||!tail||!len||!tail_len||len>SAVE_PAYLOAD_MAX||
       tail_len>SAVE_PAYLOAD_MAX-len||!tag)return 0;
    int newest=newest_record(len+tail_len,tag);if(newest<0)return 0;
    volatile const u8 *p=(volatile const u8*)SRAM_BASE+newest*SAVE_SLOT_SIZE+16;
    u8 *a=data,*b=tail;
    for(u32 i=0;i<len;i++)a[i]=p[i];
    for(u32 i=0;i<tail_len;i++)b[i]=p[len+i];
    return 1;
}
#endif

/* Preserve the newest readable predecessor when writing the first record of
 * a new format. Tags share the same physical two-slot SRAM journal. */
void save_write_migrating(const void *data,u32 len,u32 tag,u32 legacy_len,u32 legacy_tag) {
    if(len>SAVE_PAYLOAD_MAX||legacy_len>SAVE_PAYLOAD_MAX||!tag||!legacy_tag)return;
    volatile u8 *base=(volatile u8*)SRAM_BASE;
    int current=newest_record(0,tag), legacy=newest_record(legacy_len,legacy_tag), newest;
    if(current<0)newest=legacy;
    else if(legacy<0)newest=current;
    else newest=(s32)(sram_get32(base+current*SAVE_SLOT_SIZE+12)-
                      sram_get32(base+legacy*SAVE_SLOT_SIZE+12))>0?current:legacy;
    u32 sequence=newest<0?1:sram_get32(base+newest*SAVE_SLOT_SIZE+12)+1;
    if(!sequence)sequence=1;
    volatile u8 *p=base+(newest==0?SAVE_SLOT_SIZE:0);
    const u8 *src=data;
    sram_put32(p,0);sram_put32(p+4,len);sram_put32(p+8,hash_bytes(src,len));
    sram_put32(p+12,sequence);
    for(u32 i=0;i<len;i++)p[16+i]=src[i];
    sram_put32(p,tag);
}
/* An incompatible experimental record may share a tag. It must not displace
 * the readable legacy predecessor during the first committed feature write. */
void save_write_migrating_feature(const void *data,u32 len,u32 tag,u32 legacy_tag,
                                  u32 marker_offset,u32 marker_mask,u32 marker_value) {
    volatile u8 *base=(volatile u8*)SRAM_BASE;
    int current=-1, legacy, newest;
    if (!len || len>SAVE_PAYLOAD_MAX || !tag || !legacy_tag ||
        marker_offset>SAVE_PAYLOAD_MAX-4u) return;
    for (int i=0;i<2;++i) {
        volatile const u8 *p=base+i*SAVE_SLOT_SIZE;
        if (!valid_record(p,0,tag) || sram_get32(p+4)<marker_offset+4u ||
            (sram_get32(p+16+marker_offset)&marker_mask)!=marker_value) continue;
        if (current<0 || (s32)(sram_get32(p+12)-
            sram_get32(base+current*SAVE_SLOT_SIZE+12))>0) current=i;
    }
    legacy=newest_record(0,legacy_tag);
    if(current<0)newest=legacy;
    else if(legacy<0)newest=current;
    else newest=(s32)(sram_get32(base+current*SAVE_SLOT_SIZE+12)-
                      sram_get32(base+legacy*SAVE_SLOT_SIZE+12))>0?current:legacy;
    u32 sequence=newest<0?1:sram_get32(base+newest*SAVE_SLOT_SIZE+12)+1;
    if(!sequence)sequence=1;
    volatile u8 *p=base+(newest==0?SAVE_SLOT_SIZE:0);
    const u8 *src=data;
    sram_put32(p,0);sram_put32(p+4,len);sram_put32(p+8,hash_bytes(src,len));
    sram_put32(p+12,sequence);
    for(u32 i=0;i<len;i++)p[16+i]=src[i];
    sram_put32(p,tag);
}

int save_read(void *data,u32 len,u32 tag) {
    if(len>SAVE_PAYLOAD_MAX||!tag)return 0;
    int newest=newest_record(len,tag);
    if(newest<0)return 0;
    volatile const u8 *src=(volatile const u8*)SRAM_BASE+newest*SAVE_SLOT_SIZE+16;
    u8 *dst=data;
    for(u32 i=0;i<len;i++)dst[i]=src[i];
    return 1;
}
/* Newest valid record for tag, whatever its length, if it fits capacity. */
int save_read_latest(void *data,u32 capacity,u32 tag,u32 *len) {
    if(!tag||!len)return 0;
    int newest=newest_record(0,tag);
    if(newest<0)return 0;
    volatile const u8 *p=(volatile const u8*)SRAM_BASE+newest*SAVE_SLOT_SIZE;
    u32 stored=sram_get32(p+4);
    if(stored>capacity)return 0;
    u8 *dst=data;
    for(u32 i=0;i<stored;i++)dst[i]=p[16+i];
    *len=stored;
    return 1;
}
#if defined(SC64_SCARAB_RUNTIME) || defined(SC64_SHARED_HP_REGEN) || defined(SC64_WORKER_CARGO_KIND) || defined(SC64_MINERAL_FIFO)
#ifdef SC64_SHARED_HP_REGEN
/* SRAM tag stores are bytewise. A nonzero high byte commits this namespace;
 * clear it before changing any other byte and restore it only after the
 * complete record. Partial tags remain retryable, not unrelated records. */
#define SAVE_VALIDATED_TAG_VALID(tag) (((tag)&0xff000000u)!=0)
#if defined(GBA_HOST) && defined(GBA_SAVE_TAG_STORE_TEST)
#define SAVE_VALIDATED_TAG_BYTE(p,i,value) GBA_SAVE_TAG_STORE_TEST(p,i,(u8)(value))
#else
#define SAVE_VALIDATED_TAG_BYTE(p,i,value) ((p)[i]=(u8)(value))
#endif
static void save_validated_invalidate(volatile u8 *p) {
    SAVE_VALIDATED_TAG_BYTE(p,3,0); SAVE_VALIDATED_TAG_BYTE(p,0,0);
    SAVE_VALIDATED_TAG_BYTE(p,1,0); SAVE_VALIDATED_TAG_BYTE(p,2,0);
}
static void save_validated_commit_tag(volatile u8 *p,u32 tag) {
    SAVE_VALIDATED_TAG_BYTE(p,0,tag); SAVE_VALIDATED_TAG_BYTE(p,1,tag>>8);
    SAVE_VALIDATED_TAG_BYTE(p,2,tag>>16); SAVE_VALIDATED_TAG_BYTE(p,3,tag>>24);
}
#define SAVE_VALIDATED_INVALIDATE(p) save_validated_invalidate(p)
#define SAVE_VALIDATED_COMMIT_TAG(p,tag) save_validated_commit_tag(p,tag)
#else
#define SAVE_VALIDATED_TAG_VALID(tag) ((tag)!=0)
#define SAVE_VALIDATED_INVALIDATE(p) sram_put32(p,0)
#define SAVE_VALIDATED_COMMIT_TAG(p,tag) sram_put32(p,tag)
#endif
#define SAVE_VALIDATED_IS_COMMITTED(p,tag) \
    (SAVE_VALIDATED_TAG_VALID(tag)&&valid_record(p,0,tag))
#ifdef SC64_DIAGNOSTIC_SAVE_VALIDATE
static int save_profile_validator(GbaSaveValidator validate,const void *scratch,
        u32 len,u32 tag,void *context,int slot) {
    u32 start=gba_clock();
    int accepted=validate(scratch,len,tag,context);
    sc64_diagnostic_save_validate(0,slot,gba_clock()-start,tag,len,accepted);
    return accepted;
}
#define SAVE_PROFILE_VALIDATE() save_profile_validator(validate,scratch,len,tag,context,slot)
#else
#define SAVE_PROFILE_VALIDATE() validate(scratch,len,tag,context)
#endif
int save_select_validated(void *scratch,u32 capacity,const u32 *tags,unsigned tag_count,
                          GbaSaveValidator validate,void *context,GbaSaveSelection *selection) {
    volatile const u8 *base=(volatile const u8*)SRAM_BASE;
    GbaSaveSelection best={0,0,0,0,-1};
    if(!scratch||!capacity||!tags||!tag_count||tag_count>GBA_SAVE_MAX_ACCEPTED_TAGS||!validate||!selection)return 0;
    for(unsigned i=0;i<tag_count;i++) {
        if(!SAVE_VALIDATED_TAG_VALID(tags[i]))return 0;
        for(unsigned j=0;j<i;j++)if(tags[i]==tags[j])return 0;
    }
    for(int slot=0;slot<2;slot++) {
        volatile const u8 *p=base+(unsigned)slot*SAVE_SLOT_SIZE;
        u32 tag=sram_get32(p),len=sram_get32(p+4),seq=sram_get32(p+12);int allowed=0;
        for(unsigned i=0;i<tag_count;i++)if(tags[i]==tag)allowed=1;
        if(!allowed||len>capacity||!valid_record(p,0,tag))continue;
        for(u32 i=0;i<len;i++)((u8*)scratch)[i]=p[16+i];
        if(!SAVE_PROFILE_VALIDATE())continue;
        if(best.slot>=0 && seq-best.sequence==0x80000000u)return 0;
        if(best.slot<0||(s32)(seq-best.sequence)>0)
            best=(GbaSaveSelection){tag,len,seq,sram_get32(p+8),slot};
    }
    if(best.slot<0)return 0;
    volatile const u8 *p=base+(unsigned)best.slot*SAVE_SLOT_SIZE;
    if(!valid_record(p,best.length,best.tag)||sram_get32(p+12)!=best.sequence||
       sram_get32(p+8)!=best.checksum)return 0;
    for(u32 i=0;i<best.length;i++)((u8*)scratch)[i]=p[16+i];
    *selection=best;return 1;
}
#undef SAVE_PROFILE_VALIDATE

/* Return -1 on a changed snapshot, 0 for semantic rejection, 1 for a prepared
 * candidate. The header comparison precedes the copy; the selected original
 * record's full checksum is checked again after preparation. */
static int save_prepare_selection(void *scratch,const GbaSaveSelection *row,
                                   GbaSaveValidator prepare,void *context) {
    volatile const u8 *p=(volatile const u8*)SRAM_BASE+(unsigned)row->slot*SAVE_SLOT_SIZE;
    if(sram_get32(p)!=row->tag || sram_get32(p+4)!=row->length ||
       sram_get32(p+8)!=row->checksum || sram_get32(p+12)!=row->sequence)return -1;
    for(u32 i=0;i<row->length;i++)((u8*)scratch)[i]=p[16+i];
#ifdef SC64_DIAGNOSTIC_SAVE_VALIDATE
    return save_profile_validator(prepare,scratch,row->length,row->tag,context,row->slot)!=0;
#else
    return prepare(scratch,row->length,row->tag,context)!=0;
#endif
}

int save_select_prepared(void *scratch,u32 capacity,const u32 *tags,unsigned tag_count,
                         GbaSaveValidator prepare,void *context,GbaSaveSelection *selection) {
    volatile const u8 *base=(volatile const u8*)SRAM_BASE;
    GbaSaveSelection rows[2];unsigned count=0;int winner=-1;
    if(!scratch||!capacity||!tags||!tag_count||tag_count>GBA_SAVE_MAX_ACCEPTED_TAGS||!prepare||!selection)return 0;
    for(unsigned i=0;i<tag_count;i++) {
        if(!SAVE_VALIDATED_TAG_VALID(tags[i]))return 0;
        for(unsigned j=0;j<i;j++)if(tags[i]==tags[j])return 0;
    }
    for(int slot=0;slot<2;slot++) {
        volatile const u8 *p=base+(unsigned)slot*SAVE_SLOT_SIZE;
        u32 tag=sram_get32(p),len=sram_get32(p+4),seq=sram_get32(p+12);int allowed=0;
        for(unsigned i=0;i<tag_count;i++)if(tags[i]==tag)allowed=1;
        if(!allowed||len>capacity||!valid_record(p,0,tag))continue;
        rows[count++]=(GbaSaveSelection){tag,len,seq,sram_get32(p+8),slot};
    }
    if(!count)return 0;
    int ambiguous=count==2 && rows[1].sequence-rows[0].sequence==0x80000000u;
    if(count==2 && !ambiguous && (s32)(rows[1].sequence-rows[0].sequence)>0) {
        GbaSaveSelection swap=rows[0];rows[0]=rows[1];rows[1]=swap;
    }
    for(unsigned i=0;i<count;i++) {
        int accepted=save_prepare_selection(scratch,&rows[i],prepare,context);
        if(accepted<0)return 0;
        if(!accepted)continue;
        if(winner>=0)return 0; /* Both half-range candidates are semantically valid. */
        winner=(int)i;
        if(!ambiguous)break;
    }
    if(winner<0)return 0;
    /* Only the half-range fallback may have inspected a rejected candidate
     * after the winner. Rebuild that winner's scratch and context in that case. */
    if(ambiguous && winner==0 &&
       save_prepare_selection(scratch,&rows[0],prepare,context)!=1)return 0;
    GbaSaveSelection best=rows[winner];
    volatile const u8 *p=base+(unsigned)best.slot*SAVE_SLOT_SIZE;
    if(!valid_record(p,best.length,best.tag)||sram_get32(p+12)!=best.sequence||
       sram_get32(p+8)!=best.checksum)return 0;
    *selection=best;return 1;
}

int save_select_transaction(void *scratch,u32 capacity,const u32 *tags,unsigned tag_count,
                            GbaSaveValidator prepare,GbaSaveCommit commit,void *context,
                            GbaSaveSelection *selection) {
    GbaSaveSelection chosen;
    if(!commit || !selection ||
       !save_select_validated(scratch,capacity,tags,tag_count,prepare,context,&chosen))return 0;
    if(!prepare(scratch,chosen.length,chosen.tag,context))return 0;
    commit(context);
    *selection=chosen;
    return 1;
}
int save_write_selected(const void *data,u32 len,u32 tag,const GbaSaveSelection *previous,
                        const u32 *tags,unsigned tag_count) {
    volatile u8 *base=(volatile u8*)SRAM_BASE;
    int new_allowed=0,old_allowed=0;
    if(!data||!len||len>SAVE_PAYLOAD_MAX||!SAVE_VALIDATED_TAG_VALID(tag)||!previous||!tags||!tag_count||tag_count>GBA_SAVE_MAX_ACCEPTED_TAGS||
       previous->slot<0||previous->slot>1||!previous->tag||!previous->length||!previous->sequence)return 0;
    for(unsigned i=0;i<tag_count;i++) {
        if(!SAVE_VALIDATED_TAG_VALID(tags[i]))return 0;
        for(unsigned j=0;j<i;j++)if(tags[i]==tags[j])return 0;
        if(tags[i]==tag)new_allowed=1;
        if(tags[i]==previous->tag)old_allowed=1;
    }
    if(!new_allowed||!old_allowed)return 0;
    volatile const u8 *old=base+(unsigned)previous->slot*SAVE_SLOT_SIZE;
    if(!valid_record(old,previous->length,previous->tag)||sram_get32(old+12)!=previous->sequence||
       sram_get32(old+8)!=previous->checksum)return 0;
    volatile u8 *p=base+(unsigned)(1-previous->slot)*SAVE_SLOT_SIZE;
    u32 other=sram_get32(p);int other_allowed=0;
    for(unsigned i=0;i<tag_count;i++)if(tags[i]==other)other_allowed=1;
    if(!other_allowed && SAVE_VALIDATED_IS_COMMITTED(p,other))return 0;
    u32 sequence=previous->sequence+1;if(!sequence)sequence=1;
    const u8 *src=data;
    SAVE_VALIDATED_INVALIDATE(p);sram_put32(p+4,len);sram_put32(p+8,hash_bytes(src,len));sram_put32(p+12,sequence);
    for(u32 i=0;i<len;i++)p[16+i]=src[i];
    SAVE_VALIDATED_COMMIT_TAG(p,tag);return 1;
}
int save_write_first(const void *data,u32 len,u32 tag) {
    volatile u8 *base=(volatile u8*)SRAM_BASE;
    if(!data||!len||len>SAVE_PAYLOAD_MAX||!SAVE_VALIDATED_TAG_VALID(tag))return 0;
    for(unsigned slot=0;slot<2;slot++) {
        volatile const u8 *p=base+slot*SAVE_SLOT_SIZE;u32 existing=sram_get32(p);
        if(SAVE_VALIDATED_IS_COMMITTED(p,existing))return 0;
    }
    const u8 *src=data;volatile u8 *p=base;
    SAVE_VALIDATED_INVALIDATE(p);sram_put32(p+4,len);sram_put32(p+8,hash_bytes(src,len));sram_put32(p+12,1);
    for(u32 i=0;i<len;i++)p[16+i]=src[i];
    SAVE_VALIDATED_COMMIT_TAG(p,tag);return 1;
}
#ifdef SC64_SHARED_HP_REGEN
static u32 save_parts_checksum(const u8 *a,u32 len,const u8 *b,u32 tail_len) {
    u32 h=2166136261u;
    for(u32 i=0;i<len;i++){h^=a[i];h*=16777619u;}
    for(u32 i=0;i<tail_len;i++){h^=b[i];h*=16777619u;}
    return h;
}
static void save_parts_commit(volatile u8 *p,const u8 *a,u32 len,
                               const u8 *b,u32 tail_len,u32 tag,u32 sequence) {
    u32 checksum=save_parts_checksum(a,len,b,tail_len);
    SAVE_VALIDATED_INVALIDATE(p);sram_put32(p+4,len+tail_len);
    sram_put32(p+8,checksum);sram_put32(p+12,sequence);
    for(u32 i=0;i<len;i++)p[16+i]=a[i];
    for(u32 i=0;i<tail_len;i++)p[16+len+i]=b[i];
    SAVE_VALIDATED_COMMIT_TAG(p,tag);
}
int save_write_parts_selected(const void *data,u32 len,const void *tail,u32 tail_len,
                              u32 tag,const GbaSaveSelection *previous,
                              const u32 *tags,unsigned tag_count) {
    volatile u8 *base=(volatile u8*)SRAM_BASE;
    int new_allowed=0,old_allowed=0;
    if(!data||!tail||!len||!tail_len||len>SAVE_PAYLOAD_MAX||tail_len>SAVE_PAYLOAD_MAX-len||
       !SAVE_VALIDATED_TAG_VALID(tag)||!previous||!tags||!tag_count||tag_count>GBA_SAVE_MAX_ACCEPTED_TAGS||previous->slot<0||previous->slot>1||
       !previous->tag||!previous->length||!previous->sequence)return 0;
    for(unsigned i=0;i<tag_count;i++) {
        if(!SAVE_VALIDATED_TAG_VALID(tags[i]))return 0;
        for(unsigned j=0;j<i;j++)if(tags[i]==tags[j])return 0;
        if(tags[i]==tag)new_allowed=1;
        if(tags[i]==previous->tag)old_allowed=1;
    }
    if(!new_allowed||!old_allowed)return 0;
    volatile const u8 *old=base+(unsigned)previous->slot*SAVE_SLOT_SIZE;
    if(!valid_record(old,previous->length,previous->tag)||sram_get32(old+12)!=previous->sequence||
       sram_get32(old+8)!=previous->checksum)return 0;
    volatile u8 *p=base+(unsigned)(1-previous->slot)*SAVE_SLOT_SIZE;
    u32 other=sram_get32(p);int other_allowed=0;
    for(unsigned i=0;i<tag_count;i++)if(tags[i]==other)other_allowed=1;
    if(!other_allowed&&SAVE_VALIDATED_IS_COMMITTED(p,other))return 0;
    u32 sequence=previous->sequence+1;if(!sequence)sequence=1;
    save_parts_commit(p,data,len,tail,tail_len,tag,sequence);
    return 1;
}
int save_write_parts_first(const void *data,u32 len,const void *tail,u32 tail_len,u32 tag) {
    volatile u8 *base=(volatile u8*)SRAM_BASE;
    if(!data||!tail||!len||!tail_len||len>SAVE_PAYLOAD_MAX||tail_len>SAVE_PAYLOAD_MAX-len||!SAVE_VALIDATED_TAG_VALID(tag))return 0;
    for(unsigned slot=0;slot<2;slot++) {
        volatile const u8 *p=base+slot*SAVE_SLOT_SIZE;u32 existing=sram_get32(p);
        if(SAVE_VALIDATED_IS_COMMITTED(p,existing))return 0;
    }
    save_parts_commit(base,data,len,tail,tail_len,tag,1);
    return 1;
}
#endif
#undef SAVE_VALIDATED_TAG_VALID
#undef SAVE_VALIDATED_INVALIDATE
#undef SAVE_VALIDATED_COMMIT_TAG
#undef SAVE_VALIDATED_IS_COMMITTED
#undef SAVE_VALIDATED_TAG_BYTE
#endif
#ifdef GBA_HOST
void save_test_corrupt_latest(u32 len,u32 tag) {
    int newest=newest_record(len,tag);
    if(newest>=0)host_save[newest*SAVE_SLOT_SIZE+16]^=0x80;
}
#endif
#ifdef GBA_HOST
u32 audio_host_tones, audio_host_noises, audio_host_samples;
int audio_host_last_sample=-1, audio_host_music=-1;
/* Host fixtures read the last request's class and priority, and can hold the advisor busy. */
int audio_host_last_kind=-1, audio_host_last_priority=-1, audio_host_advisor_busy;
u32 audio_host_advisor_samples;
#endif
void audio_tone(int hz,int frames,int volume){
#ifdef GBA_HOST
(void)hz; (void)frames; (void)volume; ++audio_host_tones;
#else
hz=clampi(hz,64,2048);int f=2048-131072/hz;REG16(0x04000068)=((clampi(volume,0,15)<<12)|0x0080);REG16(0x0400006c)=0x8000|f;tone_frames=frames;
#endif
}
/* PSG noise placeholder for builds without a sampled bank. */
void audio_noise(int frames,int volume){
#ifdef GBA_HOST
(void)frames; (void)volume; ++audio_host_noises;
#else
REG16(0x04000078)=(u16)((clampi(volume,0,15)<<12)|0x0200);REG16(0x0400007c)=0x8000|0x0024;noise_frames=frames;
#endif
}
void audio_update(void){
#ifndef GBA_HOST
if(tone_frames>0&&!--tone_frames)REG16(0x04000068)=0;
if(noise_frames>0&&!--noise_frames)REG16(0x04000078)=0;
#endif
}
#if defined(SC64_AUDIO_IMPORTED)
#include "sc64_audio_generated.h"
#ifdef GBA_HOST
/* Host builds queue requests but never mix the bank. */
static const u8 sc64_audio_blob[4];
#else
/* Linked from common/audio_bank.S; private data under .local/ only. */
extern const u8 sc64_audio_blob[];
#endif
static const AudioBank audio_bank={
 sc64_audio_blob,sc64_audio_sample_offset,sc64_audio_sample_length,SC64_AUDIO_SAMPLE_COUNT,
 sc64_audio_music_offset,sc64_audio_music_frames,SC64_AUDIO_MUSIC_TRACKS
};
#ifndef SC64_AUDIO_FORMAT
#error "sc64_audio_generated.h predates codec format 2; rerun tools/sc64_audio_pack.py"
#else
_Static_assert(SC64_AUDIO_FORMAT==AUDIO_CODEC_FORMAT,"audio bank and decoder formats differ");
#endif
_Static_assert(SC64_AUDIO_SAMPLES_PER_FRAME==AUDIO_FRAME_SAMPLES,"bank and mixer frame sizes differ");
/* Mix and music double buffers with their guards, the decode scratch, then
 * the decoder states (see the arena layout in gba.h). */
#define AUDIO_DOUBLE_BYTES (2*AUDIO_FRAME_SAMPLES+64)
#define AUDIO_DECODER_OFFSET (2*AUDIO_DOUBLE_BYTES+AUDIO_VOICES*AUDIO_FRAME_SAMPLES)
#ifndef GBA_HOST
_Static_assert(sizeof(AudioDecoder)==12,"decoder state is not 12 bytes");
_Static_assert(GBA_AUDIO_MIX_BYTES>=AUDIO_DECODER_OFFSET+AUDIO_DECODERS*sizeof(AudioDecoder),"audio arena lacks a buffer, guard or decoder");
#endif
static AudioMixer audio_mixer;
int audio_sampled_available(void){return 1;}
void audio_play_sample(u16 sample,u8 priority,u8 kind){
#ifdef GBA_HOST
 ++audio_host_samples; audio_host_last_sample=sample;
 audio_host_last_kind=kind; audio_host_last_priority=priority;
 if(kind==AUDIO_CLASS_ADVISOR)++audio_host_advisor_samples;
#endif
 audio_mixer_request(&audio_mixer,sample,priority,kind);
}
int audio_advisor_busy(void){
#ifdef GBA_HOST
 return audio_host_advisor_busy; /* The host never services the queue. */
#else
 return audio_mixer_advisor_busy(&audio_mixer);
#endif
}
void audio_play_music(int track,int loop){
#ifdef GBA_HOST
 audio_host_music=track;
#endif
 audio_mixer_music(&audio_mixer,track<0?AUDIO_MUSIC_STOP:(u8)track,(u8)(loop!=0));
}
int audio_music_track(void){
 u8 request=audio_mixer.music_request;
 if(request!=AUDIO_MUSIC_NONE)return request==AUDIO_MUSIC_STOP?-1:request;
 return audio_mixer.music_track==AUDIO_MUSIC_NONE?-1:audio_mixer.music_track;
}
#ifndef GBA_HOST
#ifdef SC64_TILE_RENDERER
#error "The audio buffers use the gap between the two mode-4 pages"
#endif
/* Two double buffers between the mode-4 pages (VRAM 0x06009600-0x06009FFF
 * is unused), each two contiguous 176-sample halves: DMA1 plays the mix on
 * Direct Sound A, DMA2 the music on Direct Sound B. Both DMAs run back to
 * back and are re-armed at their first half every second frame; each VBlank
 * mixes and decodes into the halves that just finished. Everything stays
 * halfword-written; the zero guard after each pair is never written, so a
 * delayed re-arm reads silence. Voices decode into the scratch slots. */
#define AUDIO_MIX_BUFFER ((volatile u16*)GBA_AUDIO_ARENA)
#define AUDIO_MUSIC_BUFFER ((volatile u16*)(GBA_AUDIO_ARENA+AUDIO_DOUBLE_BYTES))
#define AUDIO_SCRATCH ((volatile u16*)(GBA_AUDIO_ARENA+2*AUDIO_DOUBLE_BYTES))
/* Word and halfword fields only, so VRAM takes every store. */
#define AUDIO_DECODER_STATES ((AudioDecoder*)(GBA_AUDIO_ARENA+AUDIO_DECODER_OFFSET))
volatile u32 audio_irq_cycles,audio_irq_peak,audio_irq_frames;
/* audio_music_clear: the mixer zeroed one music half when music stopped;
 * the other half still holds the last frame and is zeroed next VBlank. */
static u8 audio_half,audio_music_clear;
/* audio_mix_silent[h]: mix half h holds a frame of silence, so a frame
 * without voices need not write it again. */
static u8 audio_mix_silent[2];
#ifdef SC64_Q8_FLASH_ARM_PROBE
/* Only audio_hw_init claims the channels in this engine; any future
 * DMA/timer ownership handoff must clear this before touching them. */
static u8 audio_flash_owned;
#endif
/* Thumb, from ROM; the stream decoder it calls runs from IWRAM
 * (audio_decoder_linear in audio_codec.h). */
static void __attribute__((noinline)) audio_vblank(void){
#ifdef GBA_ASYNC_PRESENT_ACTIVE
 present_vblank();
#endif
 u32 start=gba_clock();
 u32 half=0;
 if(audio_half){
  REG32(0x040000c4)=0;REG32(0x040000bc)=(u32)AUDIO_MIX_BUFFER;REG32(0x040000c4)=0xb6400000u;
  REG32(0x040000d0)=0;REG32(0x040000c8)=(u32)AUDIO_MUSIC_BUFFER;REG32(0x040000d0)=0xb6400000u;
  half=AUDIO_FRAME_SAMPLES/2;
 }
 audio_half^=1;
 int music=audio_mixer_frame(&audio_mixer,&audio_bank,AUDIO_MIX_BUFFER+half,AUDIO_SCRATCH,AUDIO_MUSIC_BUFFER+half,&audio_mix_silent[half!=0]);
 if(audio_music_clear&&audio_mixer.music_track==AUDIO_MUSIC_NONE){
  volatile u32 *z=(volatile u32*)(volatile void*)(AUDIO_MUSIC_BUFFER+half);
  for(u32 i=0;i<AUDIO_FRAME_SAMPLES/4;i++)z[i]=0;
 }
 audio_music_clear=music==AUDIO_MUSIC_SILENCE;
 u32 spent=gba_clock()-start;
 audio_irq_cycles+=spent;++audio_irq_frames;
 if(spent>audio_irq_peak)audio_irq_peak=spent;
}
/* The BIOS dispatcher enters this with an ARM-state load of 0x03007FFC. */
__attribute__((target("arm"),noinline)) static void audio_irq(void){
 u16 flags=REG16(0x04000202)&REG16(0x04000200);
 if(flags&1)audio_vblank();
 REG16(0x04000202)=flags;
 *(volatile u16*)0x03007ff8|=flags;
}
static void audio_hw_init(void){
 audio_mixer_reset(&audio_mixer,AUDIO_DECODER_STATES);
 for(u32 i=0;i<GBA_AUDIO_MIX_BYTES/2;i++)AUDIO_MIX_BUFFER[i]=0;
 audio_half=0;audio_music_clear=0;
 audio_mix_silent[0]=audio_mix_silent[1]=1;
 /* PSG 100%, Direct Sound A 100% and B 50%, both on timer 0, both FIFOs
  * reset, both output to left and right; silent music is a zero buffer. */
 REG16(0x04000082)=0x0002|0x0004|0x0300|0x3000|0x0800|0x8000;
 REG16(0x04000102)=0;REG16(0x04000100)=(u16)(65536u-280896u/AUDIO_FRAME_SAMPLES);REG16(0x04000102)=0x0080;
 REG32(0x040000c4)=0;REG32(0x040000bc)=(u32)AUDIO_MIX_BUFFER;REG32(0x040000c0)=0x040000a0;
 REG32(0x040000c4)=0xb6400000u;
 REG32(0x040000d0)=0;REG32(0x040000c8)=(u32)AUDIO_MUSIC_BUFFER;REG32(0x040000cc)=0x040000a4;
 REG32(0x040000d0)=0xb6400000u;
 *(volatile u32*)0x03007ffc=(u32)audio_irq;
 REG16(0x04000004)|=0x0008;
 REG16(0x04000200)=0x0001;
 REG16(0x04000208)=1;
#ifdef SC64_Q8_FLASH_ARM_PROBE
 audio_flash_owned=1;
#endif
}
#endif
#else
int audio_sampled_available(void){return 0;}
void audio_play_sample(u16 sample,u8 priority,u8 kind){(void)sample;(void)priority;(void)kind;}
int audio_advisor_busy(void){
#ifdef GBA_HOST
 return audio_host_advisor_busy;
#else
 return 0;
#endif
}
void audio_play_music(int track,int loop){(void)track;(void)loop;}
int audio_music_track(void){return -1;}
#endif

#ifdef GBA_HOST
u8 gfx_test_pixel(int x,int y){if((unsigned)x>=240||(unsigned)y>=160)return 0;u16 v=pixels[y*120+x/2];return (u8)(x&1?v>>8:v);}
void gfx_dump_ppm(const char* path){FILE*f=fopen(path,"wb");if(!f)return;fprintf(f,"P6\n240 160\n255\n");for(int i=0;i<38400;i++){u16 a=host_fb[front][i/2];u8 idx=(i&1)?a>>8:a&255;u16 v=host_palette[idx];u8 rgb[3]={(u8)((v&31)*255/31),(u8)(((v>>5)&31)*255/31),(u8)(((v>>10)&31)*255/31)};fwrite(rgb,1,3,f);}fclose(f);}
#endif

#ifdef SC64_Q8_FLASH_ARM_PROBE
#include "gba_flash_transaction.h"
#include "gba_flash_audio_transaction.h"
static u16 flash_read_ime(void *p){(void)p;return REG16(0x04000208);}
static void flash_write_ime(void *p,u16 v){(void)p;REG16(0x04000208)=v;}
static u16 flash_reg_read(void *p,u32 a){(void)p;return REG16(a);}
static void flash_reg_write16(void *p,u32 a,u16 v){(void)p;REG16(a)=v;}
static void flash_reg_write32(void *p,u32 a,u32 v){(void)p;REG32(a)=v;}
static GbaFlashAudioTransaction flash_audio={
 0,flash_reg_read,flash_reg_write16,flash_reg_write32,
#ifdef SC64_AUDIO_IMPORTED
 (u32)AUDIO_MIX_BUFFER,(u32)AUDIO_MUSIC_BUFFER,(u16)(65536u-280896u/AUDIO_FRAME_SAMPLES),0,0,1,0
#else
 0,0,0,0,0,0,0
#endif
};
static int flash_audio_stop(void *p){
 (void)p;
#ifdef SC64_AUDIO_IMPORTED
 flash_audio.imported=audio_flash_owned;
#endif
 return gba_flash_audio_stop(&flash_audio);
}
static void flash_audio_restore(void *p){
 (void)p;
#ifdef SC64_AUDIO_IMPORTED
 if(flash_audio.active)audio_half=0;
#endif
 gba_flash_audio_restore(&flash_audio);
}
static GbaFlashTransaction flash_transaction={0,flash_read_ime,flash_write_ime,flash_audio_stop,flash_audio_restore,0,0};
int gba_flash_game_transaction_begin(void){return gba_flash_transaction_begin(&flash_transaction);}
void gba_flash_game_transaction_end(void){gba_flash_transaction_end(&flash_transaction);}
#endif
