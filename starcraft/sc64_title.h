/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_TITLE_H
#define SC64_TITLE_H

/* The packed menu bank reserves 248..255 for these two text ramps. The
 * briefing and world each install their own palette, so only use them here. */
static void front_engraved(int center, int y, const char *text, int selected)
{
    const Sc64Font *font = &sc64_menu_font;
    int x = center - sc64_font_width_for(font, text)/2;
    for (; *text; ++text) {
        const Sc64FontGlyph *g = sc64_font_glyph(font, *text);
        if (g) {
            /* The advance still uses the original ink bounds. */
            int w = g->width + 1, h = g->height + 1;
            gfx_blit_sprite(x+g->x_offset, y+g->y_offset, w, h,
                            g->pixels + (selected ? 0 : w*h));
        }
        x += sc64_font_advance_for(font, *text);
    }
}

/* Each full cartridge only stores its own stage. Unified can change the
 * foreground faction in the picker, so it needs all three loops. */
static void front_stage(int faction)
{
    static const char *const episodes[] = { "Episode I", "Episode II", "Episode III" };
    unsigned phase = race_front.ticks/2;
#define STAGE_FRAMES(bank) ((bank) + (phase % (sizeof(bank)/(240*98))) * (240*98))
    const u8 *frame;
#if !defined(SC64_CAMPAIGN_RACE)
    frame = faction == 0 ? STAGE_FRAMES(sc64_stage_terran) :
            faction == 1 ? STAGE_FRAMES(sc64_stage_zerg) : STAGE_FRAMES(sc64_stage_protoss);
#elif SC64_CAMPAIGN_RACE == 0
    frame = STAGE_FRAMES(sc64_stage_terran);
#elif SC64_CAMPAIGN_RACE == 1
    frame = STAGE_FRAMES(sc64_stage_zerg);
#else
    frame = STAGE_FRAMES(sc64_stage_protoss);
#endif
#undef STAGE_FRAMES
    gfx_blit_band(0, 62, sc64_menu_stage);
    gfx_blit_band(62, 98, frame);
    gfx_blit_sprite(5, 47, 66, 13, sc64_menu_logo);
    front_engraved(36, 16, sc64_race_names[faction], 0);
    front_engraved(204, 16, episodes[faction], 0);
}

static void front_stage_option(int row, const char *text)
{
    int y = 1 + row*18;
    int selected = row == race_front.row;
    if (selected) front_pointer(67, y+4);
    front_engraved(119, y+3, text, selected);
}
#endif
