/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_UNIT_FACING_H
#define SC64_UNIT_FACING_H

/* Presentation-only unit facing for imported sprites.
 *
 * StarCraft unit art stores 17 frames per pose, from north clockwise to
 * south; the other 15 of its 32 directions are mirrored. Units here used
 * frame 0 only, so everything faced north. This keeps one 32-direction facing
 * byte per actor slot. A ground unit faces the path waypoint it is walking
 * to and a flyer faces its move target, so the 8-way movement steps do not
 * jitter. A unit turns toward its target when it fires. Movement orders keep
 * updating facing during cooldown; stationary firing units keep their aim.
 * With SC64_UNIT_WALK_FRAMES a moving unit also plays the poses of its
 * source Walking animation, imported into a second private header.
 * Standing selection masks use the retained heading. It is not saved. */

#include "sc64_facing_direction.h"
#include "sc64_unit_facing_generated.h"
#ifdef SC64_UNIT_WALK_FRAMES
#include "sc64_unit_walk_generated.h"
#ifdef SC64_WALK_WORDS
#if !defined(SC64_UNIT_WORD_SPRITES)
#error "SC64_WALK_WORDS requires SC64_UNIT_WORD_SPRITES"
#endif
#include "sc64_walk_words_generated.h"
#endif
#endif

#if defined(SC64_UNIT_WORD_SPRITES) && !defined(SC64_UNIT_FACING_WORD_METADATA)
#error "SC64_UNIT_WORD_SPRITES requires generated unit-facing word sidecars"
#endif

/* Ignore waypoints this close; the unit has arrived or is turning in place. */
#define SC64_FACING_STEP 4

/* sc64_facing[] is declared by sc64_unit_walk.h, whose stride bits share the
 * high three bits of each byte. */
#define SC64_FACING_MASK 31
#define SC64_FACING_SET(slot, dir) \
    (sc64_facing[slot] = (u8)((sc64_facing[slot] & ~SC64_FACING_MASK) | (dir)))

/* Presentation-only direction is not part of Unit or any save row. Resets
 * clear the stride bits too; they run where the walk cycle resets anyway. */
static void
sc64_facing_reset_all(void)
{
    memset(sc64_facing, 0, sizeof(sc64_facing));
}

static void
sc64_facing_reset_slot(int slot)
{
    if ((unsigned)slot < MAX_UNITS) sc64_facing[slot] = 0;
}

#ifdef GBA_HOST
/* Full dot-product reference for the 32 directions with Y increasing down. */
static const s16 sc64_facing_vector[32][2] = {
    {0,-256},{50,-251},{98,-237},{142,-213},{181,-181},{213,-142},{237,-98},{251,-50},
    {256,0},{251,50},{237,98},{213,142},{181,181},{142,213},{98,237},{50,251},
    {0,256},{-50,251},{-98,237},{-142,213},{-181,181},{-213,142},{-237,98},{-251,50},
    {-256,0},{-251,-50},{-237,-98},{-213,-142},{-181,-181},{-142,-213},{-98,-237},{-50,-251}
};
#endif

/* Called when a unit fires: face the target. */
static void __attribute__((noinline))
sc64_facing_fire(const Unit *q, int tx, int ty)
{
    int slot = (int)(q - u);
    if (slot < 0 || slot >= MAX_UNITS || (tx == q->x && ty == q->y)) return;
    SC64_FACING_SET(slot, sc64_facing_direction(tx - q->x, ty - q->y));
}

/* Return the next direction, or -1 when the facing stays unchanged. */
static int
sc64_facing_order_direction(const Unit *q)
{
    int dx, dy;
    if (q->order == ORDER_IDLE || (q->cd && q->order == ORDER_ATTACK_TARGET)) return -1;
    if (sc64_race_unit_flying(q->type)) {
        dx = q->tx - q->x;
        dy = q->ty - q->y;
    } else {
        dx = q->path_x - q->x;
        dy = q->path_y - q->y;
    }
    if (FAST_ABS(dx) < SC64_FACING_STEP && FAST_ABS(dy) < SC64_FACING_STEP) return -1;
    return sc64_facing_direction(dx, dy);
}

