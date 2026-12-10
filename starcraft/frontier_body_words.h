/* SPDX-License-Identifier: GPL-3.0-or-later */
#if !defined(SC_ORIGINAL_SKIRMISH) || defined(SC64_RACES) || defined(SC64_HAS_SPRITES) || \
    defined(SC64_IMPORTED_MISSION) || defined(SC64_TILE_RENDERER)
#error "This painter requires the original Frontier bodies and Mode 4"
#endif
/* Each glyph describes its colors once, in screen order. Compile the same
 * rows for all framebuffer alignments and both team colors. Transparent
 * lanes have both a zero color byte and a zero mask byte. */
#define FRONTIER_CLEAR (-1)
#define FRONTIER_BODY_PIXEL(pixel) ((pixel) == FRONTIER_CLEAR ? 0 : (pixel))
#define FRONTIER_BODY_WORD(a, b, c, d) ((u32)(a) | (u32)(b) << 8 | (u32)(c) << 16 | (u32)(d) << 24)
#define FRONTIER_BODY_MASK(pixel) ((pixel) == FRONTIER_CLEAR ? 0u : 255u)
#define FRONTIER_BODY_GROUP(a, b, c, d) \
    FRONTIER_BODY_WORD(FRONTIER_BODY_PIXEL(a), FRONTIER_BODY_PIXEL(b), \
                       FRONTIER_BODY_PIXEL(c), FRONTIER_BODY_PIXEL(d)), \
    FRONTIER_BODY_WORD(FRONTIER_BODY_MASK(a), FRONTIER_BODY_MASK(b), \
                       FRONTIER_BODY_MASK(c), FRONTIER_BODY_MASK(d))
#define FRONTIER_BODY_ROW_7_0(a, b, c, d, e, f, g) \
    FRONTIER_BODY_GROUP(a, b, c, d), \
    FRONTIER_BODY_GROUP(e, f, g, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_7_1(a, b, c, d, e, f, g) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, a, b, c), \
    FRONTIER_BODY_GROUP(d, e, f, g),
#define FRONTIER_BODY_ROW_7_2(a, b, c, d, e, f, g) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, FRONTIER_CLEAR, a, b), \
    FRONTIER_BODY_GROUP(c, d, e, f), \
    FRONTIER_BODY_GROUP(g, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_7_3(a, b, c, d, e, f, g) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, a), \
    FRONTIER_BODY_GROUP(b, c, d, e), \
    FRONTIER_BODY_GROUP(f, g, FRONTIER_CLEAR, FRONTIER_CLEAR),

#define FRONTIER_BODY_ROW_9_0(a, b, c, d, e, f, g, h, i) \
    FRONTIER_BODY_GROUP(a, b, c, d), \
    FRONTIER_BODY_GROUP(e, f, g, h), \
    FRONTIER_BODY_GROUP(i, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_9_1(a, b, c, d, e, f, g, h, i) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, a, b, c), \
    FRONTIER_BODY_GROUP(d, e, f, g), \
    FRONTIER_BODY_GROUP(h, i, FRONTIER_CLEAR, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_9_2(a, b, c, d, e, f, g, h, i) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, FRONTIER_CLEAR, a, b), \
    FRONTIER_BODY_GROUP(c, d, e, f), \
    FRONTIER_BODY_GROUP(g, h, i, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_9_3(a, b, c, d, e, f, g, h, i) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, a), \
    FRONTIER_BODY_GROUP(b, c, d, e), \
    FRONTIER_BODY_GROUP(f, g, h, i),

#define FRONTIER_BODY_ROW_10_0(a, b, c, d, e, f, g, h, i, j) \
    FRONTIER_BODY_GROUP(a, b, c, d), \
    FRONTIER_BODY_GROUP(e, f, g, h), \
    FRONTIER_BODY_GROUP(i, j, FRONTIER_CLEAR, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_10_1(a, b, c, d, e, f, g, h, i, j) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, a, b, c), \
    FRONTIER_BODY_GROUP(d, e, f, g), \
    FRONTIER_BODY_GROUP(h, i, j, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_10_2(a, b, c, d, e, f, g, h, i, j) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, FRONTIER_CLEAR, a, b), \
    FRONTIER_BODY_GROUP(c, d, e, f), \
    FRONTIER_BODY_GROUP(g, h, i, j),
#define FRONTIER_BODY_ROW_10_3(a, b, c, d, e, f, g, h, i, j) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, a), \
    FRONTIER_BODY_GROUP(b, c, d, e), \
    FRONTIER_BODY_GROUP(f, g, h, i), \
    FRONTIER_BODY_GROUP(j, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR),

