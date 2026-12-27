/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SC64_CONSTRUCTION_TIME_H
#define SC64_CONSTRUCTION_TIME_H

/* The scripted Overmind has a one-tick placeholder and no construction
 * order. Zero-time actors and add-ons keep their existing clocks too. */
static inline int sc64_construction_has_work_clock(
    int type, const Sc64RaceBuildingRule *rule)
{
    if (!rule || rule->build_frames <= 1) return 0;
    if (rule->race == R_ZERG) return 1;
    if (rule->race != R_TER) return 0;
    if (rule->worker == U_SCV) return 1;

    /* Science Facility and Armory can have worker 255 in campaign
     * profiles. Match their timing without changing placement rights
     * or scanning the build menu for each work update. */
    int raw = sc64_race_raw_building(type);
    return raw == 116 || raw == 123;
}

/* A loaded CHP1 site keeps its original activation and HP schedule until
 * completion. Bit 13 is below the two Z7 morph flags and is preserved by
 * every building codec. New slots start with clear flags. */
#define SC64_CHP1_SITE 0x2000u

static inline int sc64_construction_updates_for(int type, int legacy)
{
    const Sc64RaceBuildingRule *rule = sc64_race_building_rule(type);
    if (!rule) return 0;
    int ticks = rule->build_frames;
    if (legacy || !sc64_construction_has_work_clock(type, rule))
        return (ticks * 5 + 3) / 4;

    /* Count the first visible update, then convert elapsed source ticks
     * through activation. SCV foundations take two extra ticks, Drone
     * foundations and building morphs eight. Eggs use a separate timer. */
    int extra = rule->race == R_TER ? 2 : 8;
    return 1 + ((ticks + extra) * 5) / 4;
}

static inline int sc64_construction_updates(int type)
{
    return sc64_construction_updates_for(type, 0);
}

#endif
