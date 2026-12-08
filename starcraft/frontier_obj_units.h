/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Proposal (SC_FRONTIER_OBJ_BODIES, default off): Frontier unit bodies as
 * hardware sprites (OBJ) over the Mode 4 page.
 *
 * SC_FRONTIER_OBJ_BODIES=1 keeps the software picture exactly, as described
 * below. SC_FRONTIER_OBJ_BODIES=2 marks only the interface overlays and
 * does not mark software-drawn units, so tracers, death bursts and the rare
 * software body that cross an OBJ body are drawn under it.
 *
 * The page keeps everything else. A unit is shown as OBJ only when no pixel
 * drawn after it in the software order can reach its footprint, so the
 * composited picture matches the software renderer:
 *
 *  - Units are planned from the highest slot down. OAM index grows as the
 *    slot falls, so a later-drawn unit sits above an earlier one, as on the
 *    page. A unit's meter takes the OAM entry just before its body.
 *  - Before the plan, an 8x4-pixel cell mask records the footprint of every
 *    overlay drawn after the units: death bursts, tracers, the cursor, its
 *    ping and build site, the selection box, the command menu and the toast.
 *    A unit whose footprint meets a marked cell is drawn in software, and
 *    its own footprint is marked, so every earlier unit under it is drawn
 *    in software too.
 *  - When OAM (128 entries) or a conservative per-scanline OBJ budget would
 *    be exceeded, the unit is drawn in software by the same rule. Planning
 *    from the highest slot down means only the lowest slots spill, which is
 *    order-safe. Nothing is dropped; every spill is counted.
 *  - WIN0 limits OBJ to the field interior (x 1..238, y 13..118). The field
 *    frame, top HUD, panel and minimap stay page-only.
 *  - Off the play screen, in campaign missions (which draw their own field
 *    markers) and with no plan this frame, every unit is drawn in software
 *    and OAM is emptied.
 *
 * Tiles are generated once at boot from the same body words, leg, tread,
 * exhaust, cargo and meter rules into the OBJ tile VRAM that the two Mode 4
 * pages leave free (0x06014000, 14,464 of 16,384 bytes). OBJ palette entry
 * 255 carries palette 0 (black), because OBJ index 0 is transparent.
 * The shadow OAM lives in EWRAM and is copied to OAM by gfx_end right after
 * it flips the page, inside the same VBlank. */
#if !defined(SC_FRONTIER_FACTION) || !defined(SC_FRONTIER_PACKED_ACTORS) || \
    !defined(GBA_SCENE_CLIP) || defined(SC64_WORLD_DEPTH) || defined(SC64_HAS_SPRITES) || \
    defined(SC64_SHIELD_FLASH_ENABLED) || defined(SC64_TILE_RENDERER) || \
    defined(SC64_DEATH_VFX_DISABLED) || defined(SC64_WEAPON_SOURCE_VFX) || \
    !defined(SC_DEFAULT_UI) || defined(SC_COMMAND_RING)
#error "SC_FRONTIER_OBJ_BODIES supports only the Frontier faction cartridges"
#endif
#if SC_FRONTIER_OBJ_BODIES != 1 && SC_FRONTIER_OBJ_BODIES != 2
#error "SC_FRONTIER_OBJ_BODIES must be 1 (exact) or 2 (effects under bodies)"
#endif

