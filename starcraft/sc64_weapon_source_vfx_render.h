/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_WEAPON_SOURCE_VFX_RENDER_H
#define SC64_WEAPON_SOURCE_VFX_RENDER_H

#include <stdint.h>
#include <limits.h>
#include "../common/gba.h"
#include "sc64_weapon_vfx.h"

/* Compact view over one generated GRP frame. Generated source pixels are
 * cropped to this opaque rectangle; x/y place the crop in the full canvas. */
typedef struct {
    const uint8_t *pixels;
    const uint8_t *mirror_pixels;
    const uint8_t *lookup;
    uint16_t image_id;
    int16_t x, y, mirror_x;
    uint16_t width, height, canvas_w, canvas_h;
    uint8_t modifier, lookup_rows;
} Sc64WeaponSourceVfxRaster;

/* One source row: the frame's own bytes, or a reversed copy in `buffer`. */
static inline const uint8_t *
sc64_weapon_source_vfx_row(const uint8_t *pixels, unsigned width, int row,
                           int reverse, uint8_t *buffer)
{
    const uint8_t *src = pixels + (unsigned)row * width;
    if (!reverse) return src;
    gfx_reverse_bytes(buffer, src, width);
    return buffer;
}

/* Blit a contiguous rectangle with the raster's modifier. */
static inline void
sc64_weapon_source_vfx_blit_rect(const Sc64WeaponSourceVfxRaster *r, int x, int y,
                                 int width, int height, const uint8_t *src)
{
    if (r->modifier == 9 || r->modifier == 10)
        gfx_blit_sprite_mapped(x, y, width, height, src, r->lookup, r->lookup_rows);
    else
        gfx_blit_sprite(x, y, width, height, src);
}

/* Project one already selected source frame. `world_x/y` is the source
 * image center in world pixels. `hflip` mirrors around the image canvas
 * center. Fog is checked per map tile, and the common sprite blitter applies
 * the active GBA scene clip. Modifier 0/1 pixels are already remapped GBA
 * palette indices; modifier 9 pixels are source strengths and modifier 10
 * pixels are opaque-mask selectors for the destination-dependent LUT.
 * Unknown modifiers deliberately draw nothing. */
static void
sc64_weapon_source_vfx_draw_raster(const Sc64WeaponSourceVfxRaster *r,
                                  int world_x, int world_y, int hflip)
{
    if (!r || !r->pixels || !r->width || !r->height ||
        r->width > 256 || r->height > 256 || r->canvas_w > 256 ||
        r->canvas_h > 256 || r->x + (int)r->width > r->canvas_w ||
        r->y + (int)r->height > r->canvas_h) return;
    if (r->modifier != 0 && r->modifier != 1 && r->modifier != 9 &&
        r->modifier != 10) return;
    if ((r->modifier == 9 || r->modifier == 10) && (!r->lookup || !r->lookup_rows)) return;
    if (hflip && r->mirror_x + (int)r->width > r->canvas_w) return;

    int use_mirror_pixels = hflip && r->mirror_pixels;
    /* A flipped frame without mirror pixels reads each row reversed. */
    int reverse = hflip && !use_mirror_pixels;
    uint8_t reversed[256];
    int src_x = hflip ? (int)r->mirror_x : r->x;
    const uint8_t *frame_pixels = use_mirror_pixels ? r->mirror_pixels : r->pixels;
    int left = world_x - camx - (int)r->canvas_w / 2 + src_x;
    int top = world_y - camy + 12 - (int)r->canvas_h / 2 + (int)r->y;
    if (left >= 240 || left + r->width <= 0 || top >= 120 ||
        top + r->height <= 12) return;

    /* Fast path: when every map tile under the clipped raster is visible, the
     * tile loop below would draw each row whole. Contiguous source rows can
     * be submitted as one rectangle; reversed rows still need row buffers. */
    int sy0 = top < 12 ? 12 : top;
    int sy1 = top + (int)r->height > 120 ? 120 : top + (int)r->height;
    int wx0 = left + camx, wx1 = left + (int)r->width - 1 + camx;
    int wy0 = sy0 + camy - 12, wy1 = sy1 - 1 + camy - 12;
    int whole = wx0 >= 0 && wx1 < MAP_COLS * 16 && wy0 >= 0 && wy1 < MAP_ROWS * 16;
    for (int ty = wy0 >> 4; whole && ty <= wy1 >> 4; ++ty)
        for (int tx = wx0 >> 4; whole && tx <= wx1 >> 4; ++tx)
            whole = currently_visible(tx * 16, ty * 16);

    if (whole) {
        if (!reverse) {
            const uint8_t *rect_src = frame_pixels +
                (unsigned)(sy0 - top) * r->width;
            sc64_weapon_source_vfx_blit_rect(r, left, sy0, r->width,
                                             sy1 - sy0, rect_src);
        } else {
            for (int sy = sy0; sy < sy1; ++sy) {
                const uint8_t *row_src = sc64_weapon_source_vfx_row(
                    frame_pixels, r->width, sy - top, 1, reversed);
                sc64_weapon_source_vfx_blit_rect(r, left, sy, r->width, 1, row_src);
            }
        }
        return;
    }

    int first = wx0 < 0 ? -wx0 : 0;
    int last = (int)r->width;
    if (left + first < 0) first = -left;
    if (left + last > 240) last = 240 - left;
    if (wx0 + last > MAP_COLS * 16) last = MAP_COLS * 16 - wx0;
    if (first >= last) return;

    /* A width of at most 256 can cross 17 tiles, giving at most nine
     * separate visible runs. Visibility is shared by a whole tile row. */
    struct { uint16_t first, last; } runs[9];
    for (int sy = sy0; sy < sy1;) {
        int wy = sy + camy - 12;
        int end = sy + 16 - (wy & 15);
        if (end > sy1) end = sy1;
        unsigned count = 0;
        int previous_visible = 0;
        if ((unsigned)wy < (unsigned)MAP_ROWS * 16u) {
            for (int col = first; col < last;) {
                int wx = wx0 + col;
                int next = col + 16 - (wx & 15);
                if (next > last) next = last;
                int visible = currently_visible(wx, wy);
                if (visible) {
                    if (!previous_visible) runs[count++].first = (uint16_t)col;
                    runs[count - 1].last = (uint16_t)next;
                }
                previous_visible = visible;
                col = next;
            }
        }
        if (count == 1 && !reverse && runs[0].first == 0 &&
            runs[0].last == r->width) {
            const uint8_t *rect_src = frame_pixels +
                (unsigned)(sy - top) * r->width;
            sc64_weapon_source_vfx_blit_rect(r, left, sy, r->width,
                                             end - sy, rect_src);
        } else if (count) {
            for (int row = sy; row < end; ++row) {
                const uint8_t *row_src = sc64_weapon_source_vfx_row(
                    frame_pixels, r->width, row - top, reverse, reversed);
                for (unsigned i = 0; i < count; ++i) {
                    int col = runs[i].first;
                    sc64_weapon_source_vfx_blit_rect(r, left + col, row,
                        runs[i].last - col, 1, row_src + col);
                }
            }
        }
        sy = end;
    }
}

