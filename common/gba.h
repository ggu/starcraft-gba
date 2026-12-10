#ifndef GBA_H
#define GBA_H
#include <stdint.h>
#include <stddef.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
#if defined(GBA_HOST)
#define GBA_HOT
#else
#define GBA_HOT __attribute__((section(".iwram"),long_call,target("arm")))
#endif
/* Code the Frontier cartridges run from IWRAM as ARM. Every other profile
 * keeps its own placement, so these expand to nothing there. FRONTIER_PASS
 * also keeps a draw pass out of its caller, so the pass alone is resident.
 * docs/audits/2026-12-08-frontier-iwram-budget.md ranks what is placed. */
#if defined(SC_ORIGINAL_SKIRMISH) && !defined(GBA_HOST)
#define FRONTIER_HOT GBA_HOT
#define FRONTIER_PASS GBA_HOT __attribute__((noinline))
#define FRONTIER_ROM __attribute__((noinline))
#else
#define FRONTIER_HOT
#define FRONTIER_PASS
#define FRONTIER_ROM
#endif
/* Code other profiles run from IWRAM that the Frontier cartridges keep in
 * ROM, where it costs less than the passes it makes room for. */
#if defined(SC_ORIGINAL_SKIRMISH) && !defined(GBA_HOST)
#define GBA_HOT_NOT_FRONTIER FRONTIER_ROM
#else
#define GBA_HOT_NOT_FRONTIER GBA_HOT
#endif
enum { KEY_A=1,KEY_B=2,KEY_SELECT=4,KEY_START=8,KEY_RIGHT=16,KEY_LEFT=32,KEY_UP=64,KEY_DOWN=128,KEY_R=256,KEY_L=512 };
enum { C_BLACK=0,C_WHITE,C_DIM,C_PANEL,C_EDGE,C_RED,C_RED_DARK,C_GREEN,C_GREEN_DARK,C_BLUE,C_BLUE_DARK,C_GOLD,C_GOLD_DARK,C_CYAN,C_PURPLE,C_ORANGE,C_BROWN,C_DIRT,C_STONE,C_GRASS,C_SAND,C_SILVER,C_SKIN,C_SHADOW,C_TERRAN,C_ZERG,C_PROTOSS,C_LAVA,C_BLOOD,C_FOG,C_UI,C_HIGHLIGHT };
/* Frontier window probes (mk/frontier-probes/Makefile) observe these two
 * calls. Link-time optimization ignores the linker's --wrap, so with
 * GBA_PROBE_HOOKS every caller is routed to the probe's __wrap_ functions
 * here instead; common/gba.c and the probe see the original names. No other
 * build defines GBA_PROBE_HOOKS. */
#if defined(GBA_PROBE_HOOKS) && !defined(GBA_PROBE_HOOK_DEFINER)
#define gba_init __wrap_gba_init
#define gfx_end __wrap_gfx_end
#endif
void gba_init(void);
/* Frame entry points stay whole functions even under link-time
 * optimization, so the frame accounting can find them by name. */
#if defined(__GNUC__) && !defined(__clang__)
#define GBA_FRAME_ENTRY __attribute__((noinline, noclone))
#else
#define GBA_FRAME_ENTRY __attribute__((noinline))
#endif
GBA_FRAME_ENTRY u16 gba_keys(void);
u32 gba_clock(void);
#if defined(SC64_NATIVE_MELEE_STARTS) && defined(SC64_IMPORTED_SKIRMISH)
void gba_elapsed_clock_sample(u32 cycles);
u32 gba_elapsed_milliseconds(void);
#ifdef GBA_HOST
void gba_test_set_elapsed_milliseconds(u32 milliseconds);
#endif
#endif
GBA_FRAME_ENTRY void gfx_begin(u8 background);
#ifdef GBA_SCENE_CLIP
/* Restrict drawing primitives to [top,bottom). Invalid ranges are ignored.
 * Explicit band/window copy helpers keep their validated spans and do
 * not consult this scene clip. Every begin call restores the full screen. */
void gfx_set_clip_y(int top,int bottom);
/* Current valid range: top in the low byte, exclusive bottom in the high. */
u16 gfx_get_clip_y(void);
#endif
/* The buffer selected by the last begin call, and its explicit-clear count.
 * Preserve-mode begin leaves that count unchanged for reusable pixel bands. */