enum {
    FRONTIER_OBJ_MAX = 128,
    /* GBATEK: 1210 OBJ render cycles per line, one per pixel of a normal
     * OBJ's width. Keep 256 in reserve for any per-entry cost. */
    FRONTIER_OBJ_LINE_BUDGET = 954,
    FRONTIER_OBJ_FIGHTER_BYTES = 256, /* 16x16, 8 bpp */
    FRONTIER_OBJ_SMALL_BYTES = 128,   /* 16x8, 8 bpp */
    /* Fighter kinds: the three faction fighters, breacher and patcher; two
     * teams; walk frames 0..3 (stride 4 draws as stride 2). */
    FRONTIER_OBJ_FIGHTERS = 5,
    FRONTIER_OBJ_WORKER_BASE = FRONTIER_OBJ_FIGHTERS * 2 * 4 * FRONTIER_OBJ_FIGHTER_BYTES,
    /* Workers: two teams, standing / odd / even stride, three cargo badges. */
    FRONTIER_OBJ_METER_BASE = FRONTIER_OBJ_WORKER_BASE + 2 * 3 * 3 * FRONTIER_OBJ_SMALL_BYTES,
    FRONTIER_OBJ_VRAM_BYTES = FRONTIER_OBJ_METER_BASE + 3 * 5 * FRONTIER_OBJ_SMALL_BYTES,
    FRONTIER_OBJ_BLACK = 255,
    FRONTIER_OBJ_ROWS = 27, /* 4-pixel cell rows over y 12..119 */
};
_Static_assert(FRONTIER_OBJ_VRAM_BYTES <= 16384, "OBJ frames exceed the bitmap-mode OBJ tile VRAM");
_Static_assert(MAX_UNITS * 2 <= 255, "OAM plan counter");

/* Cumulative counters, read by tools/frontier_dense_bench.py when present. */
typedef struct {
    u32 plans;          /* frames planned on the play screen */
    u32 obj_units;      /* units shown as OBJ */
    u32 obj_entries;    /* OAM entries used (bodies and meters) */
    u32 sw_order;       /* software: an overlay or later software unit meets it */
    u32 sw_oam_full;    /* software: 128 OAM entries in use (overflow) */
    u32 sw_line;        /* software: the scanline OBJ budget would be exceeded (overflow) */
    u32 sw_other;       /* software: unit types without frames, or a meter the packed vitals cannot draw */
    u32 offscreen;      /* drawn units whose footprint misses the field interior */
    u32 max_entries;    /* most OAM entries in one frame */
    u32 max_line;       /* most OBJ cycles charged to one 8-line band */
    u32 tile_errors;    /* generator pixels outside their frame (must stay 0) */
    u32 sw_meter;       /* of sw_other: selected units whose meter falls back to the generic vitals */
} FrontierObjStats;
FrontierObjStats frontier_obj_stats;

static u32 frontier_obj_oam[FRONTIER_OBJ_MAX * 2];
static u32 frontier_obj_skip[(MAX_UNITS + 31) / 32];
static u8 frontier_obj_count, frontier_obj_live, frontier_obj_planned, frontier_obj_ready;

static inline int
frontier_obj_skip_unit(int slot)
{
    return (int)(frontier_obj_skip[(unsigned)slot >> 5] >> ((unsigned)slot & 31u) & 1u);
}

/* --- Cell mask of pixels drawn after units ------------------------------ */
/* 8-pixel columns (30 bits per row) by 4-pixel rows over y 12..119, plus a
 * summary bit per row so the common unmarked case is one test. */
typedef struct { u32 rows; u32 bits[FRONTIER_OBJ_ROWS]; } FrontierObjMask;

/* Cells of the inclusive rectangle, clipped to the field; 0 if empty. */
static inline __attribute__((always_inline)) int
frontier_obj_cells(int x0, int y0, int x1, int y1, u32 *cols, int *r0, int *r1)
{
    if (x0 < 0) x0 = 0;
    if (x1 > 239) x1 = 239;
    if (y0 < 12) y0 = 12;
    if (y1 > 119) y1 = 119;
    if (x0 > x1 || y0 > y1) return 0;
    *cols = (2u << ((unsigned)x1 >> 3)) - (1u << ((unsigned)x0 >> 3));
    *r0 = (y0 - 12) >> 2;
    *r1 = (y1 - 12) >> 2;
    return 1;
}

static void __attribute__((noinline))
frontier_draw_unit_obj_mark(FrontierObjMask *m, int x0, int y0, int x1, int y1)
{
    u32 cols;
    int r0, r1;
    if (!frontier_obj_cells(x0, y0, x1, y1, &cols, &r0, &r1)) return;
    m->rows |= (2u << r1) - (1u << r0);
    for (int r = r0; r <= r1; ++r) m->bits[r] |= cols;
}