#ifdef SC64_WEAPON_SOURCE_BANK_VERSION
#include "sc64_weapon_source_runtime.h"
#include "sc64_weapon_source_vfx_bounds.h"

/* Reuse the already resolved image for the generated frame directory. */
static inline const Sc64WeaponSourceFrame *
sc64_weapon_source_vfx_frame_resolved(const Sc64WeaponSourceImage *image,
                                      uint16_t source_frame_id)
{
    if (!image || source_frame_id>=image->source_frame_count) return 0;
    uint16_t i=sc64_weapon_source_frame_directory[image->frame_directory_first+source_frame_id];
    return i<SC64_WEAPON_SOURCE_FRAME_COUNT ? &sc64_weapon_source_frames[i] : 0;
}

static inline uint16_t
sc64_weapon_source_vfx_animation_frame(const Sc64WeaponSourceAnimation *anim,
                                       uint32_t local_tick,
                                       uint16_t fallback)
{
    uint16_t result = fallback;
    if (!anim) return result;
    if (anim->event_first > SC64_WEAPON_SOURCE_EVENT_COUNT ||
        anim->event_count > SC64_WEAPON_SOURCE_EVENT_COUNT - anim->event_first)
        return result;
    uint32_t bounded = local_tick;
    if (anim->loop_pc != UINT32_MAX &&
        anim->loop_source_tick < anim->duration_ticks &&
        bounded >= anim->loop_source_tick) {
        uint32_t loop_length = anim->duration_ticks - anim->loop_source_tick;
        if (loop_length) bounded = anim->loop_source_tick +
                                      (bounded - anim->loop_source_tick) % loop_length;
    }
    if (anim->duration_ticks && bounded >= anim->duration_ticks)
        bounded = anim->duration_ticks - 1u;
    for (uint32_t n = anim->event_count; n > 0; --n) {
        const Sc64WeaponSourceEvent *event =
            &sc64_weapon_source_events[anim->event_first + n - 1u];
        if (event->opcode == 0u && event->source_tick <= bounded)
            return event->source_frame;
    }
    return result;
}

static inline uint16_t
sc64_weapon_source_vfx_source_frame(const Sc64WeaponSourceImage *image,
                                   const Sc64WeaponSourceAnimation *anim,
                                   uint32_t source_age, uint8_t direction,
                                   int *mirror)
{
    if (!image || !mirror || !image->source_frame_count ||
        image->frame_first >= SC64_WEAPON_SOURCE_FRAME_COUNT) return UINT16_MAX;
    uint16_t fallback = image->frame_count ?
        sc64_weapon_source_frames[image->frame_first].source_frame_id : 0;
    uint16_t frame = sc64_weapon_source_vfx_animation_frame(anim, source_age, fallback);
    *mirror = 0;
    if (image->directional &&
        !sc64_weapon_source_vfx_direction_frame(frame, 17, direction, &frame, mirror))
        return UINT16_MAX;
    return frame;
}

/* Internal hot path for callers that already resolved these immutable bank
 * records. Keep image_id explicit: aliases may share a record pointer while
 * still selecting a different image/LUT key. */
static inline void
sc64_weapon_source_vfx_draw_image_frame_resolved(
    uint16_t image_id, const Sc64WeaponSourceImage *image,
    const Sc64WeaponSourceFrame *frame, int mirror,
    int world_x, int world_y)
{
    if (!image || !frame || !image->frame_count ||
        image->frame_first >= SC64_WEAPON_SOURCE_FRAME_COUNT ||
        image->modifier > 10u) return;

    Sc64WeaponSourceVfxRaster raster = {0};
    raster.pixels = sc64_weapon_source_frame_pixels(frame, 0);
    raster.mirror_pixels = sc64_weapon_source_frame_pixels(frame, 1);
    raster.image_id = image_id;
    raster.x = frame->x;
    raster.y = frame->y;
    raster.mirror_x = frame->mirror_x;
    raster.width = frame->w;
    raster.height = frame->h;
    raster.canvas_w = frame->canvas_w;
    raster.canvas_h = frame->canvas_h;
    raster.modifier = image->modifier;
    const Sc64WeaponSourceLut *lut = image->image_id == image_id &&
        image->lut_index < SC64_WEAPON_SOURCE_LUT_COUNT ?
        &sc64_weapon_source_luts[image->lut_index] :
        sc64_weapon_source_lut_for_image(image_id);
    if (lut && lut->data_offset < sizeof(sc64_weapon_source_lut_bytes)) {
        raster.lookup = sc64_weapon_source_lut_bytes + lut->data_offset;
        raster.lookup_rows = (uint8_t)(lut->rows > 255 ? 255 : lut->rows);
    }
    sc64_weapon_source_vfx_draw_raster(&raster, world_x, world_y, mirror);
}

/* Public key-based entry point retains the original lookup and failure
 * behavior. Trace/overlay callers can skip the repeated lookups above. */
