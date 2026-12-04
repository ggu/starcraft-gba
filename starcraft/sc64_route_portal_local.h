/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_ROUTE_PORTAL_LOCAL_H
#define SC64_ROUTE_PORTAL_LOCAL_H

enum { PORTAL_CAP = 64, PORTAL_SEEDS = 9, PORTAL_MARK_BYTES = 2048 };

typedef struct {
    u16 *cell;
    u8 *direction;
} PortalQueue;

static inline unsigned portal_code(const u8 *field, unsigned cell)
{
    unsigned bit = cell * 3u, at = bit >> 3, shift = bit & 7u;
    unsigned val = field[at];
    if (shift > 5) val |= (unsigned)field[at + 1] << 8;
    return (val >> shift) & 7u;
}

static inline void portal_put(u8 *field, unsigned cell, unsigned direction)
{
    unsigned bit = cell * 3u, at = bit >> 3, shift = bit & 7u;
    unsigned val = field[at];
    if (shift > 5) val |= (unsigned)field[at + 1] << 8;
    val = (val & ~(7u << shift)) | (direction << shift);
    field[at] = (u8)val;
    if (shift > 5) field[at + 1] = (u8)(val >> 8);
}

static inline unsigned portal_has(const u8 *bits, unsigned cell)
{
    return (bits[cell >> 3] >> (cell & 7u)) & 1u;
}

static unsigned portal_seeds(const u8 *walk, unsigned goal, u16 *seeds)
{
    if (portal_has(walk, goal)) {
        seeds[0] = (u16)goal;
        return 1;
    }
    int x = (int)(goal & 127u), y = (int)(goal >> 7);
    unsigned n = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int sx = x + dx, sy = y + dy;
            if ((unsigned)sx >= 128 || (unsigned)sy >= 128) continue;
            unsigned cell = (unsigned)(sy * 128 + sx);
            if (portal_has(walk, cell)) seeds[n++] = (u16)cell;
        }
    }
    return n;
}

static inline int
portal_push(PortalQueue *queue, u8 *seen, const u8 *walk,
            unsigned *write, unsigned cell, unsigned direction)
{
    unsigned m = 1u << (cell & 7u), at = cell >> 3;
    if (!(walk[at] & m) || (seen[at] & m)) return 1;
    unsigned i = *write;
    if (i == PORTAL_CAP) return 0;
    seen[at] |= (u8)m;
    queue->cell[i] = (u16)cell;
    queue->direction[i] = (u8)direction;
    *write = i + 1;
    return 1;
}

static int __attribute__((noinline))
portal_probe(PortalQueue *queue, u8 *seen, const u8 *walk,
             unsigned goal, unsigned donor_goal, const u8 *donor)
{
    u16 old[PORTAL_SEEDS];
    unsigned other = portal_seeds(walk, donor_goal, old);
    if (!other) return 0;
    unsigned tail = portal_seeds(walk, goal, queue->cell);
    if (!tail) return 0;
    memset(seen, 0, PORTAL_MARK_BYTES);
    for (unsigned i = 0; i < tail; ++i) {
        unsigned cell = queue->cell[i];
        seen[cell >> 3] |= (u8)(1u << (cell & 7u));
        queue->direction[i] = 0;
    }
    /* At a layer boundary a lone queued cell separates every expanded cell
     * from the rest of the grid. If all donor seeds are on the expanded side
     * (or at the separator), both floods enter the rest through that cell.
     * The suffix keeps the donor's FIFO tie order. The local queue supplies
     * new directions for the whole expanded side and the separator itself. */
    unsigned head = 0;
    while (head < tail) {
        unsigned end = tail;
        if (end - head == 1 && portal_code(donor, queue->cell[head]) != 7) {
            unsigned i = 0;
            while (i < other && portal_has(seen, old[i])) ++i;
            if (i == other) return (int)tail;
        }
        for (; head < end; ++head) {
            unsigned cell = queue->cell[head];
            unsigned x = cell & 127u;
            if (x && !portal_push(queue, seen, walk, &tail, cell - 1, 1)) return 0;
            if (x < 127 && !portal_push(queue, seen, walk, &tail, cell + 1, 2)) return 0;
            if (cell >= 128 && !portal_push(queue, seen, walk, &tail, cell - 128, 3)) return 0;
            if (cell < 16256 && !portal_push(queue, seen, walk, &tail, cell + 128, 4)) return 0;
        }
    }
    return 0;
}

static inline int
portal_apply(u8 *field, const u8 *donor, int reached,
             const PortalQueue *queue, unsigned count)
{
    sc64_wide_copy_field(field, donor);
    for (unsigned i = 0; i < count; ++i) {
        unsigned cell = queue->cell[i];
        if (portal_code(field, cell) == 7) ++reached;
        portal_put(field, cell, queue->direction[i]);
    }
    return reached;
}
#endif