static inline __attribute__((always_inline)) int
frontier_draw_unit_obj_hit(const FrontierObjMask *m, int x0, int y0, int x1, int y1)
{
    u32 cols;
    int r0, r1;
    if (!frontier_obj_cells(x0, y0, x1, y1, &cols, &r0, &r1)) return 0;
    if (!(m->rows & ((2u << r1) - (1u << r0)))) return 0;
    for (int r = r0; r <= r1; ++r)
        if (m->bits[r] & cols) return 1;
    return 0;
}

/* Everything draw_map and game_render draw over the field after the unit
 * pass. Bounds are conservative; see each drawing routine. */
static void __attribute__((noinline))
frontier_draw_unit_obj_overlays(FrontierObjMask *m)
{
#if SC_FRONTIER_OBJ_BODIES == 1
    u32 now = death_vfx_now();
    for (int i = 0; i < SC64_DEATH_VFX_POOL; ++i) {
        const Sc64DeathVfx *row = &death_vfx[i];
        if (!row->style) continue;
        u32 age = sc64_death_vfx_age_su(row->birth, now);
        if (age >= row->total_su || age >= row->burst_su) continue;
        int x = row->x - camx, y = row->y - camy + 12;
        /* Infantry bursts reach extent+8; fireballs, gibs and building
         * bursts stay within extent+18 (fireball radius is capped at 32). */
        int reach = row->extent + (row->style == SC64_DEATH_VFX_INFANTRY ? 10 : 20);
        frontier_draw_unit_obj_mark(m, x - reach, y - reach, x + reach, y + reach);
    }
    for (int i = 0; i < MAX_TRACERS; ++i) {
        if (!tracers[i].life) continue;
        int x0 = tracers[i].x0 - camx, y0 = tracers[i].y0 - camy + 12;
        int x1 = tracers[i].x1 - camx, y1 = tracers[i].y1 - camy + 12;
        int style = sc64_weapon_vfx_style(tracers[i].color);
        if (!style || style == SC64_WEAPON_VFX_STYLE_MUZZLE) {
            /* Four pixels along the shot and a side spark two away; the
             * impact cross (radius 2) only in the last two updates. */
            frontier_draw_unit_obj_mark(m, x0 - 4, y0 - 4, x0 + 4, y0 + 4);
            if (tracers[i].life <= 2)
                frontier_draw_unit_obj_mark(m, x1 - 2, y1 - 2, x1 + 2, y1 + 2);
        } else {
            frontier_draw_unit_obj_mark(m, (x0 < x1 ? x0 : x1) - 10, (y0 < y1 ? y0 : y1) - 10,
                                        (x0 > x1 ? x0 : x1) + 10, (y0 > y1 ? y0 : y1) + 10);
        }
    }
#endif
    int x = cx - camx, y = cy - camy + 12;
    frontier_draw_unit_obj_mark(m, x - 9, y - 9, x + 9, y + 9);
    if (ping_life) {
        int r = 3 + ping_life / 2, px = ping_x - camx, py = ping_y - camy + 12;
        frontier_draw_unit_obj_mark(m, px - r, py - (r / 2 + 1), px + r, py + r / 2 + 1);
    }
    if (mode == MODE_BUILD && box_state != 2) {
        int sx = ui_site_x - camx, sy = ui_site_y - camy + 12;
        frontier_draw_unit_obj_mark(m, sx - 13, sy - 10, sx + 13, sy + 10);
        frontier_draw_unit_obj_mark(m, x < sx ? x : sx, y < sy ? y : sy, x > sx ? x : sx, y > sy ? y : sy);
    }
    if (box_state == 2) {
        int left = (box_anchor_x < box_end_x ? box_anchor_x : box_end_x) - camx;
        int top = (box_anchor_y < box_end_y ? box_anchor_y : box_end_y) - camy + 12;
        int right = (box_anchor_x > box_end_x ? box_anchor_x : box_end_x) - camx;
        int bottom = (box_anchor_y > box_end_y ? box_anchor_y : box_end_y) - camy + 12;
        frontier_draw_unit_obj_mark(m, left, top, right, top);
        frontier_draw_unit_obj_mark(m, left, bottom, right, bottom);
        frontier_draw_unit_obj_mark(m, left, top, left, bottom);
        frontier_draw_unit_obj_mark(m, right, top, right, bottom);
    }
    if (menu_open) frontier_draw_unit_obj_mark(m, 0, 12, 239, 119);
    if (toast_timer && toast_id >= 0 &&
        (unsigned)toast_id < sizeof(toast_text) / sizeof(toast_text[0]))
        frontier_draw_unit_obj_mark(m, 54, 105, 185, 116);
}

