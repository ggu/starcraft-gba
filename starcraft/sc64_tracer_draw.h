/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Tracer drawing for the shared game renderer. Included by game.c. */
#define SC64_WEAPON_VFX_VISIBLE(x,y) currently_visible((x)+camx,(y)+camy-12)
#include "sc64_weapon_vfx_render.h"
#undef SC64_WEAPON_VFX_VISIBLE
#ifdef FRONTIER_FIELD_MARKING
#include "frontier_field_effect_marks.h"
#endif
#ifdef SC64_TANK_SOURCE_VFX
#include "sc64_tank_source_vfx_render.h"
#endif

#ifdef SC64_WEAPON_SOURCE_VFX
#include "sc64_weapon_source_vfx_render.h"
#ifdef SC64_BATTLECRUISER_YAMATO_ART_EXPERIMENT
#include "sc64_yamato_raster_adapter.h"
#endif
#endif

#if defined(SC64_WEAPON_SOURCE_VFX) && defined(GBA_SCENE_CLIP) && \
    !defined(SC64_DISABLE_EMPTY_TRACER_VIEW)
#define SC64_TRACER_EMPTY_VIEW 1
enum {
    SC64_TRACER_VIEW_MAY_DRAW,
    SC64_TRACER_VIEW_UNCHECKED,
    SC64_TRACER_VIEW_HIDDEN
};
static u8 sc64_tracer_view;
static int sc64_tracer_view_is_hidden(void);
#endif


