/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FRONTIER_EXPLORATION_H
#define FRONTIER_EXPLORATION_H

/* Frontier keeps a byte visibility grid for terrain and actor queries. */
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

_Static_assert(MAP_COLS == 64 && MAP_ROWS == 64,
               "The packed Frontier union uses two words per map row");
static u32 frontier_visible_previous[MAP_ROWS * 2];
static int frontier_visible_valid;
/* The union of one sight pass. update_exploration keeps it in a stack
 * buffer, which is IWRAM, so each stamped row costs single-cycle accesses. */
static u32 *frontier_visible_union;

static void __attribute__((noinline))
frontier_begin_visible(u32 *next)
{
    memset(next, 0, MAP_ROWS * 2 * sizeof *next);
    frontier_visible_union = next;
}

/* update_exploration opens each pass with this. */
#define SIGHT_BEGIN \
    u32 frontier_visible_rows[MAP_ROWS * 2]; \
    frontier_begin_visible(frontier_visible_rows)

#ifdef SC_FRONTIER_FOG_SIGNAL
/* The fog change signal. Every change of a visible or explored tile sets
 * its bit, in the union's two-words-per-row layout, for each consumer: the
 * minimap and, with the field cache, the two display pages. A consumer
 * reads and clears its own bits; the row words say which rows hold any.
 * Replacing either grid (restart, load) advances the epoch instead, which
 * invalidates all. */
#ifdef SC_FRONTIER_FIELD_CACHE
enum { FRONTIER_FOG_CONSUMERS = 3, FRONTIER_FOG_MINIMAP = 2 };
#else
enum { FRONTIER_FOG_CONSUMERS = 1, FRONTIER_FOG_MINIMAP = 0 };
#endif
static u32 frontier_fog_epoch;
static u32 frontier_fog_cells[FRONTIER_FOG_CONSUMERS][MAP_ROWS * 2];
static u32 frontier_fog_rows[FRONTIER_FOG_CONSUMERS][MAP_ROWS / 32];

static inline void
frontier_fog_note(unsigned word, u32 cells)
{
    u32 row_bit = 1u << ((word >> 1) & 31u);
    unsigned row_word = word >> 6;
    for (unsigned k = 0; k < FRONTIER_FOG_CONSUMERS; ++k) {
        frontier_fog_cells[k][word] |= cells;
        frontier_fog_rows[k][row_word] |= row_bit;
    }
}

/* The lowest set bit of a nonzero word. ARMv4 has no count-zeros
 * instruction and the library routine is slow. */
static inline int
frontier_ctz(u32 x)
{
    static const u8 table[32] = {
        0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
        31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9};
    return table[((x & -x) * 0x077cb531u) >> 27];
}

/* Clear one consumer's bits after it has used them. */
static inline void
frontier_fog_consume(unsigned consumer)
{
    u32 *cells = frontier_fog_cells[consumer];
    for (unsigned w = 0; w < MAP_ROWS / 32; ++w) {
        for (u32 rows = frontier_fog_rows[consumer][w]; rows; rows &= rows - 1) {
            unsigned row = w * 32u + (unsigned)frontier_ctz(rows);
            cells[2 * row] = cells[2 * row + 1] = 0;
        }
        frontier_fog_rows[consumer][w] = 0;
    }
}
#define FRONTIER_FOG_RESET() ((void)++frontier_fog_epoch)
#else
#define frontier_fog_note(word, cells) ((void)0)
#define FRONTIER_FOG_RESET() ((void)0)
#endif

/* Publish only the groups whose four tile values changed. */
static void FRONTIER_HOT __attribute__((noinline))
frontier_finish_visible(void)
{
    static const u32 expand[16] = {
        0x00000000, 0x00000001, 0x00000100, 0x00000101,
        0x00010000, 0x00010001, 0x00010100, 0x00010101,
        0x01000000, 0x01000001, 0x01000100, 0x01000101,
        0x01010000, 0x01010001, 0x01010100, 0x01010101
    };
    if (!frontier_visible_valid) {
        FRONTIER_FOG_RESET();
        frontier_clear_visible();
        memset(frontier_visible_previous, 0, sizeof(frontier_visible_previous));
    }
    FrontierVisibilityWord *output = (FrontierVisibilityWord *)(void *)visible;
    for (unsigned i = 0; i < MAP_ROWS * 2; ++i) {
        u32 word = frontier_visible_union[i];
        u32 diff = word ^ frontier_visible_previous[i];
        if (!diff) continue;
        frontier_visible_previous[i] = word;
        frontier_fog_note(i, diff);
        FrontierVisibilityWord *dst = output + 8 * i;
        for (; diff; ++dst, word >>= 4, diff >>= 4) {
            if (!(diff & 15u)) continue;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            *dst = __builtin_bswap32(expand[word & 15u]);
#else
            *dst = expand[word & 15u];
#endif
        }
    }
    frontier_visible_valid = 1;
    frontier_visible_union = 0;
}

static inline void
frontier_visible_stamp(int row, int left, int right)
{
    if (left > right) return;
    u32 *words = frontier_visible_union + 2 * row;
    if (left < 32) {
        unsigned end = right < 32 ? (unsigned)right : 31u;
        words[0] |= (UINT32_MAX << (unsigned)left) & (UINT32_MAX >> (31u - end));
    }
    if (right >= 32) {
        unsigned start = left > 32 ? (unsigned)left - 32u : 0u;
        words[1] |= (UINT32_MAX << start) & (UINT32_MAX >> (63u - (unsigned)right));
    }
}

/* Exploration only adds tiles until the explored grid is replaced. Each
 * center has one bit per supported radius, packed two centers to a byte. */
static u8 frontier_explored_centers[MAP_CELLS / 2];

static void
frontier_reset_exploration_cache(void)
{
    memset(frontier_explored_centers, 0, sizeof(frontier_explored_centers));
    frontier_visible_valid = 0;
    FRONTIER_FOG_RESET();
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

#ifdef SC_FRONTIER_FOG_SIGNAL
/* The tiles of a new explored stamp, written from ROM. A center tile and
 * radius stamp only once until the grid is replaced, so this is rare. The
 * grid stores the same bytes as before; each byte it changes is noted. */
static void __attribute__((noinline))
frontier_explored_stamp(int c, int r, int radius, const u8 *span)
{
    int top = r - radius < 0 ? 0 : r - radius;
    int bottom = r + radius < MAP_ROWS ? r + radius : MAP_ROWS - 1;
    for (int row = top; row <= bottom; row++) {
        int width = span[row < r ? r - row : row - r];
        int left = c - width < 0 ? 0 : c - width;
        int right = c + width < MAP_COLS ? c + width : MAP_COLS - 1;
        u8 *cell = explored + row * MAP_COLS;
        u32 changed[2] = {0, 0};
        for (int col = left; col <= right; col++) {
            if (cell[col] == 1) continue;
            cell[col] = 1;
            changed[col >> 5] |= 1u << (col & 31);
        }
        if (changed[0]) frontier_fog_note(2u * (unsigned)row, changed[0]);
        if (changed[1]) frontier_fog_note(2u * (unsigned)row + 1u, changed[1]);
    }
}
#endif

#endif