/* --- Frames ------------------------------------------------------------- */
/* Fighter frames are 16x16 with their origin at (x-5, y-6) from the unit's
 * screen x and feet row; worker frames are 16x8 at (x-3, y-4); meters are
 * 16x8 at (x-6, y+7). The opaque footprints used for the plan are
 * fighters x-5..x+5, y-6..y+5 and workers x-3..x+8, y-4..y+3. */
enum { FRONTIER_OBJ_BREACHER = 3, FRONTIER_OBJ_PATCHER = 4, FRONTIER_OBJ_WORKER = 5 };

static void
frontier_obj_put(u8 *canvas, int w, int h, int px, int py, int color)
{
    if ((unsigned)px >= (unsigned)w || (unsigned)py >= (unsigned)h) {
        ++frontier_obj_stats.tile_errors;
        return;
    }
    canvas[((py >> 3) * (w >> 3) + (px >> 3)) * 64 + (py & 7) * 8 + (px & 7)] =
        (u8)(color ? color : FRONTIER_OBJ_BLACK);
}

/* One unit frame, drawn in the order of draw_unit_with_images. */
static void
frontier_obj_unit_frame(u8 *canvas, int kind, int hostile, int walk, int cargo)
{
    static const u8 left[] = {3, 5, 4, 3};
    static const u8 top[] = {5, 3, 5, 3};
    int worker = kind == FRONTIER_OBJ_WORKER;
    int w = 16, h = worker ? 8 : 16, ox = worker ? -3 : -5, oy = worker ? -4 : -6;
#define PUT(px, py, c) frontier_obj_put(canvas, w, h, (px) - ox, (py) - oy, (c))
#define RECT(x0, y0, rw, rh, c) \
    for (int ry = 0; ry < (rh); ++ry) for (int rx = 0; rx < (rw); ++rx) PUT((x0) + rx, (y0) + ry, (c))
    int y = -(!(walk & 1) && walk ? 1 : 0); /* body row: the body lifts on even strides */
    int col = hostile ? C_ZERG : C_TERRAN;
    if (kind < FRONTIER_OBJ_BREACHER || worker) {
        int body = worker ? 3 : kind;
        const GbaSpriteWordFrame *f = frontier_bodies[body][hostile];
        int groups = (f->width + 3) / 4;
        const u32 *words = f->phase_words[0];
        for (int r = 0; r < f->height; ++r)
            for (int g = 0; g < groups; ++g) {
                u32 color = words[(r * groups + g) * 2], mask = words[(r * groups + g) * 2 + 1];
                for (int b = 0; b < 4; ++b)
                    if (g * 4 + b < f->width && (mask >> (8 * b) & 255u))
                        PUT(-left[body] + g * 4 + b, y - top[body] + r, (int)(color >> (8 * b) & 255u));
            }
    } else if (kind == FRONTIER_OBJ_BREACHER) {
        RECT(-3, y - 4, 7, 8, col);
        RECT(-4, y - 5, 8, 2, C_ORANGE);
        PUT(5, y, C_ORANGE);
    } else {
        RECT(-3, y - 4, 7, 8, C_WHITE);
        PUT(0, y - 1, C_RED); PUT(0, y, C_RED); PUT(0, y + 1, C_RED);
    }
    if (worker) {
        if (walk)
            for (int i = -3 + (walk & 1); i <= 3; i += 2) PUT(i, 3, C_SHADOW);
        if (cargo == 2) {
            static const u8 widths[5] = {3, 5, 5, 5, 3};
            for (int row = 0; row < 5; ++row)
                RECT(6 - widths[row] / 2, row - 2, widths[row], 1,
                     row == 0 || row == 4 ? C_GREEN_DARK : C_GREEN);
            PUT(5, -1, C_WHITE);
        } else if (cargo == 1) {
            static const u8 widths[7] = {1, 3, 5, 5, 3, 2, 1};
            static const u8 colors[7] = {
                C_CYAN, C_BLUE, C_BLUE_DARK, C_BLUE, C_BLUE_DARK, C_BLUE_DARK, C_CYAN
            };
            for (int row = 0; row < 7; ++row)
                RECT(6 - widths[row] / 2, row - 3, widths[row], 1, colors[row]);
            PUT(6, -2, C_WHITE);
        }
    } else if (walk && kind == FRONTIER_ROVERS) {
        PUT(-5, y + 1, (walk & 1) ? C_ORANGE : C_CYAN);
    } else if (walk) {
        /* sc64_walk_legs with feet at row 4 */
        int leg = kind == FRONTIER_OBJ_BREACHER ? C_ORANGE : C_SILVER;
        if (walk == 1) { PUT(-2, 4, leg); PUT(-3, 5, leg); PUT(1, 4, leg); }
        else if (walk == 3) { PUT(1, 4, leg); PUT(2, 5, leg); PUT(-2, 4, leg); }
        else { PUT(-1, 4, leg); PUT(1, 4, leg); }
    }
#undef RECT
#undef PUT
}