static void __attribute__((noinline))
draw_tracer_parts(int i, unsigned parts
#ifdef SC64_WEAPON_SOURCE_VFX
                  , Sc64WeaponTrailPick *trail
#endif
                  )
{
#ifndef SC64_WEAPON_SOURCE_VFX
    (void)parts;
#endif
#ifdef SC64_BATTLECRUISER_YAMATO_ART_EXPERIMENT
    int ys=sc64_weapon_vfx_style(tracers[i].color);
    if (ys==SC64_YAMATO_TRAIL_STYLE || ys==SC64_YAMATO_IMPACT_STYLE) {
        if (!(parts & SC64_TRACE_PROJECTILE)) return;
        int age=sc64_tracer_duration(i)-tracers[i].life;
        unsigned p=(unsigned)tracers[i].color&7u;
        unsigned source_age=(unsigned)(age<=0?0:age-1);
        source_age-= (source_age+p)/5u;
        if (ys==SC64_YAMATO_TRAIL_STYLE && source_age<6u)
            sc64_yamato_raster_draw(542,(source_age/2u)*17u,
                                     ((unsigned)tracers[i].color>>3)&31u,tracers[i].x0,tracers[i].y0);
        if (ys==SC64_YAMATO_IMPACT_STYLE && source_age<28u)
            sc64_yamato_raster_draw(544,source_age/2u,0,tracers[i].x0,tracers[i].y0);
        return;
    }
#endif
#ifdef SC64_WEAPON_SOURCE_VFX
    if(sc64_weapon_source_vfx_is_tagged((uint32_t)tracers[i].color)) {
        uint32_t packed=(uint32_t)tracers[i].color;
        Sc64WeaponSourceVfxKey key;
        if (!sc64_weapon_source_vfx_unpack(packed,&key)) return;
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
        u32 dt=gba_clock();
#endif
        const Sc64WeaponSourceAttackProfile *profile=0;
        Sc64WeaponSourceMotion slot_motion;
        const Sc64WeaponSourceMotion *prepared=0;
        if (!sc64_trace_slots[i].profile_plus1) sc64_trace_slot_prepare(i,key);
        if (sc64_trace_slots[i].profile_plus1) {
            const Sc64TraceSlot *ts=&sc64_trace_slots[i];
            profile=&sc64_weapon_source_profiles[ts->profile_plus1-1u];
            slot_motion.distance=(uint64_t)ts->root<<9;
            slot_motion.flight=ts->flight;
            prepared=&slot_motion;
        }
#if defined(SC64_TRACE_PROFILE_INDEX_CACHE) && defined(SC64_TRACE_DURATION_CACHE)
        if(!profile) {
            unsigned cached=sc64_trace_durations[i]>>8;
            profile=sc64_trace_cached_profile(cached,key);
        }
#endif
        if(!profile) profile=sc64_weapon_source_profile_lookup(
            key.actor_raw,key.weapon_id,key.target_air,key.variant);
        if (!(parts & SC64_TRACE_PROJECTILE) && (!profile || !profile->overlay_count)) return;
        int actor_x = tracers[i].x0, actor_y = tracers[i].y0;
#ifdef SC64_PROJECTILE_DEPTH
        if ((parts & SC64_TRACE_ATTACKER_IMAGE) && !(parts & ~SC64_TRACE_ATTACKER_IMAGE)) {
            int ref = sc64_trace_slots[i].attacker_plus1 - 1;
            if (ref < 0 || !target_alive(ref)) return;
            int raw;
            if (ref < MAX_UNITS) {
                const Unit *q = &u[ref];
                raw = q->raw_type >= 0 ? q->raw_type : sc64_race_raw_unit(q->type);
            } else {
                const Building *q = &b[ref - MAX_UNITS];
                raw = q->raw_type >= 0 ? q->raw_type : sc64_race_raw_building(q->type);
            }
            if (raw != key.actor_raw) return;
            actor_x = target_x(ref);
            actor_y = target_y(ref);
        }
#endif
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
        diag_lookup+=gba_clock()-dt; dt=gba_clock();
#endif
#ifdef SC64_WEAPON_SOURCE_VFX_OFFSCREEN_CULL
        /* Projectile endpoints bound the old launch path. A live image
         * may still enter the clip from an entirely different position. */
        if ((parts & ~SC64_TRACE_ATTACKER_IMAGE) &&
            !sc64_weapon_source_vfx_anchor_may_be_visible(
                actor_x, actor_y, camx, camy) &&
            !sc64_weapon_source_vfx_anchor_may_be_visible(
                tracers[i].x1, tracers[i].y1, camx, camy) &&
            sc64_weapon_source_vfx_trace_parts_provably_offscreen_resolved(
                key,profile,
                tracers[i].x0, tracers[i].y0, tracers[i].x1, tracers[i].y1,
                camx, camy, parts, trail != 0)) {
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
            diag_cull+=gba_clock()-dt;
#endif
            return;
        }
#endif
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
        diag_cull+=gba_clock()-dt; dt=gba_clock();
#endif
        int age=sc64_tracer_duration(i)-tracers[i].life;
#ifdef SC64_TRACER_EMPTY_VIEW
        /* Preserve the slot and duration preparation above. The source
         * painter and independent trail children obey fog in this clip. */
        if (sc64_tracer_view == SC64_TRACER_VIEW_UNCHECKED)
            sc64_tracer_view = sc64_tracer_view_is_hidden()
                ? SC64_TRACER_VIEW_HIDDEN : SC64_TRACER_VIEW_MAY_DRAW;
        if (sc64_tracer_view == SC64_TRACER_VIEW_HIDDEN) return;
#endif
        sc64_weapon_source_vfx_draw_trace_parts(key,profile,
            tracers[i].x0,tracers[i].y0,tracers[i].x1,tracers[i].y1,
            tracers[i].life,(unsigned)(age<0?0:age),prepared,parts,actor_x,actor_y,trail);
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
        diag_raster+=gba_clock()-dt;
#endif
        return;
    }
#endif
    int style=sc64_weapon_vfx_style(tracers[i].color);
    /* Legacy original-art saves may contain an untagged tracer color. */
    if (!style) style=SC64_WEAPON_VFX_STYLE_MUZZLE;
#ifdef SC64_TANK_SOURCE_VFX
    if (style==SC64_TANK_SOURCE_TANK || style==SC64_TANK_SOURCE_SIEGE) {
        int x = tracers[i].x0, y = tracers[i].y0;
        int muzzle = 1, impact = 1;
#ifdef SC64_PROJECTILE_DEPTH
        muzzle = (parts & SC64_TRACE_ATTACKER_OVER) != 0;
        impact = (parts & SC64_TRACE_PROJECTILE) != 0;
        if (muzzle && !impact) {
            int actor = sc64_trace_slots[i].attacker_plus1 - 1;
            int type = style == SC64_TANK_SOURCE_SIEGE ? U_SIEGE_TANK : U_TANK;
            if ((unsigned)actor >= MAX_UNITS || !u[actor].alive || u[actor].type != type) return;
            x = u[actor].x;
            y = u[actor].y;
        }
#endif
        sc64_private_tank_vfx_draw(style,sc64_weapon_vfx_color(tracers[i].color),
            x,y,tracers[i].x1,tracers[i].y1,tracers[i].life,muzzle,impact);
        return;
    }
#endif
#ifdef SC64_PROJECTILE_DEPTH
    /* The authored fallbacks have one raster pass and no separate images. */
    if (!(parts & SC64_TRACE_PROJECTILE)) return;
#endif
    sc64_weapon_vfx_draw(style,sc64_weapon_vfx_color(tracers[i].color),
        tracers[i].x0-camx,tracers[i].y0-camy+12,
        tracers[i].x1-camx,tracers[i].y1-camy+12,tracers[i].life);
}