static inline void
sc64_weapon_source_vfx_draw_image(uint16_t image_id, uint8_t animation_id,
                                  uint32_t source_age, uint8_t direction,
                                  int world_x, int world_y)
{
    const Sc64WeaponSourceImage *image = sc64_weapon_source_image_lookup(image_id);
    if (!image || !image->frame_count ||
        image->frame_first >= SC64_WEAPON_SOURCE_FRAME_COUNT ||
        image->modifier > 10u) return;
    const Sc64WeaponSourceAnimation *anim =
        sc64_weapon_source_animation_lookup(image_id, animation_id);
    int mirror = 0;
    uint16_t source_frame = sc64_weapon_source_vfx_source_frame(
        image, anim, source_age, direction, &mirror);
    if (source_frame == UINT16_MAX) return;
    const Sc64WeaponSourceFrame *frame =
        sc64_weapon_source_vfx_frame_resolved(image, source_frame);
    if (!frame) return;
    sc64_weapon_source_vfx_draw_image_frame_resolved(
        image_id, image, frame, mirror, world_x, world_y);
}

static inline int
sc64_weapon_source_vfx_overlay_is_image(uint8_t opcode)
{
    return opcode == 8u || opcode == 9u || opcode == 10u || opcode == 11u ||
           opcode == 13u || opcode == 14u || opcode == 15u || opcode == 16u ||
           opcode == 17u || opcode == 19u || opcode == 20u || opcode == 21u;
}

static inline int
sc64_weapon_source_vfx_overlay_is_sprite(uint8_t opcode)
{
    return opcode == 15u || opcode == 16u || opcode == 17u || opcode == 19u ||
           opcode == 20u || opcode == 21u;
}

/* Keep the original scan for legacy banks and for checking generated banks
 * against the renderer's bounds rules on the host. */
static inline uint32_t
sc64_weapon_source_vfx_scan_bounds(void)
{
#if !defined(SC64_WEAPON_SOURCE_BANK_VERSION) || \
    SC64_WEAPON_SOURCE_BANK_VERSION != 1
    return SC64_WEAPON_SOURCE_VFX_BOUNDS_INVALID;
#else
    Sc64WeaponSourceVfxBoundsWork work = {0};
    for (uint32_t i = 0; i < SC64_WEAPON_SOURCE_FRAME_COUNT; ++i) {
        const Sc64WeaponSourceFrame *frame = &sc64_weapon_source_frames[i];
        sc64_weapon_source_vfx_bounds_include_frame(&work,
            frame->x, frame->y, frame->mirror_x, frame->w, frame->h,
            frame->canvas_w, frame->canvas_h);
        if (work.invalid) break;
    }
    for (uint32_t i = 0; !work.invalid &&
         i < SC64_WEAPON_SOURCE_OVERLAY_COUNT; ++i) {
        const Sc64WeaponSourceOverlay *overlay = &sc64_weapon_source_overlays[i];
        /* A future positional opcode or renderer transform must opt into a
         * new bound definition; until then this cache disables culling. */
        if (!sc64_weapon_source_vfx_overlay_is_image(overlay->opcode)) {
            work.invalid = 1;
            break;
        }
        sc64_weapon_source_vfx_bounds_include_child_offset(
            &work, overlay->x, overlay->y);
    }
    for (uint32_t i = 0; !work.invalid &&
         i < SC64_WEAPON_SOURCE_LO_OFFSET_COUNT; ++i) {
        sc64_weapon_source_vfx_bounds_include_child_offset(&work,
            sc64_weapon_source_lo_offsets[i].x,
            sc64_weapon_source_lo_offsets[i].y);
    }
    return sc64_weapon_source_vfx_bounds_pack(&work);
#endif
}

static inline uint32_t
sc64_weapon_source_vfx_cached_bounds(void)
{
#ifdef SC64_WEAPON_SOURCE_GLOBAL_BOUNDS_V1
    return SC64_WEAPON_SOURCE_GLOBAL_BOUNDS_V1;
#else
    static uint32_t cached;
    if (cached == SC64_WEAPON_SOURCE_VFX_BOUNDS_UNKNOWN)
        cached = sc64_weapon_source_vfx_scan_bounds();
    return cached;
#endif
}

/* Optional generated bounds apply only to exact immutable bank profiles.
 * Unknown banks, synthetic/stack copies and invalid entries use the original
 * global envelope. Integer-address checks avoid unrelated-pointer arithmetic. */
static inline uint32_t
sc64_weapon_source_vfx_profile_bounds(const Sc64WeaponSourceAttackProfile *profile)
{
    uint32_t global = sc64_weapon_source_vfx_cached_bounds();
#if defined(SC64_WEAPON_SOURCE_PROFILE_BOUNDS_VERSION) && \
    SC64_WEAPON_SOURCE_PROFILE_BOUNDS_VERSION == 1
    if ((global & UINT32_C(0xc0000000)) == SC64_WEAPON_SOURCE_VFX_BOUNDS_VALID && profile) {
        uintptr_t base = (uintptr_t)(const void *)sc64_weapon_source_profiles;
        uintptr_t addr = (uintptr_t)(const void *)profile;
        if (addr >= base) {
            uintptr_t offset = addr - base;
            if (offset % sizeof(sc64_weapon_source_profiles[0]) == 0) {
                uintptr_t index = offset / sizeof(sc64_weapon_source_profiles[0]);
                if (index < SC64_WEAPON_SOURCE_PROFILE_COUNT &&
                    index < sizeof(sc64_weapon_source_profile_bounds) / sizeof(sc64_weapon_source_profile_bounds[0])) {
                    uint32_t value = sc64_weapon_source_profile_bounds[index];
                    if ((value & UINT32_C(0xc0000000)) == SC64_WEAPON_SOURCE_VFX_BOUNDS_VALID)
                        return value;
                }
            }
        }
    }
#else
    (void)profile;
#endif
    return global;
}

static inline int
sc64_weapon_source_vfx_motion_has_proven_bounds(uint8_t bullet_type)
{
    switch (bullet_type) {
    case SC64_SOURCE_BULLET_FLY:
    case SC64_SOURCE_BULLET_APPEAR_TARGET_UNIT:
    case SC64_SOURCE_BULLET_PERSIST_TARGET_POS:
    case SC64_SOURCE_BULLET_APPEAR_TARGET_POS:
    case SC64_SOURCE_BULLET_APPEAR_SOURCE:
    case SC64_SOURCE_BULLET_SELF_DESTRUCT:
    case SC64_SOURCE_BULLET_ATTACK_TARGET_POS:
        return 1;
    default:
        return 0;
    }
}