/* The 13x4 meter of gfx_frontier_unit_vitals, origin at its left edge. */
static void
frontier_obj_meter_frame(u8 *canvas, int band, int fill)
{
    static const u8 lit[3] = {C_RED, C_GOLD, C_GREEN}, dark[3] = {C_RED_DARK, C_GOLD_DARK, C_GREEN_DARK};
    for (int row = 0; row < 4; ++row)
        for (int c = 0; c < 13; ++c) {
            int color = C_BLACK;
            if ((row == 1 || row == 2) && c % 3)
                color = c < 3 * fill ? (row == 1 ? lit[band] : dark[band]) : (row == 1 ? C_STONE : C_UI);
            frontier_obj_put(canvas, 16, 8, c, row, color);
        }
}

#ifdef GBA_HOST
static u8 frontier_obj_host_vram[FRONTIER_OBJ_VRAM_BYTES];
#define FRONTIER_OBJ_VRAM32 ((u32 *)(void *)frontier_obj_host_vram)
#else
#define FRONTIER_OBJ_VRAM32 ((volatile u32 *)0x06014000)
#endif

static void
frontier_obj_store(unsigned offset, const u32 *canvas, unsigned bytes)
{
    for (unsigned i = 0; i < bytes / 4; ++i) FRONTIER_OBJ_VRAM32[offset / 4 + i] = canvas[i];
}