#define FRONTIER_BODY_ROW_11_0(a, b, c, d, e, f, g, h, i, j, k) \
    FRONTIER_BODY_GROUP(a, b, c, d), \
    FRONTIER_BODY_GROUP(e, f, g, h), \
    FRONTIER_BODY_GROUP(i, j, k, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_11_1(a, b, c, d, e, f, g, h, i, j, k) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, a, b, c), \
    FRONTIER_BODY_GROUP(d, e, f, g), \
    FRONTIER_BODY_GROUP(h, i, j, k),
#define FRONTIER_BODY_ROW_11_2(a, b, c, d, e, f, g, h, i, j, k) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, FRONTIER_CLEAR, a, b), \
    FRONTIER_BODY_GROUP(c, d, e, f), \
    FRONTIER_BODY_GROUP(g, h, i, j), \
    FRONTIER_BODY_GROUP(k, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR),
#define FRONTIER_BODY_ROW_11_3(a, b, c, d, e, f, g, h, i, j, k) \
    FRONTIER_BODY_GROUP(FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, a), \
    FRONTIER_BODY_GROUP(b, c, d, e), \
    FRONTIER_BODY_GROUP(f, g, h, i), \
    FRONTIER_BODY_GROUP(j, k, FRONTIER_CLEAR, FRONTIER_CLEAR),

