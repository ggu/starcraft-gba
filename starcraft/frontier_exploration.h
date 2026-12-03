/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_EXPLORATION_H
#define FRONTIER_EXPLORATION_H

/* Frontier keeps a byte visibility grid. Clear aligned words to avoid a
 * byte-store loop over all 4,096 cells in every simulation update. */
typedef u32 FrontierVisibilityWord __attribute__((may_alias));
_Static_assert(sizeof(visible) % 16 == 0, "Visibility clear uses four-word groups");

static inline void
frontier_clear_visible(void)
{
    volatile FrontierVisibilityWord *words = (FrontierVisibilityWord *)(void *)visible;
    for (unsigned i = 0; i < sizeof(visible) / sizeof(*words); i += 4) {
        words[i] = 0;
        words[i + 1] = 0;
        words[i + 2] = 0;
        words[i + 3] = 0;
    }
}

_Static_assert(MAP_COLS % 4 == 0 && sizeof visible == MAP_COLS * MAP_ROWS,
               "Visibility spans require aligned byte rows");
/* For every absolute pixel offset dy, floor(sqrt(radius² - dy²)).
 * The original circle therefore writes a single contiguous span per row. */
static inline const u8 *
frontier_visible_widths(int radius)
{
    static const u8 width_56[] = {
        56, 55, 55, 55, 55, 55, 55, 55, 55, 55, 55, 54,
        54, 54, 54, 53, 53, 53, 53, 52, 52, 51, 51, 51,
        50, 50, 49, 49, 48, 47, 47, 46, 45, 45, 44, 43,
        42, 42, 41, 40, 39, 38, 37, 35, 34, 33, 31, 30,
        28, 27, 25, 23, 20, 18, 14, 10, 0,
    };
    static const u8 width_72[] = {
        72, 71, 71, 71, 71, 71, 71, 71, 71, 71, 71, 71,
        70, 70, 70, 70, 70, 69, 69, 69, 69, 68, 68, 68,
        67, 67, 67, 66, 66, 65, 65, 64, 64, 63, 63, 62,
        62, 61, 61, 60, 59, 59, 58, 57, 56, 56, 55, 54,
        53, 52, 51, 50, 49, 48, 47, 46, 45, 43, 42, 41,
        39, 38, 36, 34, 32, 30, 28, 26, 23, 20, 16, 11,
        0,
    };
    static const u8 width_112[] = {
        112, 111, 111, 111, 111, 111, 111, 111, 111, 111, 111, 111,
        111, 111, 111, 110, 110, 110, 110, 110, 110, 110, 109, 109,
        109, 109, 108, 108, 108, 108, 107, 107, 107, 107, 106, 106,
        106, 105, 105, 104, 104, 104, 103, 103, 102, 102, 102, 101,
        101, 100, 100, 99, 99, 98, 98, 97, 96, 96, 95, 95,
        94, 93, 93, 92, 91, 91, 90, 89, 88, 88, 87, 86,
        85, 84, 84, 83, 82, 81, 80, 79, 78, 77, 76, 75,
        74, 72, 71, 70, 69, 67, 66, 65, 63, 62, 60, 59,
        57, 55, 54, 52, 50, 48, 46, 43, 41, 38, 36, 33,
        29, 25, 21, 14, 0,
    };
    return radius == 56 ? width_56 : radius == 72 ? width_72 : width_112;
}

static inline void
frontier_visible_stamp(int row, int left, int right)
{
    u8 *dst = visible + row * MAP_COLS;
    while (left <= right && (left & 3)) dst[left++] = 1;
    while (right - left >= 3) {
        *(FrontierVisibilityWord *)(void *)(dst + left) = 0x01010101u;
        left += 4;
    }
    while (left <= right) dst[left++] = 1;
}

/* Exploration only adds tiles until the explored grid is replaced. Each
 * center has one bit per supported radius, packed two centers to a byte. */
static u8 frontier_explored_centers[MAP_CELLS / 2];

static void
frontier_reset_exploration_cache(void)
{
    memset(frontier_explored_centers, 0, sizeof(frontier_explored_centers));
}

static inline int
frontier_explored_before(int col, int row, int radius)
{
    static const u8 radius_bit[] = {[3] = 1, [4] = 2, [5] = 4, [7] = 8};
    if ((unsigned)col >= MAP_COLS || (unsigned)row >= MAP_ROWS) return 0;
    unsigned cell = (unsigned)(row * MAP_COLS + col);
    u8 mask = (u8)(radius_bit[radius] << ((cell & 1u) * 4));
    u8 *known = &frontier_explored_centers[cell >> 1];
    if (*known & mask) return 1;
    *known |= mask;
    return 0;
}

#endif