u8 gfx_backbuffer_index(void);
u32 gfx_clear_generation(u8 buffer_index);
#if defined(SC64_NO_FRAME_CLEAR) || defined(SC_FRONTIER_WORLD_CLEAR) || defined(GBA_HOST)
GBA_FRAME_ENTRY void gfx_begin_preserve(void);
#endif
GBA_FRAME_ENTRY void gfx_end(void);
int gfx_read_band(int y,int height,u8 *aligned_pixels);
int gfx_blit_band(int y,int height,const u8 *aligned_pixels);
/* Copy a full-width band from the page being displayed into the backbuffer.
 * The displayed page is never written while it is shown, so its bands can
 * stand in for an EWRAM copy of pixels that both pages must share. */
int gfx_copy_band_from_front(int y,int height);
#ifdef GBA_HOST
/* Host checks only: draw into another 240x160 page; returns the old one. */
volatile u16 *gfx_host_redirect(volatile u16 *target);
#endif
#ifdef SC_ORIGINAL_SKIRMISH
/* Even-x, even-width rectangles to and from linear halfword storage. */
int gfx_read_rect16(int x,int y,int width,int height,u16 *dst);
int gfx_blit_rect16(int x,int y,int width,int height,const u16 *src);
#endif
/* Opaque indexed rows at any screen position; every source pixel is stored,
 * including color 0. Uses the current scene clip. */
void gfx_blit_opaque(int x,int y,int width,int height,const u8 *indexed_pixels);
#ifdef SC_FRONTIER_FACTION
void gfx_frontier_minimap_blit(const u32 *aligned_pixels);
#endif
#ifdef SC64_SOFT_FOG
/* Rows [row0,row1) of a 16x16 cell; the scene clip is not consulted. */
void gfx_blit16_rows(int x,int y,const u8 *cell,int row0,int row1);
#endif
/* The two mode-4 pages end at 0x06013600 and bitmap products keep objects
 * off, so the OBJ tile area 0x06014000-0x06017FFF holds data instead. It is
 * shared, not free: starcraft/sc64_obj_vram.h assigns its ranges (the P7
 * projectile arena, optional fog shade map, then pixel caches), and the host backs the whole
 * area with one array so overlaps surface in fixtures. VRAM takes no byte
 * stores: write it with gfx_read_band or word stores. */
#define GBA_VRAM_SCRATCH_BYTES 16384u
#ifdef GBA_HOST
extern u8 gba_vram_scratch[GBA_VRAM_SCRATCH_BYTES];
#define GBA_VRAM_SCRATCH gba_vram_scratch
#else
#define GBA_VRAM_SCRATCH ((u8 *)0x06014000)
#endif
int gfx_blit_window(int y,int height,const u8 *source,int stride,int rows,int left,int top);
int gfx_blit_terrain_window(int y,int height,const u8 *source,int stride,int rows,int left,int top);
#if defined(D2_DEN_OF_EVIL) || defined(GBA_HOST)
int gfx_blit_window_2x(int y,int height,const u8 *source,int stride,int rows,int left,int top);
#endif
void gfx_set_palette(int first,int count,const u16 *rgb555);
void gfx_blit16(int x,int y,const u8 *indexed_pixels);
void gfx_blit_sprite(int x,int y,int width,int height,const u8 *indexed_pixels);
/* Destination-dependent indexed effect. Source zero is transparent; source
 * 1..rows selects a 256-byte lookup row indexed by the previous destination
 * colour. Out-of-range source values preserve the destination. rows is 1..255.
 * The caller supplies rows*256 bytes. Uses the current scene clip. */
void gfx_reverse_bytes(u8 *dst,const u8 *src,unsigned n);
void gfx_blit_sprite_mapped(int x,int y,int width,int height,const u8 *strengths,
                            const u8 *lookup,unsigned rows);
#if defined(SC64_UNIT_WORD_SPRITES) || defined(SC_FRONTIER_PACKED_ACTORS)
/* Optional phase-aligned unit raster metadata. Each phase contains one
 * {color, alpha-byte-mask} word per four destination pixels, row-major.
 * Transparent lanes in each color word must be zero. */