static inline void
draw_tracer(int i, unsigned parts)
{
    draw_tracer_parts(i, parts
#ifdef SC64_WEAPON_SOURCE_VFX
                      , 0
#endif
                      );
}

#ifdef SC64_PROJECTILE_DEPTH
typedef struct {
    int x, y;
    u32 age;
    u16 image;
    u8 direction;
} Sc64AttackSpriteDraw;

static int __attribute__((noinline))
sc64_attack_sprite_draw_state(unsigned i, Sc64AttackSpriteDraw *draw)
{
    const Sc64TraceSlot *slot = &sc64_trace_slots[i];
    if (!slot->attack_sprite_layer) return 0;
    const Tracer *trace = &tracers[i];
    const Sc64WeaponSourceOverlay *event =
        &sc64_weapon_source_overlays[slot->attack_sprite_plus1 - 1u];
    int age = sc64_tracer_duration((int)i) - trace->life;
    u32 source_age = sc64_weapon_source_vfx_source_tick(age > 0 ? (unsigned)age : 0u);
    if (source_age < event->source_tick) return 0;
    u32 child_age = source_age - event->source_tick;
    const Sc64WeaponSourceAnimation *init =
        sc64_weapon_source_animation_lookup(event->image_id, 0);
    u32 life = init && init->duration_ticks ? init->duration_ticks : 1u;
    if ((!init || init->loop_pc == UINT32_MAX) && child_age >= life) return 0;
    Sc64WeaponSourceVfxKey key;
    if (!sc64_weapon_source_vfx_unpack((u32)trace->color, &key)) return 0;
    int dx = event->x, dy = event->y;
    if (event->opcode == 21u || dx) {
        const Sc64WeaponSourceAttackProfile *profile = slot->profile_plus1 ?
            &sc64_weapon_source_profiles[slot->profile_plus1 - 1u] :
            sc64_weapon_source_trace_profile((u32)trace->color);
        if (!profile) return 0;
        const Sc64WeaponSourceAnimation *anim =
            sc64_weapon_source_animation_lookup(event->parent_image, profile->attack_anim);
        if (event->opcode == 21u) {
            if (!sc64_weapon_source_vfx_sprite_birth_offset(event, anim,
                    event->source_tick, key.direction, &dx, &dy)) return 0;
        } else {
            const Sc64WeaponSourceImage *parent =
                sc64_weapon_source_image_lookup(event->parent_image);
            int mirror = 0;
            sc64_weapon_source_vfx_source_frame(parent, anim, event->source_tick,
                                                 key.direction, &mirror);
            if (mirror) dx = -dx;
        }
    }
    *draw = (Sc64AttackSpriteDraw){
        slot->attack_sprite_x + dx / 2, slot->attack_sprite_y + dy / 2,
        child_age, event->image_id, key.direction
    };
    return 1;
}

static void
sc64_draw_attacker_images(unsigned first, const u8 *next, unsigned part)
{
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    u32 start = gba_clock();
#endif
    for (unsigned node = first; node; node = next[node - 1]) {
        unsigned i = node - 1;
        if (sc64_trace_slots[i].attacker_parts & part)
            draw_tracer((int)i, part);
    }
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    diag_tracer_cycles += gba_clock() - start;
#endif
}
#endif