static void __attribute__((noinline))
frontier_obj_init(void)
{
    u32 canvas[FRONTIER_OBJ_FIGHTER_BYTES / 4];
    for (int kind = 0; kind < FRONTIER_OBJ_FIGHTERS; ++kind)
        for (int hostile = 0; hostile < 2; ++hostile)
            for (int walk = 0; walk < 4; ++walk) {
                for (unsigned i = 0; i < sizeof canvas / 4; ++i) canvas[i] = 0;
                frontier_obj_unit_frame((u8 *)canvas, kind, hostile, walk, 0);
                frontier_obj_store((unsigned)((kind * 2 + hostile) * 4 + walk) * FRONTIER_OBJ_FIGHTER_BYTES,
                                   canvas, FRONTIER_OBJ_FIGHTER_BYTES);
            }
    for (int hostile = 0; hostile < 2; ++hostile)
        for (int walk = 0; walk < 3; ++walk)
            for (int cargo = 0; cargo < 3; ++cargo) {
                for (unsigned i = 0; i < sizeof canvas / 4; ++i) canvas[i] = 0;
                frontier_obj_unit_frame((u8 *)canvas, FRONTIER_OBJ_WORKER, hostile, walk, cargo);
                frontier_obj_store(FRONTIER_OBJ_WORKER_BASE +
                                   (unsigned)((hostile * 3 + walk) * 3 + cargo) * FRONTIER_OBJ_SMALL_BYTES,
                                   canvas, FRONTIER_OBJ_SMALL_BYTES);
            }
    for (int band = 0; band < 3; ++band)
        for (int fill = 0; fill < 5; ++fill) {
            for (unsigned i = 0; i < sizeof canvas / 4; ++i) canvas[i] = 0;
            frontier_obj_meter_frame((u8 *)canvas, band, fill);
            frontier_obj_store(FRONTIER_OBJ_METER_BASE + (unsigned)(band * 5 + fill) * FRONTIER_OBJ_SMALL_BYTES,
                               canvas, FRONTIER_OBJ_SMALL_BYTES);
        }
#ifndef GBA_HOST
    volatile u16 *bg = (volatile u16 *)0x05000000, *obj = (volatile u16 *)0x05000200;
    for (int i = 0; i < 256; ++i) obj[i] = bg[i];
    obj[FRONTIER_OBJ_BLACK] = bg[0];
    volatile u32 *oam = (volatile u32 *)0x07000000;
    for (int i = 0; i < FRONTIER_OBJ_MAX; ++i) { oam[i * 2] = 0x0200; oam[i * 2 + 1] = 0; }
    *(volatile u16 *)0x04000040 = (u16)(1 << 8 | 239);  /* WIN0H: x 1..238 */
    *(volatile u16 *)0x04000044 = (u16)(13 << 8 | 119); /* WIN0V: y 13..118 */
    *(volatile u16 *)0x04000048 = 0x0014;               /* inside: BG2 + OBJ */
    *(volatile u16 *)0x0400004a = 0x0004;               /* outside: BG2 */
#endif
}

/* --- Plan ---------------------------------------------------------------- */
/* Charge a 16-wide OBJ to the 8-line bands it touches; fail if any band
 * would exceed the budget. */
static inline __attribute__((always_inline)) int
frontier_obj_band_take(u16 *band, int y, int h)
{
    /* An 8- or 16-line OBJ touches at most three 8-line bands. */
    int b0 = y < 0 ? 0 : y >> 3, b1 = (y + h - 1) >> 3;
    if (b1 > 19) b1 = 19;
    if (b1 < b0) return 1;
    const unsigned limit = FRONTIER_OBJ_LINE_BUDGET - 16;
    if (band[b0] > limit || band[b1] > limit || (b1 - b0 == 2 && band[b0 + 1] > limit)) return 0;
    band[b0] = (u16)(band[b0] + 16);
    if (b1 != b0) band[b1] = (u16)(band[b1] + 16);
    if (b1 - b0 == 2) band[b0 + 1] = (u16)(band[b0 + 1] + 16);
    return 1;
}