typedef struct {
    u16 width, height;
    const u32 *phase_words[4];
} GbaSpriteWordFrame;
void gfx_blit_sprite_words(int x,int y,const GbaSpriteWordFrame *frame);
#endif
#if defined(D2_DEN_OF_EVIL) || defined(GBA_HOST)
void gfx_blit_sprite_2x(int x,int y,int width,int height,const u8 *indexed_pixels);
#endif
void gfx_pixel(int x,int y,u8 color);
#ifdef SC64_UNIT_FACING
void gfx_blit_sprite_hflip(int x,int y,int width,int height,const u8 *indexed_pixels);
#endif
void gfx_rect(int x,int y,int w,int h,u8 color);
/* half[0..ry] contains nonincreasing outer half widths from the center out. */
void gfx_ellipse_outline_rows(int x,int y,const u8 *half,int ry,int top,int bottom,u8 color);
#ifdef SC_ORIGINAL_SKIRMISH
void gfx_frontier_unit_ring(int x, int y, u8 color);
#ifdef SC_FRONTIER_PACKED_ACTORS
void gfx_frontier_unit_vitals(int x, int y, unsigned band, unsigned fill);
/* The packed meter cut to the scene rows, drawn from ROM. */
void gfx_frontier_unit_vitals_rows(int x, int y, unsigned band, unsigned fill);
#endif
/* The fixed ring cut to the scene rows, drawn from ROM. */
void gfx_frontier_unit_ring_rows(int x, int y, u8 color);
#endif

/* Opaque meter row with a black divider at the first pixel of each cell. */
void gfx_meter_row(int x,int y,int width,int fill,u8 filled,u8 empty);
void gfx_fill_rows(int y, int height, u8 color);
#ifdef SC_FRONTIER_TERRAIN_BANDS
void gfx_repeat_scanline(int y, int height, const u32 *source);
#endif
#if defined(GBA_SHAPES_ROM_ARM) && !defined(GBA_HOST)
#define GBA_SHAPE_ENTRY __attribute__((long_call,target("arm")))
#else
#define GBA_SHAPE_ENTRY
#endif
GBA_SHAPE_ENTRY void gfx_frame(int x,int y,int w,int h,u8 color);
GBA_SHAPE_ENTRY void gfx_line(int x0,int y0,int x1,int y1,u8 color);
#undef GBA_SHAPE_ENTRY
void gfx_circle(int x,int y,int radius,u8 color);
void gfx_diamond(int x,int y,int rx,int ry,u8 color);
void gfx_text(int x,int y,const char* text,u8 color);
void gfx_num(int x,int y,int value,u8 color);
void gfx_bar(int x,int y,int w,int h,int value,int maximum,u8 color,u8 empty);
u32 rng_next(u32 *seed);
int clampi(int x,int lo,int hi);
int absi(int x);
void save_write(const void *data,u32 length,u32 tag);
#ifdef SC_FRONTIER_FACTION
/* Two 16 KiB match slots each reserve a 16-byte header and progress tail. */
#define FRONTIER_CAMPAIGN_MATCH_PAYLOAD_MAX (16384u - 16u - 16u)
enum { FRONTIER_CAMPAIGN_MISSION_COUNT = 10 };
/* Number of consecutively completed missions. Blank progress reads as zero. */
unsigned frontier_campaign_progress_load(unsigned faction);
void frontier_campaign_progress_save(unsigned faction,unsigned completed);
#endif
#ifdef SC64_SHARED_TRANSPORT
int save_write_parts(const void *data,u32 length,const void *tail,u32 tail_length,u32 tag);
int save_read_parts(void *data,u32 length,void *tail,u32 tail_length,u32 tag);
#endif
void save_write_migrating(const void *data,u32 length,u32 tag,u32 legacy_length,u32 legacy_tag);
void save_write_migrating_feature(const void *data,u32 length,u32 tag,u32 legacy_tag,
                                  u32 marker_offset,u32 marker_mask,u32 marker_value);
