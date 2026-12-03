/* SPDX-License-Identifier: GPL-3.0-or-later */
_Static_assert(C_BLACK == 0, "Packed vitals require a zero-valued border");
/* A black divider starts each three-pixel cell in the 13-pixel meter.
 * Compile that rule for the four alignments and both shade rows. */
#define FRONTIER_METER_PIXEL(x, fill, color, empty) \
    ((x) < 0 || (x) >= 13 || (x) % 3 == 0 ? C_BLACK : (x) < 3 * (fill) ? (color) : (empty))
#define FRONTIER_METER_WORD(x, fill, color, empty) ( \
    (u32)FRONTIER_METER_PIXEL(x, fill, color, empty) | \
    (u32)FRONTIER_METER_PIXEL((x) + 1, fill, color, empty) << 8 | \
    (u32)FRONTIER_METER_PIXEL((x) + 2, fill, color, empty) << 16 | \
    (u32)FRONTIER_METER_PIXEL((x) + 3, fill, color, empty) << 24)
#define FRONTIER_METER_PHASE(phase, fill, color, empty) { \
    FRONTIER_METER_WORD(0 - (phase), fill, color, empty), \
    FRONTIER_METER_WORD(4 - (phase), fill, color, empty), \
    FRONTIER_METER_WORD(8 - (phase), fill, color, empty), \
    FRONTIER_METER_WORD(12 - (phase), fill, color, empty) }
#define FRONTIER_METER_ROW(fill, color, empty) { \
    FRONTIER_METER_PHASE(0, fill, color, empty), FRONTIER_METER_PHASE(1, fill, color, empty), \
    FRONTIER_METER_PHASE(2, fill, color, empty), FRONTIER_METER_PHASE(3, fill, color, empty) }
#define FRONTIER_METER_FILL(fill, color, dark) { \
    FRONTIER_METER_ROW(fill, color, C_STONE), FRONTIER_METER_ROW(fill, dark, C_UI) }
#define FRONTIER_METER_BAND(color, dark) { \
    FRONTIER_METER_FILL(0, color, dark), FRONTIER_METER_FILL(1, color, dark), \
    FRONTIER_METER_FILL(2, color, dark), FRONTIER_METER_FILL(3, color, dark), \
    FRONTIER_METER_FILL(4, color, dark) }
static const u32 frontier_vital_words[3][5][2][4][4] = {
    FRONTIER_METER_BAND(C_RED, C_RED_DARK),
    FRONTIER_METER_BAND(C_GOLD, C_GOLD_DARK),
    FRONTIER_METER_BAND(C_GREEN, C_GREEN_DARK),
};
#undef FRONTIER_METER_BAND
#undef FRONTIER_METER_FILL
#undef FRONTIER_METER_ROW
#undef FRONTIER_METER_PHASE
#undef FRONTIER_METER_WORD
#undef FRONTIER_METER_PIXEL