static inline int
sc64_weapon_source_vfx_launch_origin_checked(
    const Sc64WeaponSourceAttackProfile *profile, uint8_t direction,
    int x, int y, int *launch_x, int *launch_y)
{
    if (!profile || !launch_x || !launch_y || direction > 31u) return 0;
    const int16_t *v = sc64_weapon_source_direction_q8[direction];
    int64_t lx = (int64_t)x +
        ((int64_t)profile->forward_offset * v[0]) / 512;
    int64_t ly = (int64_t)y +
        ((int64_t)profile->forward_offset * v[1]) / 512 -
        (int64_t)profile->upward_offset / 2;
    if (lx < INT_MIN || lx > INT_MAX || ly < INT_MIN || ly > INT_MAX)
        return 0;
    *launch_x = (int)lx;
    *launch_y = (int)ly;
    return 1;
}

static inline int
sc64_weapon_source_vfx_anchor_may_be_visible(int x, int y,
                                              int camx, int camy)
{
    return (uint32_t)x - (uint32_t)camx < 240u &&
           (uint32_t)y - (uint32_t)camy < 108u;
}

/* A straight or stationary trace can only place visible source art around
 * these anchors: actor x0, computed launch, and target x1. The projectile
 * position function interpolates within launch->target (or returns a
 * stationary endpoint), so every timeline frame and SPROL birth is enclosed
 * by that endpoint box. Child image placement is one-level only: draw_image
 * does not recursively draw child overlays. The bank-derived frame+offset
 * radius includes normal/mirror crop origins and all LO table offsets. */
static inline int
sc64_weapon_source_vfx_trace_parts_provably_offscreen_resolved(
    Sc64WeaponSourceVfxKey key, const Sc64WeaponSourceAttackProfile *profile,
    int x0, int y0, int x1, int y1, int camx, int camy,
    unsigned parts, int collects_trail)
{
    if (!profile || !profile->projectile_image) return 0;
    /* The projectile-only FOLLOW preview currently uses the captured
     * straight segment in trace_position_motion(), including child births.
     * Keep this proof scoped to raster work with no trail pick output. */
    int captured_follow = profile->weapon_bullet_type == SC64_SOURCE_BULLET_FOLLOW &&
                          parts == SC64_TRACE_PROJECTILE && !collects_trail;
    if (!captured_follow && !sc64_weapon_source_vfx_motion_has_proven_bounds(
            profile->weapon_bullet_type)) return 0;
    /* Normal map coordinates fit signed 16 bits. The largest possible
     * signed-byte source offset times a signed 16-bit direction component,
     * the camera subtraction and 15-bit radius all fit in int32_t. Keep the
     * wide path below for synthetic/extreme inputs and invalid directions. */
    if ((uint32_t)x0 + 32768u <= 65535u &&
        (uint32_t)y0 + 32768u <= 65535u &&
        (uint32_t)x1 + 32768u <= 65535u &&
        (uint32_t)y1 + 32768u <= 65535u &&
        (uint32_t)camx + 32768u <= 65535u &&
        (uint32_t)camy + 32768u <= 65535u && key.direction <= 31u) {
        uint16_t rx, ry;
        uint32_t global_bounds = sc64_weapon_source_vfx_cached_bounds();
        if (!sc64_weapon_source_vfx_bounds_unpack(global_bounds, &rx, &ry)) return 0;
        const int16_t *v = sc64_weapon_source_direction_q8[key.direction];
        int lx = x0 + ((int)profile->forward_offset * v[0]) / 512;
        int ly = y0 + ((int)profile->forward_offset * v[1]) / 512 -
                 (int)profile->upward_offset / 2;
        int lo_x = x0, hi_x = x0, lo_y = y0, hi_y = y0;
        if (lx < lo_x) lo_x = lx;
        if (lx > hi_x) hi_x = lx;
        if (x1 < lo_x) lo_x = x1;
        if (x1 > hi_x) hi_x = x1;
        if (ly < lo_y) lo_y = ly;
        if (ly > hi_y) hi_y = ly;
        if (y1 < lo_y) lo_y = y1;
        if (y1 > hi_y) hi_y = y1;
        lo_x -= camx; hi_x -= camx; lo_y -= camy; hi_y -= camy;
        if (hi_x + (int)rx < 0 || lo_x - (int)rx >= 240 ||
            hi_y + (int)ry < 0 || lo_y - (int)ry >= 108) return 1;
#if defined(SC64_WEAPON_SOURCE_PROFILE_BOUNDS_VERSION) && \
    SC64_WEAPON_SOURCE_PROFILE_BOUNDS_VERSION == 1
        uint32_t profile_bounds = sc64_weapon_source_vfx_profile_bounds(profile);
        if (profile_bounds == global_bounds ||
            !sc64_weapon_source_vfx_bounds_unpack(profile_bounds, &rx, &ry)) return 0;
        return hi_x + (int)rx < 0 || lo_x - (int)rx >= 240 ||
               hi_y + (int)ry < 0 || lo_y - (int)ry >= 108;
#else
        return 0;
#endif
    }
    if (captured_follow) return 0;
    int64_t dx = (int64_t)x1 - x0, dy = (int64_t)y1 - y0;
    uint64_t abs_dx = (uint64_t)(dx < 0 ? -dx : dx);
    uint64_t abs_dy = (uint64_t)(dy < 0 ? -dy : dy);
    /* trace_position multiplies a signed endpoint delta by traveled distance.
     * A 0xffff-pixel span bounds that product below INT64_MAX because
     * distance_raw <= 512 * (abs_dx + abs_dy). Longer synthetic/API inputs
     * fail closed before any launch or interpolation arithmetic. */
    if (abs_dx > UINT16_MAX || abs_dy > UINT16_MAX) return 0;
    uint16_t radius_x, radius_y;
    uint32_t bounds = sc64_weapon_source_vfx_cached_bounds();
    if (!sc64_weapon_source_vfx_bounds_unpack(bounds, &radius_x, &radius_y))
        return 0;
    int launch_x, launch_y;
    if (!sc64_weapon_source_vfx_launch_origin_checked(profile, key.direction,
            x0, y0, &launch_x, &launch_y)) return 0;
    int64_t lo_x = x0, hi_x = x0, lo_y = y0, hi_y = y0;
    if (launch_x < lo_x) lo_x = launch_x;
    if (launch_x > hi_x) hi_x = launch_x;
    if (x1 < lo_x) lo_x = x1;
    if (x1 > hi_x) hi_x = x1;
    if (launch_y < lo_y) lo_y = launch_y;
    if (launch_y > hi_y) hi_y = launch_y;
    if (y1 < lo_y) lo_y = y1;
    if (y1 > hi_y) hi_y = y1;
    return sc64_weapon_source_vfx_bounds_miss_clip(lo_x, hi_x, lo_y, hi_y,
        camx, camy, radius_x, radius_y);
}