#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
static void
sc64_tracer_profile_reset(void)
{
    diag_tracer_cycles=0;
    diag_lookup=diag_cull=diag_raster=diag_motion=diag_actor=diag_projectile=diag_children=0;
}
#endif

#ifdef SC64_BATTLECRUISER_YAMATO_ART_EXPERIMENT
static void draw_yamato_flight(unsigned index)
{
    Sc64BcMotionFields motion;
    if (sc64_bc_motion_unpack(&sc64_bc_shots[index], &motion))
        sc64_yamato_raster_draw(541, 0, (((unsigned)motion.heading + 4u) >> 3) & 31u,
                               (int)(motion.x_q8 / 512u), (int)(motion.y_q8 / 512u));
}

static void draw_yamato_charge_frame(const Unit *q, unsigned age)
{
    int f = sc64_yamato_raster_charge_frame(age);
    if (f >= 0) sc64_yamato_raster_draw(543, (unsigned)f, 0, q->x, q->y);
}

static void draw_yamato_release_charge(const Unit *q)
{
    unsigned remaining = sc64_yamato_release_charge_ticks(q);
    if (remaining) draw_yamato_charge_frame(q, 50u - remaining);
}

#ifdef SC64_WORLD_DEPTH
/* The USA Battlecruiser CastSpell script runs imgolorig for image 543.
 * The charge belongs to the ship's sprite and shares its world depth. */
static void draw_yamato_charge(const Unit *q)
{
    unsigned caster = (unsigned)(q - u);
    for (unsigned i = 0; i < SC64_BC_SHOT_LIMIT; ++i) {
        const Sc64BcYamatoShot *shot = &sc64_bc_shots[i];
        if (shot->state == SC64_BC_SHOT_CHARGING && shot->caster == caster)
            draw_yamato_charge_frame(q, shot->age);
    }
    draw_yamato_release_charge(q);
}
#endif
#endif

static void
draw_tracers_pass(int after_world)
{
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    if (!after_world) sc64_tracer_profile_reset();
    u32 diag_start=gba_clock();
#endif
#ifdef SC64_BATTLECRUISER_YAMATO_ART_EXPERIMENT
    for (int i=0;i<SC64_BC_SHOT_LIMIT;++i) {
        const Sc64BcYamatoShot *shot=&sc64_bc_shots[i];
#ifndef SC64_WORLD_DEPTH
        if (shot->state==SC64_BC_SHOT_CHARGING && shot->caster<MAX_UNITS && u[shot->caster].alive) {
            draw_yamato_charge_frame(&u[shot->caster], shot->age);
            continue;
        }
#endif
        if (shot->state==SC64_BC_SHOT_FLIGHT
#ifdef SC64_WORLD_DEPTH
            && !after_world
#endif
            )
            draw_yamato_flight((unsigned)i);
    }
#ifndef SC64_WORLD_DEPTH
    for (int i=0;i<MAX_UNITS;++i)
        if (u[i].alive && sc64_race_is_battlecruiser(u[i].type))
            draw_yamato_release_charge(&u[i]);
#endif
#endif
#ifndef SC64_PROJECTILE_DEPTH
    (void)after_world;
#endif
    for (int i = 0; i < MAX_TRACERS; ++i) {
        if (!tracers[i].life) continue;
#ifdef SC64_PROJECTILE_DEPTH
        const Sc64TraceSlot *slot = &sc64_trace_slots[i];
        if (after_world && (slot->bullet_layer || slot->attacker_plus1)) {
            unsigned parts = slot->bullet_layer ? 0 : SC64_TRACE_PROJECTILE;
            parts |= slot->attacker_plus1 ?
                slot->attacker_parts & SC64_TRACE_ATTACKER_SPRITE : SC64_TRACE_ATTACKER;
            if (parts) draw_tracer(i, parts);
            continue;
        }
#endif
#ifdef FRONTIER_FIELD_MARKING
        frontier_field_mark_tracer(i);
#endif
        draw_tracer(i, SC64_TRACE_ALL);
    }
#ifdef SC64_DIAGNOSTIC_TRACER_PROFILE
    diag_tracer_cycles+=gba_clock()-diag_start;
#endif
}

static void __attribute__((unused))
draw_tracers(void)
{
    draw_tracers_pass(0);
}