/* A settled builder can face the site without changing the standing
 * selection mask. When a waypoint or stride can update the packed byte,
 * keep its normal pose and crop so culling cannot change that update. */
static inline int
sc64_facing_display_direction(const Unit *q, int dir, int walk)
{
#ifdef SC64_RACES
    if (q->order == ORDER_BUILD && q->type == U_SCV && !walk &&
        (unsigned)q->target < MAX_BUILDINGS && sc64_facing_order_direction(q) < 0) {
        const Building *site = &b[q->target];
        if (site->alive && site->owner == q->owner && site->under_construction &&
            site->build_progress > 0 &&
            dist2(q->x, q->y, site->x, site->y) <= BUILD_WORK_RANGE * BUILD_WORK_RANGE) {
            int dx = site->x - q->x, dy = site->y - q->y;
            if (dx || dy) return sc64_facing_direction(dx, dy);
        }
    }
#else
    (void)q; (void)walk;
#endif
    return dir;
}

/* Called before drawing a visible unit: face where it is going. */
static void
sc64_facing_track(const Unit *q)
{
    int slot = (int)(q - u);
    if ((unsigned)slot >= MAX_UNITS) return;
    int direction = sc64_facing_order_direction(q);
    if (direction >= 0) SC64_FACING_SET(slot, direction);
}

static void
sc64_facing_blit_frame(const Sc64SpriteFrame *s, int dir, int x, int y)
{
    if (dir <= 16) {
        gfx_blit_sprite(x - s->canvas_w / 2 + s->offset_x,
                        y - s->canvas_h / 2 + s->offset_y,
                        s->w, s->h, s->pixels);
    } else {
        gfx_blit_sprite_hflip(x + s->canvas_w / 2 - s->offset_x - s->w,
                              y - s->canvas_h / 2 + s->offset_y,
                              s->w, s->h, s->pixels);
    }
}

static int
sc64_facing_blit(unsigned raw, int dir, int x, int y)
{
#if defined(SC64_UNIT_WORD_SPRITES) && defined(SC64_UNIT_FACING_WORD_METADATA)
    const Sc64UnitFacingWordFrame *word =
        sc64_unit_facing_word_frame((unsigned short)raw, (unsigned char)dir);
    if (word) {
        gfx_blit_sprite_words(x - word->canvas_w / 2 + word->offset_x,
                              y - word->canvas_h / 2 + word->offset_y,
                              word->sprite);
        return 1;
    }
#endif
    const Sc64SpriteFrame *frames = sc64_unit_facing_frames((unsigned short)raw);
    if (!frames) return 0;
    sc64_facing_blit_frame(&frames[dir <= 16 ? dir : 32 - dir], dir, x, y);
    return 1;
}

#ifdef SC64_UNIT_WALK_FRAMES
/* Source ticks run at four per five game ticks. Cache the conversion so a
 * frame divides once, not once per unit. */
static int sc64_walk_clock_frame = -1;
static unsigned sc64_walk_clock_ticks;

/* cycle_ticks is one byte in the generated bank. The high half of
 * tick * floor(UINT32_MAX / length) is at most one below the true
 * quotient. One conditional subtraction gives the exact remainder. */