static inline int
sc64_weapon_source_vfx_trace_provably_offscreen_resolved(
    Sc64WeaponSourceVfxKey key, const Sc64WeaponSourceAttackProfile *profile,
    int x0, int y0, int x1, int y1, int camx, int camy)
{
    return sc64_weapon_source_vfx_trace_parts_provably_offscreen_resolved(
        key, profile, x0, y0, x1, y1, camx, camy, SC64_TRACE_ALL, 0);
}

static inline int
sc64_weapon_source_vfx_trace_provably_offscreen(uint32_t packed,
                                                 int x0,int y0,int x1,int y1,int camx,int camy)
{
    Sc64WeaponSourceVfxKey key;
    if (!sc64_weapon_source_vfx_unpack(packed,&key)) return 0;
    return sc64_weapon_source_vfx_trace_provably_offscreen_resolved(key,
        sc64_weapon_source_trace_profile(packed),x0,y0,x1,y1,camx,camy);
}

static int
sc64_weapon_source_vfx_sprite_birth_offset(const Sc64WeaponSourceOverlay *overlay,
    const Sc64WeaponSourceAnimation *anim, uint32_t tick, uint8_t direction,
    int *dx, int *dy)
{
    const Sc64WeaponSourceImage *parent =
        sc64_weapon_source_image_lookup(overlay->parent_image);
    int mirror = 0;
    uint16_t frame = sc64_weapon_source_vfx_source_frame(parent, anim, tick,
                                                         direction, &mirror);
    int16_t x, y;
    if (frame == UINT16_MAX ||
        !sc64_weapon_source_lo_lookup(overlay->parent_image, overlay->lo_index,
                                     frame, 0, &x, &y)) return 0;
    *dx = mirror ? -x : x;
    *dy = y;
    return 1;
}

/* The low bits preserve the u16 event index and an eight-birth window
 * within a clamped world Y. The first two keys allow a painter to draw
 * one child and queue its successor with a single overlay walk. */
enum { SC64_WEAPON_TRAIL_Y_SHIFT = 19 };
typedef struct {
    uint32_t after, key, following;
    const Sc64WeaponSourceImage *image;
    const Sc64WeaponSourceFrame *frame;
    uint16_t image_id;
    int x, y, mirror;
} Sc64WeaponTrailPick;

static inline void
sc64_weapon_source_vfx_paint_trail(const Sc64WeaponTrailPick *trail)
{
    sc64_weapon_source_vfx_draw_image_frame_resolved(
        trail->image_id, trail->image, trail->frame, trail->mirror, trail->x, trail->y);
}

/* Draw attached image overlays and independently spawned sprite trails from
 * the generated event stream. A looping SPROL stream keeps at most eight live
 * occurrences; each sprite is placed at its authored birth position. */