int save_read(void *data,u32 length,u32 tag);
int save_read_latest(void *data,u32 capacity,u32 tag,u32 *length);
#if defined(SC64_SCARAB_RUNTIME) || defined(SC64_SHARED_HP_REGEN) || defined(SC64_WORKER_CARGO_KIND) || defined(SC64_MINERAL_FIFO)
#if defined(SC64_P10_RESEARCH_EGG_SRAM_PROBE) || defined(SC64_PACKED_MINERAL_FIFO)
/* The combined readers can recognize six tags across the same two slots. */
#define GBA_SAVE_MAX_ACCEPTED_TAGS 6u
#else
#define GBA_SAVE_MAX_ACCEPTED_TAGS 5u
#endif
/* Two-slot semantic selection. With SC64_SHARED_HP_REGEN, tags must have a
 * nonzero most-significant byte; that byte is the commit marker and zero
 * denotes an interrupted/uncommitted record. Other builds retain their
 * existing unrestricted nonzero-tag protocol. Callers may recognize up to
 * GBA_SAVE_MAX_ACCEPTED_TAGS distinct versions; storage remains two slots.
 * The validator may inspect/copy its scratch
 * payload but must not alter SRAM or live state. The chosen bytes are copied
 * again after selection. A token names the validated predecessor slot. */
typedef struct { u32 tag, length, sequence, checksum; int slot; } GbaSaveSelection;
typedef int (*GbaSaveValidator)(const void *data,u32 length,u32 tag,void *context);
#ifdef SC64_DIAGNOSTIC_SAVE_VALIDATE
/* Supplied by an isolated diagnostic probe; absent from normal products. */
void sc64_diagnostic_save_validate(unsigned layer,int slot,u32 cycles,
                                    u32 tag,u32 length,int accepted);
#endif
int save_select_validated(void *scratch,u32 capacity,const u32 *tags,unsigned tag_count,
                          GbaSaveValidator validate,void *context,GbaSaveSelection *selection);
/* Select and retain a prepared winner. Unlike save_select_validated, scratch
 * contains the successful callback's possibly transformed payload on return.
 * The deterministic callback may alter scratch and private preparation state
 * (context or uncommitted globals), rebuilt from the current payload. It must
 * not depend on callback order/count or alter SRAM/live state. Newest
 * valid candidates are tried first; an ambiguous half-range validates both.
 * The original committed record is rechecked before publishing the token. */
int save_select_prepared(void *scratch,u32 capacity,const u32 *tags,unsigned tag_count,
                         GbaSaveValidator prepare,void *context,GbaSaveSelection *selection);
/* The validator prepares a scratch-only plan and may overwrite the payload.
 * It runs again on the reloaded winner before commit. Commit must not fail. */
typedef void (*GbaSaveCommit)(void *context);
int save_select_transaction(void *scratch,u32 capacity,const u32 *tags,unsigned tag_count,
                            GbaSaveValidator prepare,GbaSaveCommit commit,void *context,
                            GbaSaveSelection *selection);
int save_write_selected(const void *data,u32 length,u32 tag,const GbaSaveSelection *previous,
                        const u32 *tags,unsigned tag_count);
/* Fresh journal only: fail if either slot contains a committed checksummed
 * record. In the HP protocol a zero high tag byte is not committed. */
int save_write_first(const void *data,u32 length,u32 tag);
#ifdef SC64_SHARED_HP_REGEN
/* Two nonempty RAM spans, one journal record. These retain the same selected
 * predecessor/fresh-journal policy without assembling a contiguous payload. */
int save_write_parts_selected(const void *data,u32 length,const void *tail,u32 tail_length,
                              u32 tag,const GbaSaveSelection *previous,
                              const u32 *tags,unsigned tag_count);
int save_write_parts_first(const void *data,u32 length,const void *tail,u32 tail_length,u32 tag);
#endif
#endif
void audio_tone(int frequency,int frames,int volume);
void audio_noise(int frames,int volume);
GBA_FRAME_ENTRY void audio_update(void);
/* Optional sampled audio from a private imported bank (SC64_AUDIO_IMPORTED).
 * Presentation only: these never read or write game state. Without a bank
 * they do nothing and audio_sampled_available() returns 0. */
int audio_sampled_available(void);
/* kind: an effect, a unit response (the speech voice) or an advisor line,
 * which ignores priority and plays one line at a time (audio_mixer.h). */