static const u32 sc64_walk_reciprocal[256] = {
#define R(length) (UINT32_MAX / (length))
    0, R(1), R(2), R(3), R(4), R(5), R(6), R(7),
    R(8), R(9), R(10), R(11), R(12), R(13), R(14), R(15),
    R(16), R(17), R(18), R(19), R(20), R(21), R(22), R(23),
    R(24), R(25), R(26), R(27), R(28), R(29), R(30), R(31),
    R(32), R(33), R(34), R(35), R(36), R(37), R(38), R(39),
    R(40), R(41), R(42), R(43), R(44), R(45), R(46), R(47),
    R(48), R(49), R(50), R(51), R(52), R(53), R(54), R(55),
    R(56), R(57), R(58), R(59), R(60), R(61), R(62), R(63),
    R(64), R(65), R(66), R(67), R(68), R(69), R(70), R(71),
    R(72), R(73), R(74), R(75), R(76), R(77), R(78), R(79),
    R(80), R(81), R(82), R(83), R(84), R(85), R(86), R(87),
    R(88), R(89), R(90), R(91), R(92), R(93), R(94), R(95),
    R(96), R(97), R(98), R(99), R(100), R(101), R(102), R(103),
    R(104), R(105), R(106), R(107), R(108), R(109), R(110), R(111),
    R(112), R(113), R(114), R(115), R(116), R(117), R(118), R(119),
    R(120), R(121), R(122), R(123), R(124), R(125), R(126), R(127),
    R(128), R(129), R(130), R(131), R(132), R(133), R(134), R(135),
    R(136), R(137), R(138), R(139), R(140), R(141), R(142), R(143),
    R(144), R(145), R(146), R(147), R(148), R(149), R(150), R(151),
    R(152), R(153), R(154), R(155), R(156), R(157), R(158), R(159),
    R(160), R(161), R(162), R(163), R(164), R(165), R(166), R(167),
    R(168), R(169), R(170), R(171), R(172), R(173), R(174), R(175),
    R(176), R(177), R(178), R(179), R(180), R(181), R(182), R(183),
    R(184), R(185), R(186), R(187), R(188), R(189), R(190), R(191),
    R(192), R(193), R(194), R(195), R(196), R(197), R(198), R(199),
    R(200), R(201), R(202), R(203), R(204), R(205), R(206), R(207),
    R(208), R(209), R(210), R(211), R(212), R(213), R(214), R(215),
    R(216), R(217), R(218), R(219), R(220), R(221), R(222), R(223),
    R(224), R(225), R(226), R(227), R(228), R(229), R(230), R(231),
    R(232), R(233), R(234), R(235), R(236), R(237), R(238), R(239),
    R(240), R(241), R(242), R(243), R(244), R(245), R(246), R(247),
    R(248), R(249), R(250), R(251), R(252), R(253), R(254), R(255),
#undef R
};

#ifndef GBA_HOST
__attribute__((target("arm"), noinline, long_call))
#endif
static unsigned
sc64_walk_cycle_remainder(u32 tick, u8 length)
{
    if (!length) return 0;
    u32 quotient = (u32)(((uint64_t)tick * sc64_walk_reciprocal[length]) >> 32);
    u32 remainder = tick - quotient * length;
    return remainder < length ? remainder : remainder - length;
}

static inline const Sc64SpriteFrame *
sc64_walk_pose_at(const Sc64UnitWalkCycle *cycle, int slot, unsigned source_tick,
                  unsigned *step_out)
{
    unsigned tick = sc64_walk_cycle_remainder(source_tick + (unsigned)slot * 3u,
                                             cycle->cycle_ticks);
    unsigned step = 0;
    while (step + 1 < cycle->count && cycle->steps[step + 1].tick <= tick) ++step;
    if (step_out) *step_out = step;
    return cycle->steps[step].frames;
}

/* The 32 directional frames (western ones pre-mirrored) of the walk pose a
 * moving unit shows now, or 0 when the source has no walk cycle for it. The
 * cycle runs on the game clock while the unit moves; the slot offsets its
 * phase so a group does not march in lockstep. */
static const Sc64SpriteFrame *
sc64_walk_pose_step(unsigned raw, int slot, unsigned *step_out)
{
    const Sc64UnitWalkCycle *cycle = sc64_unit_walk_cycle((unsigned short)raw);
    if (!cycle) return 0;
    if (sc64_walk_clock_frame != frame) {
        sc64_walk_clock_frame = frame;
        sc64_walk_clock_ticks = (unsigned)frame * 4u / 5u;
    }
    return sc64_walk_pose_at(cycle, slot, sc64_walk_clock_ticks, step_out);
}
static const Sc64SpriteFrame *sc64_walk_pose(unsigned raw, int slot)
{ return sc64_walk_pose_step(raw, slot, 0); }

/* Walk frames are stored for every heading, so they never need the mirrored
 * blitter, which runs from ROM. */