static inline void
sc64_weapon_source_vfx_draw_overlays_motion(const Sc64WeaponSourceAnimation *anim,
                                     uint32_t timeline_tick,
                                     uint32_t child_clock,
                                     uint16_t parent_image,
                                     uint16_t parent_frame,
                                     int world_x, int world_y,
                                     uint8_t direction,
                                     int parent_mirror,
                                     int relative_to_release,
                                     const Sc64WeaponSourceAttackProfile *motion,
                                     int x0, int y0, int x1, int y1,
                                     uint32_t stage_start,
                                     const Sc64WeaponSourceMotion *prepared,
                                     unsigned parts, Sc64WeaponTrailPick *trail)
{
    if (!anim || anim->overlay_first > SC64_WEAPON_SOURCE_OVERLAY_COUNT ||
        anim->overlay_count > SC64_WEAPON_SOURCE_OVERLAY_COUNT - anim->overlay_first)
        return;
    for (uint16_t i = 0; i < anim->overlay_count; ++i) {
        const Sc64WeaponSourceOverlay *overlay =
            &sc64_weapon_source_overlays[anim->overlay_first + i];
        if (overlay->parent_image != parent_image ||
            !sc64_weapon_source_vfx_overlay_is_image(overlay->opcode)) continue;
        if ((parts & SC64_TRACE_ATTACKER) &&
            !(parts & sc64_weapon_source_vfx_attacker_part(overlay->opcode)))
            continue;
        if ((parts & (SC64_TRACE_WITHOUT_FLIGHT_TRAILS | SC64_TRACE_WITHOUT_IMPACT_CHILD)) &&
            overlay->opcode == 15u) continue;
        if ((parts & (SC64_TRACE_ONLY_FLIGHT_TRAILS | SC64_TRACE_ONLY_IMPACT_CHILD)) &&
            overlay->opcode != 15u) continue;
        int64_t base_trigger = relative_to_release ? overlay->relative_tick :
                                                    (int64_t)overlay->source_tick;
        uint32_t loop_len = anim->loop_pc != UINT32_MAX &&
                            overlay->source_tick >= anim->loop_source_tick &&
                            anim->duration_ticks > anim->loop_source_tick ?
            anim->duration_ticks - anim->loop_source_tick : 0;
        if ((int64_t)timeline_tick < base_trigger) continue;
        /* timeline_tick >= base_trigger here, so the span is non-negative. */
        uint64_t span = (uint64_t)((int64_t)timeline_tick - base_trigger);
        uint32_t last_iteration = !loop_len ? 0 :
            span <= UINT32_MAX ? (uint32_t)span / loop_len :
                                 (uint32_t)(span / loop_len);
        int sprite = sc64_weapon_source_vfx_overlay_is_sprite(overlay->opcode);
        uint32_t first_iteration = sprite && last_iteration >= 7u ?
                                   last_iteration - 7u : 0u;
        int source_dx = overlay->x, source_dy = overlay->y;
        if (overlay->opcode == 13u || overlay->opcode == 14u) {
            int16_t lo_dx, lo_dy;
            if (!sc64_weapon_source_lo_lookup(parent_image, overlay->lo_index,
                                              parent_frame, overlay->aux,
                                              &lo_dx, &lo_dy)) continue;
            source_dx = lo_dx;
            source_dy = lo_dy;
        }
        if (parent_mirror) source_dx = -source_dx;
        const Sc64WeaponSourceAnimation *child_init =
            sc64_weapon_source_animation_lookup(overlay->image_id, 0u);
        uint32_t child_life = child_init ? child_init->duration_ticks : 1u;
        if (child_init && child_init->loop_pc != UINT32_MAX) child_life = UINT32_MAX;
        if (!child_life) child_life = 1u;
        for (uint32_t iteration = first_iteration; iteration <= last_iteration; ++iteration) {
            int64_t trigger = base_trigger + (int64_t)iteration * loop_len;
            int64_t child_age_signed = (int64_t)child_clock - trigger;
            if (child_age_signed < 0 || child_age_signed >= child_life) continue;
            uint32_t child_age = (uint32_t)child_age_signed;
            int child_dx = source_dx, child_dy = source_dy;
            if (overlay->opcode == 21u) {
                /* SPROLUSELO samples the parent's frame at sprite birth.
                 * Later parent animation frames cannot move that sprite. */
                uint64_t birth_tick = (uint64_t)overlay->source_tick +
                                      (uint64_t)iteration * loop_len;
                if (birth_tick > UINT32_MAX ||
                    !sc64_weapon_source_vfx_sprite_birth_offset(overlay, anim,
                        (uint32_t)birth_tick, direction, &child_dx, &child_dy)) continue;
            }
            int draw_x = world_x, draw_y = world_y;
            if (sprite && motion) {
                int born_x, born_y;
                int64_t moving_age = (int64_t)stage_start + trigger;
                if (moving_age < 0) moving_age = 0;
                if (moving_age > UINT32_MAX ||
                    !sc64_weapon_source_trace_position_motion(motion, x0, y0, x1, y1,
                        (uint32_t)moving_age, &born_x, &born_y, prepared)) continue;
                draw_x = born_x;
                draw_y = born_y;
            }
            const Sc64WeaponSourceImage *child_image =
                sc64_weapon_source_image_lookup(overlay->image_id);
            if (!child_image || !child_image->frame_count ||
                child_image->frame_first >= SC64_WEAPON_SOURCE_FRAME_COUNT ||
                child_image->modifier > 10u) continue;
            /* child_init is the same keyed Init lookup used to determine
             * lifetime, but retain key checks before reusing it. */
            const Sc64WeaponSourceAnimation *child_anim =
                child_init && child_init->image_id == overlay->image_id &&
                child_init->animation_id == 0u ? child_init :
                sc64_weapon_source_animation_lookup(overlay->image_id, 0u);
            int child_mirror = 0;
            uint16_t child_frame_id = sc64_weapon_source_vfx_source_frame(
                child_image, child_anim, child_age, direction, &child_mirror);
            if (child_frame_id == UINT16_MAX) continue;
            const Sc64WeaponSourceFrame *child_frame =
                sc64_weapon_source_vfx_frame_resolved(child_image, child_frame_id);
            if (!child_frame) continue;
            draw_x += child_dx / 2;
            draw_y += child_dy / 2;
            if (trail) {
                unsigned row = draw_y < 0 ? 0u : draw_y > 8191 ? 8191u : (unsigned)draw_y;
                uint32_t key = (row << SC64_WEAPON_TRAIL_Y_SHIFT) |
                    ((uint32_t)i << 3) | (iteration - first_iteration);
                if (trail->after != UINT32_MAX && key <= trail->after) continue;
                if (key < trail->key) {
                    *trail = (Sc64WeaponTrailPick){trail->after, key, trail->key,
                        child_image, child_frame, overlay->image_id, draw_x, draw_y, child_mirror};
                } else if (key < trail->following) {
                    trail->following = key;
                }
            } else {
                sc64_weapon_source_vfx_draw_image_frame_resolved(
                    overlay->image_id, child_image, child_frame, child_mirror, draw_x, draw_y);
            }
        }
    }
}

/* Preserve the existing standalone overlay entry point for other users. */
static void __attribute__((unused))
sc64_weapon_source_vfx_draw_overlays(const Sc64WeaponSourceAnimation *anim,
                                     uint32_t timeline_tick, uint32_t child_clock,
                                     uint16_t parent_image, uint16_t parent_frame,
                                     int world_x, int world_y, uint8_t direction,
                                     int parent_mirror, int relative_to_release,
                                     const Sc64WeaponSourceAttackProfile *motion,
                                     int x0, int y0, int x1, int y1,
                                     uint32_t stage_start)
{
    sc64_weapon_source_vfx_draw_overlays_motion(anim, timeline_tick, child_clock,
        parent_image, parent_frame, world_x, world_y, direction, parent_mirror,
        relative_to_release, motion, x0, y0, x1, y1, stage_start, 0, 0, 0);
}

/* Draw the projectile stream from its generated Init/attack/Death image
 * timelines. This is presentation-only: it uses the packed tracer identity
 * and captured endpoints, and never changes simulation or saved fields. */