enum { AUDIO_CLASS_EFFECT, AUDIO_CLASS_SPEECH, AUDIO_CLASS_ADVISOR };
void audio_play_sample(u16 sample,u8 priority,u8 kind);
/* Nonzero while an advisor line plays or is queued; always 0 without a bank. */
int audio_advisor_busy(void);
void audio_play_music(int track,int loop);
/* Current or pending music track, or -1 when silent. */
int audio_music_track(void);
/* Unused VRAM between the two mode-4 pages: 0x06009600-0x06009FFF. The
 * first GBA_AUDIO_MIX_BYTES belong to the sampled-audio mixer:
 *   +0    mix double buffer, 2 x 176 bytes + 64-byte zero guard (DMA1, Direct Sound A)
 *   +416  music double buffer, 2 x 176 bytes + 64-byte zero guard (DMA2, Direct Sound B)
 *   +832  voice decode scratch, 4 x 176 bytes
 *   +1536 stream decoder states, 5 x 12 bytes (4 voices, then music), + 4 spare
 * A late VBlank interrupt lets DMA run into a guard, which is never written
 * and reads as silence. The rest is free for halfword-sized presentation
 * state. */
#define GBA_AUDIO_ARENA 0x06009600u
#define GBA_AUDIO_ARENA_BYTES 2560u
#define GBA_AUDIO_MIX_BYTES 1600u
#ifdef SC64_SOFT_FOG
/* Fill a caller-reserved, halfword-aligned 256-byte shade map. Rebuild after
 * installing the gameplay palette; drawing then reads the immutable map. */
void gfx_fog_palette_prepare(volatile u16 *destination128);
#endif
void game_init(void);
GBA_FRAME_ENTRY void game_update(u16 held,u16 pressed);
GBA_FRAME_ENTRY void game_render(void);
int game_self_test(void);
#ifdef SC64_TILE_RENDERER
/* Experimental mode-0 presentation. Software primitives keep drawing into a
 * persistent linear 240x160 buffer; changed 8x8 tiles are copied at VBlank to
 * eight 64x64 sprites (rows 0-119) or a HUD background (rows 120-159).
 * Terrain, fog and static art live on hardware backgrounds behind WIN0. */
#define GFX_TILE_BLACK_INDEX 255 /* opaque copy of palette color 0 */
#define GFX_TILE_FOG 1
#define GFX_TILE_BLACK 2
#define GFX_TILE_TERRAIN_FIRST 3
#define GFX_TILE_TERRAIN_SLOTS 464
#define GFX_TILE_ART_FIRST (GFX_TILE_TERRAIN_FIRST + GFX_TILE_TERRAIN_SLOTS)
#define GFX_TILE_ART_SLOTS (GFX_TILE_HUD_FIRST - GFX_TILE_ART_FIRST)
#define GFX_TILE_HUD_FIRST 650
#define GFX_TILE_SBB_TERRAIN 25
#define GFX_TILE_SBB_FOG 26
#define GFX_TILE_SBB_ART 27 /* and 28 */
#define GFX_TILE_SBB_HUD 29
#define GFX_TILE_TABLES 0xF000u /* VRAM byte offset of renderer tables */
#define GFX_TILE_WORLD_TOP 12
#define GFX_TILE_WORLD_BOTTOM 120
#ifdef GBA_HOST
extern u16 gfx_host_vram[49152];
extern u16 gfx_host_io[64];
#define GFX_VRAM16 ((volatile u16 *)gfx_host_vram)
#define GFX_IO16(offset) (gfx_host_io[(offset) >> 1])
#else
#define GFX_VRAM16 ((volatile u16 *)0x06000000)
#define GFX_IO16(offset) (*(volatile u16 *)(0x04000000 + (offset)))
#endif
extern u32 gfx_tile_dirty[20], gfx_tile_drawn[20], gfx_tile_art_marks[20];
extern u8 gfx_tile_band_top, gfx_tile_band_bottom;
extern void (*gfx_tile_present_hook)(void);
int gfx_tile_active(void);
void gfx_tile_enter(void);
void gfx_tile_leave(void);
void gfx_tile_clear_world(void);
void gfx_tile_art_capture(int enable);
u8 *gfx_tile_buffer_pixels(void);
#endif
#ifdef GBA_HOST
void gfx_host_frame_rgb(u16 *rgb38400);
void gfx_dump_ppm(const char *path);
void save_test_corrupt_latest(u32 length,u32 tag);
u8 gfx_test_pixel(int x,int y);
#endif
#endif

#ifdef SC64_Q8_FLASH_ARM_PROBE
int gba_flash_game_transaction_begin(void);
void gba_flash_game_transaction_end(void);
#endif