/* Called by draw_map after the selection rings and before the body loop. */
static void __attribute__((noinline))
frontier_draw_unit_obj_plan(void)
{
    u32 skip[sizeof frontier_obj_skip / sizeof frontier_obj_skip[0]] = {0};
    unsigned count = 0, obj_units = 0, sw_order = 0, sw_oam = 0, sw_line = 0, sw_other = 0, offscreen = 0;
    unsigned sw_meter = 0;
    frontier_obj_planned = 1;
    if (screen != SCREEN_PLAY || frontier_campaign_selected >= 0) goto done;
    FrontierObjMask mask;
    u16 band[20];
    mask.rows = 0;
    for (int r = 0; r < FRONTIER_OBJ_ROWS; ++r) mask.bits[r] = 0;
    for (int b = 0; b < 20; ++b) band[b] = 0;
    frontier_draw_unit_obj_overlays(&mask);
    u32 *oam = frontier_obj_oam;
    int banded = 0;
    const int cam_x = camx, cam_y = camy - 12;
    for (int i = MAX_UNITS - 1; i >= 0; --i) {
        Unit *q = &u[i];
        if (!q->alive) continue;
        int x = q->x - cam_x, y = q->y - cam_y;
        /* The same tests that decide whether draw_unit draws at all. */
        if (!sc64_unit_body_anchor_in_view(q, x, y)) continue;
        int hostile = q->owner != SIDE;
        if (hostile && !currently_visible(q->x, q->y)) continue;
        int type = q->type, kind;
        if (IS_WORKER(type)) kind = FRONTIER_OBJ_WORKER;
        else if (type == U_MARINE) kind = frontier_owner_faction(q->owner);
        else if (type == U_FIREBAT) kind = FRONTIER_OBJ_BREACHER;
        else if (type == U_MEDIC) kind = FRONTIER_OBJ_PATCHER;
        else kind = -1;
        int meter = -1;
        if (kind >= 0 && q->selected) {
            /* frontier_draw_unit_meter's own conditions; otherwise the
             * software path draws the generic vitals instead. */
            int hp = q->hp, maxhp = q->maxhp;
            if (x < 6 || x >= 234 || y + 7 < 12 || y + 7 > 116 || maxhp <= 0 ||
                (u32)maxhp > UINT32_MAX / 100u || (hp > 0 && (u32)hp > UINT32_MAX / 100u)) {
                kind = -1;
                ++sw_meter;
            }
            else {
                u32 scaled = hp > 0 ? (u32)hp * 100u : 0, maximum = (u32)maxhp;
                int shade = scaled >= 66 * maximum ? 2 : scaled >= 33 * maximum;
                int fill = scaled >= 85 * maximum ? 4 : scaled >= 62 * maximum ? 3 :
                           scaled >= 39 * maximum ? 2 : scaled > 0;
                meter = shade * 5 + fill;
            }
        }
        if (kind < 0) {
            ++sw_other;
#if SC_FRONTIER_OBJ_BODIES == 1
            frontier_draw_unit_obj_mark(&mask, x - 14, y - 14, x + 14, y + 18);
#endif
            continue;
        }
        int worker = kind == FRONTIER_OBJ_WORKER;
        int l = worker ? x - 3 : x - 5, t = worker ? y - 4 : y - 6;
        int r = worker ? x + 8 : x + 5, btm = worker ? y + 3 : y + 5;
        if (meter >= 0) {
            l = x - 6;
            r = r < x + 6 ? x + 6 : r;
            btm = y + 10;
        }
        if (r < 1 || l > 238 || btm < 13 || t > 118) {
            /* Everything it would draw is outside the interior and is
             * covered by the field frame or never reaches the page. */
            (void)sc64_walk_track(q);
            skip[(unsigned)i >> 5] |= 1u << ((unsigned)i & 31u);
            ++offscreen;
            continue;
        }
        if (frontier_draw_unit_obj_hit(&mask, l, t, r, btm)) {
            ++sw_order;
#if SC_FRONTIER_OBJ_BODIES == 1
            frontier_draw_unit_obj_mark(&mask, l, t, r, btm);
#endif
            continue;
        }
        if (count + 1 + (meter >= 0) > FRONTIER_OBJ_MAX) {
            ++sw_oam;
#if SC_FRONTIER_OBJ_BODIES == 1
            frontier_draw_unit_obj_mark(&mask, l, t, r, btm);
#endif
            continue;
        }
        int oy = worker ? y - 4 : y - 6;
        /* A band holds at most 16 cycles per entry, so the scanline budget
         * needs checking only once the entries could exceed it. */
        if (count + 2 > FRONTIER_OBJ_LINE_BUDGET / 16) {
            if (!banded) {
                for (unsigned e = 0; e < count; ++e) {
                    u32 a0 = oam[e * 2];
                    int ey = (int)(a0 & 255u);
                    (void)frontier_obj_band_take(band, ey >= 160 ? ey - 256 : ey,
                                                 (a0 & 0xc0000000u) ? 16 : 8);
                }
                banded = 1;
            }
            u16 saved[20];
            for (int b = 0; b < 20; ++b) saved[b] = band[b];
            if (!frontier_obj_band_take(band, oy, worker ? 8 : 16) ||
                (meter >= 0 && !frontier_obj_band_take(band, y + 7, 8))) {
                for (int b = 0; b < 20; ++b) band[b] = saved[b];
                ++sw_line;
#if SC_FRONTIER_OBJ_BODIES == 1
                frontier_draw_unit_obj_mark(&mask, l, t, r, btm);
#endif
                continue;
            }
        }
        int walk = sc64_walk_track(q);
        /* attr0: y, 8 bpp, shape; attr1: x, size; attr2: tile (512+), priority 0. */
        if (meter >= 0) {
            oam[count * 2] = ((u32)(y + 7) & 255u) | 0x6000u | ((u32)(x - 6) & 511u) << 16;
            oam[count * 2 + 1] = 512u + (FRONTIER_OBJ_METER_BASE + (unsigned)meter * FRONTIER_OBJ_SMALL_BYTES) / 32u;
            ++count;
        }
        if (worker) {
            int cargo = q->carry > 0 && (q->order == ORDER_MINE || q->order == ORDER_GAS) ?
                        (q->order == ORDER_GAS ? 2 : 1) : 0;
            int stride = walk ? 2 - (walk & 1) : 0;
            oam[count * 2] = ((u32)oy & 255u) | 0x6000u | ((u32)(x - 3) & 511u) << 16;
            oam[count * 2 + 1] = 512u + (FRONTIER_OBJ_WORKER_BASE +
                (unsigned)((hostile * 3 + stride) * 3 + cargo) * FRONTIER_OBJ_SMALL_BYTES) / 32u;
        } else {
            oam[count * 2] = ((u32)oy & 255u) | 0x2000u | (((u32)(x - 5) & 511u) | 0x4000u) << 16;
            oam[count * 2 + 1] = 512u + (unsigned)((kind * 2 + hostile) * 4 + (walk == 4 ? 2 : walk)) *
                                         (FRONTIER_OBJ_FIGHTER_BYTES / 32u);
        }
        ++count;
        skip[(unsigned)i >> 5] |= 1u << ((unsigned)i & 31u);
        ++obj_units;
    }
    ++frontier_obj_stats.plans;
    if (!banded)
        for (unsigned e = 0; e < count; ++e) {
            u32 a0 = oam[e * 2];
            int ey = (int)(a0 & 255u);
            (void)frontier_obj_band_take(band, ey >= 160 ? ey - 256 : ey, (a0 & 0xc0000000u) ? 16 : 8);
        }
    for (int b = 0; b < 20; ++b)
        if (band[b] > frontier_obj_stats.max_line) frontier_obj_stats.max_line = band[b];
done:
    for (unsigned w = 0; w < sizeof skip / sizeof skip[0]; ++w) frontier_obj_skip[w] = skip[w];
    frontier_obj_count = (u8)count;
    frontier_obj_stats.obj_units += obj_units;
    frontier_obj_stats.obj_entries += count;
    frontier_obj_stats.sw_order += sw_order;
    frontier_obj_stats.sw_oam_full += sw_oam;
    frontier_obj_stats.sw_line += sw_line;
    frontier_obj_stats.sw_other += sw_other;
    frontier_obj_stats.sw_meter += sw_meter;
    frontier_obj_stats.offscreen += offscreen;
    if (count > frontier_obj_stats.max_entries) frontier_obj_stats.max_entries = count;
}

/* Called by gfx_end right after it flips the page, inside the VBlank that
 * shows the page this plan belongs to. A frame drawn without a plan (title,
 * menus) empties OAM. */
void
frontier_obj_present(void)
{
    if (!frontier_obj_ready) {
        frontier_obj_init();
        frontier_obj_ready = 1;
    }
    unsigned count = frontier_obj_planned ? frontier_obj_count : 0;
#ifndef GBA_HOST
    if (count) {
        *(volatile u32 *)0x040000d4 = (u32)(uintptr_t)frontier_obj_oam;
        *(volatile u32 *)0x040000d8 = 0x07000000u;
        *(volatile u32 *)0x040000dc = 0x84000000u | (count * 2u);
        while (*(volatile u32 *)0x040000dc & 0x80000000u) {}
    }
    for (unsigned i = count; i < frontier_obj_live; ++i)
        ((volatile u16 *)0x07000000)[i * 4] = 0x0200;
    *(volatile u16 *)0x04000000 |= 0x3040; /* OBJ on, WIN0 on, 1D OBJ tiles */
#endif
    frontier_obj_live = (u8)count;
    frontier_obj_planned = 0;
}