/* The generated animation table is ordered by image, then animation id. */
static void __attribute__((noinline))
sc64_vfx_projectile_animations(uint16_t image_id,
    const Sc64WeaponSourceAnimation **init,
    const Sc64WeaponSourceAnimation **death,
    const Sc64WeaponSourceAnimation **flight)
{
    *init=0; *death=0; *flight=0;
#ifdef SC64_WEAPON_SOURCE_INDEXED_IMAGE_MAX
    if (image_id > SC64_WEAPON_SOURCE_INDEXED_IMAGE_MAX) return;
    unsigned lo = sc64_vfx_anim_start[image_id];
    unsigned end = lo + sc64_vfx_anim_count[image_id];
#else
    unsigned lo = 0, end = SC64_WEAPON_SOURCE_ANIMATION_COUNT, hi = end;
    while(lo<hi) { unsigned mid=lo+(hi-lo)/2;
        if(sc64_weapon_source_animations[mid].image_id<image_id) lo=mid+1;
        else hi=mid;
    }
#endif
    while(lo<end) {
        const Sc64WeaponSourceAnimation *a=&sc64_weapon_source_animations[lo++];
        if(a->image_id!=image_id || a->animation_id>2) break;
        if(a->animation_id==0 && !*init) *init=a;
        else if(a->animation_id==1 && !*death) *death=a;
        else if(a->animation_id==2 && !*flight) *flight=a;
    }
}

static inline int
sc64_weapon_source_has_independent_trails(uint16_t image)
{
    return image == 521 || image == 528 || image == 529 || image == 532;
}

/* `prepared` is nullable; when given it must be the motion prepared for this
 * profile from the trace's launch point to (x1,y1). */