#define FRONTIER_DRAW_FOUNDRY(row, team) \
    row(C_SILVER, C_SILVER, C_SILVER, C_SILVER, C_SILVER, C_SILVER, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(C_SILVER, C_SILVER, C_SILVER, C_SILVER, C_SILVER, C_SILVER, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, team, team, team, team, team, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, team, team, team, team, team, FRONTIER_CLEAR, C_SILVER, C_SILVER) \
    row(FRONTIER_CLEAR, team, team, team, team, C_SILVER, C_SILVER, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, team, team, team, C_SILVER, team, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, team, team, team, team, team, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, team, team, team, team, team, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, team, team, team, team, team, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR)

#define FRONTIER_DRAW_ROVERS(row, team) \
    row(FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, C_CYAN, C_CYAN, C_CYAN, C_CYAN, C_CYAN, C_CYAN, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, C_CYAN, C_CYAN, C_CYAN, C_CYAN, C_CYAN, C_CYAN, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, team, team, team, team, team, team, team, team, team, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, team, team, team, team, team, team, team, team, team, C_WHITE) \
    row(FRONTIER_CLEAR, team, team, team, team, team, team, team, team, team, FRONTIER_CLEAR) \
    row(C_SILVER, C_SILVER, C_SILVER, C_SILVER, C_SILVER, C_SILVER, C_SILVER, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR)

#define FRONTIER_DRAW_BULWARK(row, team) \
    row(FRONTIER_CLEAR, C_GOLD, C_GOLD, C_GOLD, C_GOLD, C_GOLD, C_GOLD, C_GOLD, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(FRONTIER_CLEAR, C_GOLD, C_GOLD, C_GOLD, C_GOLD, C_GOLD, C_GOLD, C_GOLD, FRONTIER_CLEAR, FRONTIER_CLEAR) \
    row(team, team, team, team, team, team, team, team, team, FRONTIER_CLEAR) \
    row(team, team, team, team, team, team, team, team, C_SILVER, C_SILVER) \
    row(team, team, team, team, team, team, team, team, C_SILVER, C_SILVER) \
    row(team, team, team, team, team, team, team, team, C_SILVER, C_SILVER) \
    row(team, C_SHADOW, C_SHADOW, C_SHADOW, C_SHADOW, C_SHADOW, C_SHADOW, C_SHADOW, C_SILVER, C_SILVER) \
    row(team, C_SHADOW, C_SHADOW, C_SHADOW, C_SHADOW, C_SHADOW, C_SHADOW, C_SHADOW, team, FRONTIER_CLEAR) \
    row(team, team, team, team, team, team, team, team, team, FRONTIER_CLEAR)

#define FRONTIER_DRAW_WORKER(row, team) \
    row(FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, C_SILVER, FRONTIER_CLEAR) \
    row(team, team, team, team, team, team, team) \
    row(team, team, team, team, team, team, team) \
    row(team, team, team, team, team, team, team) \
    row(team, team, team, team, team, team, team) \
    row(team, team, team, team, team, team, team) \
    row(C_GOLD, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR, FRONTIER_CLEAR)

#define FRONTIER_BODY_FRAME(draw, label, team, width, height) \
    static const u32 frontier_body_##label##_0[] = {draw(FRONTIER_BODY_ROW_##width##_0, team)}; \
    static const u32 frontier_body_##label##_1[] = {draw(FRONTIER_BODY_ROW_##width##_1, team)}; \
    static const u32 frontier_body_##label##_2[] = {draw(FRONTIER_BODY_ROW_##width##_2, team)}; \
    static const u32 frontier_body_##label##_3[] = {draw(FRONTIER_BODY_ROW_##width##_3, team)}; \
    _Static_assert(sizeof frontier_body_##label##_0 == ((width + 0 + 3) / 4) * height * 2 * sizeof(u32) && \
                   sizeof frontier_body_##label##_1 == ((width + 1 + 3) / 4) * height * 2 * sizeof(u32) && \
                   sizeof frontier_body_##label##_2 == ((width + 2 + 3) / 4) * height * 2 * sizeof(u32) && \
                   sizeof frontier_body_##label##_3 == ((width + 3 + 3) / 4) * height * 2 * sizeof(u32), "Invalid packed body size"); \
    _Static_assert(width > 0 && width <= 256 && height > 0 && height <= 256, \
                   "gfx_blit_body_words() takes frames gfx_blit_sprite_words() accepts"); \
    static const GbaSpriteWordFrame frontier_body_##label = { \
        width, height, {frontier_body_##label##_0, frontier_body_##label##_1, \
                frontier_body_##label##_2, frontier_body_##label##_3} \
    }
FRONTIER_BODY_FRAME(FRONTIER_DRAW_FOUNDRY, friendly_0, C_TERRAN, 9, 9);
FRONTIER_BODY_FRAME(FRONTIER_DRAW_FOUNDRY, hostile_0, C_ZERG, 9, 9);
FRONTIER_BODY_FRAME(FRONTIER_DRAW_ROVERS, friendly_1, C_TERRAN, 11, 6);
FRONTIER_BODY_FRAME(FRONTIER_DRAW_ROVERS, hostile_1, C_ZERG, 11, 6);
FRONTIER_BODY_FRAME(FRONTIER_DRAW_BULWARK, friendly_2, C_TERRAN, 10, 9);
FRONTIER_BODY_FRAME(FRONTIER_DRAW_BULWARK, hostile_2, C_ZERG, 10, 9);
FRONTIER_BODY_FRAME(FRONTIER_DRAW_WORKER, friendly_3, C_TERRAN, 7, 7);
FRONTIER_BODY_FRAME(FRONTIER_DRAW_WORKER, hostile_3, C_ZERG, 7, 7);

static const GbaSpriteWordFrame *const frontier_bodies[4][2] = {
    {&frontier_body_friendly_0, &frontier_body_hostile_0},
    {&frontier_body_friendly_1, &frontier_body_hostile_1},
    {&frontier_body_friendly_2, &frontier_body_hostile_2},
    {&frontier_body_friendly_3, &frontier_body_hostile_3},
};
#undef FRONTIER_BODY_FRAME
#undef FRONTIER_DRAW_WORKER
#undef FRONTIER_DRAW_BULWARK
#undef FRONTIER_DRAW_ROVERS
#undef FRONTIER_DRAW_FOUNDRY
#undef FRONTIER_BODY_ROW_3
#undef FRONTIER_BODY_ROW_2
#undef FRONTIER_BODY_ROW_1
#undef FRONTIER_BODY_ROW_0
#undef FRONTIER_BODY_GROUP
#undef FRONTIER_BODY_MASK
#undef FRONTIER_BODY_PIXEL
#undef FRONTIER_CLEAR
#undef FRONTIER_BODY_WORD

static inline int frontier_draw_unit_meter(int x, int top, int hp, int maxhp)
{
    if (x < 6 || x >= 234 || top < 12 || top > 116 ||
        maxhp <= 0 || (u32)maxhp > UINT32_MAX / 100u ||
        (hp > 0 && (u32)hp > UINT32_MAX / 100u)) return 0;
#ifdef GBA_SCENE_CLIP
    unsigned clip = gfx_get_clip_y();
    if (top < (int)(clip & 255u) || top + 4 > (int)(clip >> 8)) return 0;
#endif
    u32 scaled = hp > 0 ? (u32)hp * 100u : 0;
    u32 maximum = (u32)maxhp;
    unsigned band = scaled >= 66 * maximum ? 2 : scaled >= 33 * maximum;
    /* The last pixel is a divider. Filling four cells paints it black
     * just as the all-filled meter does. */
    unsigned fill = scaled >= 85 * maximum ? 4 : scaled >= 62 * maximum ? 3 :
                    scaled >= 39 * maximum ? 2 : scaled > 0;
    gfx_frontier_unit_vitals(x - 6, top, band, fill);
    return 1;
}

static void
frontier_draw_body(int kind, int x, int y, int hostile)
{
    static const u8 left[] = {3, 5, 4, 3};
    static const u8 top[] = {5, 3, 5, 3};
    gfx_blit_body_words(x - left[kind], y - top[kind], frontier_bodies[kind][hostile]);
}