static void
sc64_walk_blit(const Sc64SpriteFrame *pose, unsigned raw, unsigned step, int dir, int x, int y)
{
    const Sc64SpriteFrame *s = &pose[dir];
#ifdef SC64_WALK_WORDS
    const GbaSpriteWordFrame *word = sc64_walk_word_frame(raw,step,(unsigned)dir);
    if (word) {
        gfx_blit_sprite_words(x - s->canvas_w / 2 + s->offset_x,
                              y - s->canvas_h / 2 + s->offset_y, word);
        return;
    }
#else
    (void)raw; (void)step;
#endif
    gfx_blit_sprite(x - s->canvas_w / 2 + s->offset_x, y - s->canvas_h / 2 + s->offset_y,
                    s->w, s->h, s->pixels);
}
#endif

#ifdef SC64_RACES
static unsigned
sc64_facing_turret_raw(const Unit *q, int raw)
{
    if (q->type == U_SIEGE_TANK) return 31;
    if (q->type == U_TANK) return 6;
    if (q->type == U_GOLIATH && raw == 3) return 4;
    return 0;
}
#endif

/* Draw a unit with its facing frame, or its walk pose while it moves
 * (walk is sc64_walk_track's stride phase) or flies. Units without a source walk
 * cycle keep the one-pixel stride lift above ground row y. A unit with
 * independent turret art either defers that part to the depth painter or
 * paints it immediately in renderers without a depth queue. */
static int
sc64_facing_draw_parts(const Unit *q, int raw, int x, int y, int walk,
                       int *turret_lift)
{
    int dir, slot = (int)(q - u);
    if (raw < 0) return 0;
    dir = sc64_facing_display_direction(q, sc64_facing[slot] & SC64_FACING_MASK, walk);
#ifdef SC64_RACES
    unsigned turret = sc64_facing_turret_raw(q, raw);
    int tank = turret == 6 || turret == 31;
    int has_turret = turret && sc64_unit_facing_frames((unsigned short)turret) &&
        (tank || sc64_unit_facing_frames((unsigned short)raw));
    /* Older prepared Goliath banks only have a body. Keep drawing that
     * body through the ordinary facing path when the subunit is absent. */
    if (tank || has_turret) {
        unsigned hull = tank ? (turret == 31 ? 30u : 5u) : (unsigned)raw;
        int lift = SC64_WALK_LIFT(walk);
#ifdef SC64_UNIT_WALK_FRAMES
        unsigned step = 0;
        const Sc64SpriteFrame *pose = walk && turret != 31 ?
            sc64_walk_pose_step(hull, slot, &step) : 0;
        if (pose) {
            sc64_walk_blit(pose, hull, step, dir, x, y);
            lift = 0;
        }
        else
#endif
        if (!sc64_facing_blit(hull, dir, x, y - lift)) return 0;
        if (!has_turret) return 0;
        if (turret_lift) {
            *turret_lift = lift;
            return 1;
        }
        return sc64_facing_blit(turret, dir, x, y - lift);
    }
#else
    (void)turret_lift;
#endif
#ifdef SC64_UNIT_WALK_FRAMES
    /* A flyer's source cycle is its wingbeat or pulse, which continues
     * while hovering. Preserve the step index for optional word sidecars. */
    if (walk || sc64_race_unit_flying(q->type)) {
        unsigned step = 0;
        const Sc64SpriteFrame *pose = sc64_walk_pose_step((unsigned)raw, slot, &step);
        if (pose) {
            sc64_walk_blit(pose, (unsigned)raw, step, dir, x, y);
            return 1;
        }
    }
#endif
    return sc64_facing_blit((unsigned)raw, dir, x, y - SC64_WALK_LIFT(walk));
}

static inline int
sc64_facing_draw(const Unit *q, int raw, int x, int y, int walk)
{
    return sc64_facing_draw_parts(q, raw, x, y, walk, 0);
}

#if defined(SC64_WORLD_DEPTH) && defined(SC64_RACES)
static void
sc64_facing_draw_turret(unsigned slot, int lift)
{
    const Unit *q = &u[slot];
    sc64_facing_blit(sc64_facing_turret_raw(q, sc64_unit_art_raw(q)),
                     sc64_facing[slot] & SC64_FACING_MASK,
                     q->x - camx, q->y - camy + 12 - lift);
}
#endif

#define SC64_FACING_FIRE(q, target) sc64_facing_fire((q), target_x(target), target_y(target))
#endif