static inline void
sc64_weapon_source_vfx_draw_trace_parts(Sc64WeaponSourceVfxKey key,
                                     const Sc64WeaponSourceAttackProfile *p,
                                     int x0, int y0, int x1, int y1, int live,
                                     uint32_t gba_age,
                                     const Sc64WeaponSourceMotion *prepared, unsigned parts,
                                     int actor_x, int actor_y, Sc64WeaponTrailPick *trail)
{
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    u32 section_start=gba_clock();
#endif
    if (!live) return;
    if (!p || !p->projectile_image) return;
    int launch_x, launch_y;
    sc64_weapon_source_trace_launch_origin(p, key.direction, x0, y0,
                                          &launch_x, &launch_y);
    const Sc64WeaponSourceImage *image =
        sc64_weapon_source_image_lookup(p->projectile_image);
    if (!image || !image->source_frame_count ||
        image->frame_first >= SC64_WEAPON_SOURCE_FRAME_COUNT) return;

    Sc64WeaponSourceMotion motion = prepared ? *prepared :
        sc64_weapon_source_motion_prepare(p, launch_x, launch_y, x1, y1);
    Sc64WeaponSourceProfileTicks ticks;
    sc64_weapon_source_profile_ticks(p, &ticks);
    if (!sc64_weapon_source_trace_has_duration_ticks(p, &motion, &ticks)) return;
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    diag_motion+=gba_clock()-section_start; section_start=gba_clock();
#endif
    uint32_t attack_age = sc64_weapon_source_vfx_source_tick(gba_age);
    uint32_t release_ticks = sc64_weapon_source_trace_release_ticks(p);
    /* The captured tracer begins at attack-init. Keep the attacker animation
     * on its absolute source clock, then start the projectile at attackwith. */
    if (parts & SC64_TRACE_ATTACKER) {
        const Sc64WeaponSourceAnimation *actor_anim =
            sc64_weapon_source_animation_lookup(p->attack_image, p->attack_anim);
        const Sc64WeaponSourceImage *actor_image =
            sc64_weapon_source_image_lookup(p->attack_image);
        if (actor_anim && actor_image && p->attackwith_tick != UINT16_MAX) {
            int actor_mirror = 0;
            uint16_t actor_frame = sc64_weapon_source_vfx_source_frame(
                actor_image, actor_anim, attack_age, key.direction, &actor_mirror);
            (void)actor_mirror;
            sc64_weapon_source_vfx_draw_overlays_motion(actor_anim,
                attack_age, attack_age, p->attack_image, actor_frame, actor_x, actor_y,
                key.direction, actor_mirror, 0, 0, x0, y0, x1, y1, 0, 0, parts, 0);
        }
    }
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    diag_actor+=gba_clock()-section_start; section_start=gba_clock();
#endif
    if (!(parts & SC64_TRACE_PROJECTILE) || attack_age < release_ticks) return;
    uint32_t source_age = attack_age - release_ticks;
    const Sc64WeaponSourceAnimation *init, *flight_anim, *death;
    sc64_vfx_projectile_animations(image->image_id,&init,&death,&flight_anim);
    int moving = !sc64_weapon_source_bullet_is_stationary(p->weapon_bullet_type);
    uint32_t flight_ticks = moving ? motion.flight : 0;
#ifdef SC64_WEAPON_SOURCE_TICKS_CACHE
    uint32_t init_ticks = ticks.startup;
    uint32_t death_ticks = death ? ticks.death : 0u;
#else
    uint32_t init_ticks = sc64_weapon_source_trace_startup_ticks(p);
    uint32_t death_ticks = death ?
        sc64_weapon_source_animation_visual_ticks(death) : 0u;
#endif
    uint64_t projectile_visual_end = (uint64_t)init_ticks +
        (moving ? flight_ticks : 0u) + death_ticks;
    if (projectile_visual_end > UINT32_MAX) projectile_visual_end = UINT32_MAX;
    /* The tracer can outlive its projectile to finish the actor recovery
     * pose. Stop the projectile and impact children at their own finite end. */
    if (source_age >= (uint32_t)projectile_visual_end) return;
    const int only_trails = (parts & SC64_TRACE_ONLY_FLIGHT_TRAILS) != 0;
    const int carry_trails = sc64_weapon_source_has_independent_trails(image->image_id);
    if (only_trails && (!flight_anim || source_age < init_ticks || !flight_ticks ||
                        (!carry_trails && source_age - init_ticks >= flight_ticks))) return;

    const int only_impact = (parts & SC64_TRACE_ONLY_IMPACT_CHILD) != 0;
    if (only_impact && (!death || source_age < init_ticks + flight_ticks)) return;

    const Sc64WeaponSourceAnimation *active = init;
    uint32_t local_tick = source_age;
    if (source_age >= init_ticks) {
        uint32_t after_init = source_age - init_ticks;
        if (moving && after_init < flight_ticks) {
            active = flight_anim;
            local_tick = after_init;
        } else {
            active = death;
            local_tick = moving ? after_init - flight_ticks : after_init;
        }
    }
    int px, py;
    uint32_t projectile_age = source_age > init_ticks ? source_age - init_ticks : 0;
    if (!sc64_weapon_source_trace_position_motion(p, launch_x, launch_y, x1, y1,
                                                   projectile_age, &px, &py, &motion)) return;
    uint8_t active_id = active ? active->animation_id : 0u;
    int projectile_mirror = 0;
    uint16_t projectile_frame = sc64_weapon_source_vfx_source_frame(
        image, active, local_tick, key.direction, &projectile_mirror);
    /* The old wrapper was called with image->image_id, which can differ from
     * the key that produced the current pointer. Resolve that key again before
     * reusing image, animation, or frame records. */
    uint16_t draw_image_id = image->image_id;
    const Sc64WeaponSourceImage *draw_image = image;
    if (draw_image_id != p->projectile_image)
        draw_image = sc64_weapon_source_image_lookup(draw_image_id);
    const Sc64WeaponSourceAnimation *draw_anim = active &&
        active->image_id == draw_image_id &&
        active->animation_id == active_id ? active :
        sc64_weapon_source_animation_lookup(draw_image_id, active_id);
    int draw_mirror = projectile_mirror;
    uint16_t draw_frame_id = projectile_frame;
    /* Preserve draw_image's historical NULL-active behavior: it samples
     * animation zero, even though overlay placement uses the NULL fallback.
     * Re-sample as well when the keyed image/animation pointer differs. */
    if (!active || draw_image != image || draw_anim != active) {
        draw_frame_id = draw_image ? sc64_weapon_source_vfx_source_frame(
            draw_image, draw_anim, local_tick, key.direction, &draw_mirror) :
            UINT16_MAX;
    }
    if (!only_trails && !only_impact && draw_image && draw_frame_id != UINT16_MAX) {
        const Sc64WeaponSourceFrame *draw_frame =
            sc64_weapon_source_vfx_frame_resolved(draw_image, draw_frame_id);
        if (draw_frame)
            sc64_weapon_source_vfx_draw_image_frame_resolved(
                draw_image_id, draw_image, draw_frame, draw_mirror, px, py);
    }

#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    diag_projectile+=gba_clock()-section_start; section_start=gba_clock();
#endif
    /* Child images from each missile script remain independent while their
     * own Init animation is alive. This covers projectile trails and impact
     * sparks as well as ordinary IMGOL/SPROL records. */
    if (!only_trails && init && source_age < init_ticks)
        sc64_weapon_source_vfx_draw_overlays(init, source_age, source_age,
            image->image_id, projectile_frame, px, py, key.direction,
            projectile_mirror, 0, 0, launch_x, launch_y, x1, y1, 0);
    if (!only_trails && death && source_age >= init_ticks + (moving ? flight_ticks : 0u)) {
        uint32_t death_age = source_age - init_ticks - (moving ? flight_ticks : 0u);
        sc64_weapon_source_vfx_draw_overlays_motion(death, death_age, death_age,
            image->image_id, projectile_frame, px, py, key.direction,
            projectile_mirror, 0, p, launch_x, launch_y, x1, y1,
            flight_ticks, &motion,
            parts & (SC64_TRACE_WITHOUT_IMPACT_CHILD | SC64_TRACE_ONLY_IMPACT_CHILD), 0);
    }
    if (flight_anim && source_age >= init_ticks && flight_ticks &&
        (projectile_age < flight_ticks ||
         (carry_trails && !(parts & SC64_TRACE_WITHOUT_FLIGHT_TRAILS)))) {
        /* Emission stops at impact. Existing sprites keep their fixed birth
         * anchor and continue on their own animation clock. */
        uint32_t emission_tick = projectile_age < flight_ticks ?
            projectile_age : flight_ticks - 1u;
        unsigned trail_parts = parts & (SC64_TRACE_WITHOUT_FLIGHT_TRAILS | SC64_TRACE_ONLY_FLIGHT_TRAILS);
        if (projectile_age >= flight_ticks) trail_parts = SC64_TRACE_ONLY_FLIGHT_TRAILS;
        sc64_weapon_source_vfx_draw_overlays_motion(flight_anim, emission_tick,
            projectile_age, image->image_id, projectile_frame, px, py,
            key.direction, projectile_mirror, 0, p, launch_x, launch_y, x1, y1, 0, &motion,
            trail_parts, trail);
    }

#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    diag_children+=gba_clock()-section_start;
#endif
}

static inline void
sc64_weapon_source_vfx_draw_trace_resolved(Sc64WeaponSourceVfxKey key,
                                     const Sc64WeaponSourceAttackProfile *p,
                                     int x0, int y0, int x1, int y1, int live,
                                     uint32_t gba_age)
{
    sc64_weapon_source_vfx_draw_trace_parts(key, p, x0, y0, x1, y1, live,
                                            gba_age, 0, SC64_TRACE_ALL, x0, y0, 0);
}

static inline void
sc64_weapon_source_vfx_draw_trace_ex(uint32_t packed,int x0,int y0,int x1,int y1,int live,uint32_t age)
{
    Sc64WeaponSourceVfxKey key;
    if (!live || !sc64_weapon_source_vfx_unpack(packed,&key)) return;
    sc64_weapon_source_vfx_draw_trace_resolved(key,sc64_weapon_source_trace_profile(packed),x0,y0,x1,y1,live,age);
}

static inline void
sc64_weapon_source_vfx_draw_trace(uint32_t packed,
                                  int x0, int y0, int x1, int y1, int live,
                                  uint32_t gba_age)
{
    sc64_weapon_source_vfx_draw_trace_ex(packed, x0, y0, x1, y1, live, gba_age);
}
#endif

#endif
