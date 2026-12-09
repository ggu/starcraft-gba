/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Marks for weapon strokes and death effects on the Frontier field cache.
 * Each box bounds every pixel the painter can write for that entry at any
 * age, from the painters in sc64_weapon_vfx_render.h and
 * sc64_death_vfx_render.h. Unknown styles mark the whole field. */
#ifndef FRONTIER_FIELD_EFFECT_MARKS_H
#define FRONTIER_FIELD_EFFECT_MARKS_H

static void
frontier_field_mark_around(int x, int y, int left, int top, int right, int bottom)
{
    frontier_field_mark(x - left, y - top, x + right + 1, y + bottom + 1);
}

/* A weapon stroke: tracers[i] with camera-adjusted ends. */
static void
frontier_field_mark_tracer(int i)
{
    const Tracer *t = &tracers[i];
    int x0 = t->x0 - camx, y0 = t->y0 - camy + 12;
    int x1 = t->x1 - camx, y1 = t->y1 - camy + 12;
    int style = sc64_weapon_vfx_style(t->color);
    if (!style) style = SC64_WEAPON_VFX_STYLE_MUZZLE;
    switch (style) {
    case SC64_WEAPON_VFX_STYLE_MUZZLE:
        /* Four pixels along the step, a side pixel two away; a cross of
         * radius two with corner sparks at the target. */
        frontier_field_mark_around(x0, y0, 5, 5, 5, 5);
        if (t->life <= 2) frontier_field_mark_around(x1, y1, 3, 3, 3, 3);
        return;
    case SC64_WEAPON_VFX_STYLE_FLAME:
        /* Two strokes of six with a spread of three. */
        frontier_field_mark_around(x0, y0, 10, 10, 10, 10);
        return;
    case SC64_WEAPON_VFX_STYLE_SLASH:
    case SC64_WEAPON_VFX_STYLE_SPINES:
        frontier_field_mark_around(x1, y1, 5, 5, 5, 5);
        return;
    case SC64_WEAPON_VFX_STYLE_BURST:
        frontier_field_mark_around(x1, y1, 9, 9, 9, 9);
        return;
    default:
        break;
    }
    /* Moving heads, arcs and beams lie on the segment; their tails, orbs,
     * blasts (radius up to eight) and impacts stay within nine of it. */
    int left = x0 < x1 ? x0 : x1, right = x0 < x1 ? x1 : x0;
    int top = y0 < y1 ? y0 : y1, bottom = y0 < y1 ? y1 : y0;
    frontier_field_mark(left - 10, top - 10, right + 11, bottom + 11);
}

/* A fireball of the given radius before clamping, as
 * sc64_death_vfx_fireball() draws it at any age. */
static void
frontier_field_mark_fireball(int x, int y, int radius)
{
    if (radius > 32) radius = 32;
    if (radius < 2) radius = 2;
    frontier_field_mark_around(x, y, radius + 3, radius + 8, radius + 3, radius + 3);
}

static void
frontier_field_mark_gibs(int x, int y, int extent)
{
    frontier_field_mark_around(x, y, extent + 2, extent + 2, extent + 3, extent + 3);
}

/* One death effect in its under (remnant) or over (burst) pass, at screen
 * position x, y. */
static void
frontier_field_mark_death(const Sc64DeathVfx *e, int x, int y, int under)
{
    int extent = e->extent > SC64_DEATH_VFX_MAX_EXTENT ? SC64_DEATH_VFX_MAX_EXTENT : e->extent;
    switch (e->style) {
    case SC64_DEATH_VFX_INFANTRY:
        if (under) frontier_field_mark_around(x, y, extent + 2, 2, extent + 2, 2);
        else frontier_field_mark_around(x, y, extent + 6, extent + 6, extent + 6, extent + 6);
        return;
    case SC64_DEATH_VFX_ZERG_SMALL:
    case SC64_DEATH_VFX_ZERG_LARGE:
        if (under) frontier_field_mark_around(x, y, extent + 2, 2, extent + 2, 2);
        else frontier_field_mark_gibs(x, y, extent + 6);
        return;
    case SC64_DEATH_VFX_EXPLOSION_SMALL:
    case SC64_DEATH_VFX_EXPLOSION_LARGE:
    case SC64_DEATH_VFX_PROTOSS_SMALL:
    case SC64_DEATH_VFX_PROTOSS_LARGE:
        if (under) return;            /* no remnant */
        /* Protoss shock rings stay within extent + 6 of the center. */
        frontier_field_mark_fireball(x, y, extent + 8);
        return;
    case SC64_DEATH_VFX_ZERG_AIR:
        if (under) return;
        frontier_field_mark_fireball(x, y, extent + 2);
        frontier_field_mark_gibs(x, y + 8, extent + 4);
        return;
    case SC64_DEATH_VFX_BUILDING_TERRAN:
    case SC64_DEATH_VFX_BUILDING_ZERG:
    case SC64_DEATH_VFX_BUILDING_PROTOSS:
        if (under) {
            /* Rubble pieces up to five wide around a shrinking puddle. */
            frontier_field_mark_around(x, y, extent + 2, extent + 2, extent + 6, extent + 4);
        } else {
            int radius = extent / 2 + 4 > extent ? extent / 2 + 4 : extent;
            if (radius > 32) radius = 32;
            frontier_field_mark_around(x, y, extent / 2 + radius + 3, extent / 4 + radius + 9,
                                       extent / 2 + radius + 3, extent / 4 + radius + 4);
            if (e->style == SC64_DEATH_VFX_BUILDING_ZERG) frontier_field_mark_gibs(x, y, extent);
        }
        return;
    default:
        frontier_field_mark(0, 0, 240, 160);
        return;
    }
}
#endif
