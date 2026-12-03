/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <string.h>

/* Use the real cartridge functions and gain access to the host SRAM image
 * for legacy-image, corruption and interrupted-write fixtures. */
#include "../common/gba.c"

#define LEGACY_MATCH_BYTES 15572u
#define LEGACY_MATCH_TAG 0x53434f31u

int main(void)
{
    static u8 match[LEGACY_MATCH_BYTES];
    static u8 restored[LEGACY_MATCH_BYTES];
    static u8 previous_match[sizeof(host_save)];
    u8 second_record[FRONTIER_CAMPAIGN_SAVE_BYTES];
    const unsigned faction = 0;
    volatile u8 *first = frontier_campaign_save_slot(0);
    volatile u8 *second = frontier_campaign_save_slot(1);
    assert(first == &host_save[0x3ff0] && second == &host_save[0x7ff0]);

    /* The previous release alternates checksummed match records at offset 0
     * of each slot. Preserve both complete records byte for byte. */
    memset(match,0x5a,sizeof(match));
    save_write(match,sizeof(match),LEGACY_MATCH_TAG);
    memset(match,0xa5,sizeof(match));
    save_write(match,sizeof(match),LEGACY_MATCH_TAG);
    memcpy(previous_match,host_save,sizeof(previous_match));

    assert(frontier_campaign_progress_load(faction) == 0);
    frontier_campaign_progress_save(faction,FRONTIER_CAMPAIGN_MISSION_COUNT + 1);
    assert(memcmp(previous_match,host_save,sizeof(previous_match)) == 0);
    frontier_campaign_progress_save(faction,1);
    assert(frontier_campaign_progress_load(faction) == 1);
    frontier_campaign_progress_save(faction,2);
    assert(frontier_campaign_progress_load(faction) == 2);
    assert(frontier_campaign_progress_load(1) == 0);
    assert(frontier_campaign_progress_load(2) == 0);
    assert(frontier_campaign_progress_load(3) == 0);
    for (unsigned slot = 0; slot < 2; ++slot) {
        unsigned start = slot * SAVE_SLOT_SIZE;
        assert(memcmp(previous_match + start,host_save + start,0x3ff0) == 0);
    }
    assert(save_read(restored,sizeof(restored),LEGACY_MATCH_TAG));
    assert(memcmp(match,restored,sizeof(match)) == 0);

    for (unsigned i = 0; i < sizeof(second_record); ++i) {
        second_record[i] = second[i];
        second[i] ^= 0x80;
        assert(frontier_campaign_progress_load(faction) == 1);
        second[i] = second_record[i];
    }

    /* Each prefix of the next write leaves the prior mission unlocked. */
    for (unsigned i = 0; i < sizeof(second_record); ++i) second[i] = 0xff;
    second[3] = 0;
    assert(frontier_campaign_progress_load(faction) == 1);
    for (unsigned i = 4; i < sizeof(second_record); ++i) {
        second[i] = second_record[i];
        assert(frontier_campaign_progress_load(faction) == 1);
    }
    for (unsigned i = 0; i < 3; ++i) {
        second[i] = second_record[i];
        assert(frontier_campaign_progress_load(faction) == 1);
    }
    second[3] = second_record[3];
    assert(frontier_campaign_progress_load(faction) == 2);

    /* Replays never move progress backwards or consume a generation. */
    memcpy(previous_match,host_save,sizeof(previous_match));
    frontier_campaign_progress_save(faction,1);
    frontier_campaign_progress_save(faction,2);
    assert(memcmp(previous_match,host_save,sizeof(previous_match)) == 0);

    /* Both subsequent skirmish saves and a match fallback keep progress. */
    memset(match,0x68,sizeof(match));
    save_write(match,sizeof(match),LEGACY_MATCH_TAG);
    memset(match,0x86,sizeof(match));
    save_write(match,sizeof(match),LEGACY_MATCH_TAG);
    assert(frontier_campaign_progress_load(faction) == 2);
    save_test_corrupt_latest(sizeof(match),LEGACY_MATCH_TAG);
    assert(save_read(restored,sizeof(restored),LEGACY_MATCH_TAG));
    assert(restored[0] == 0x68);
    assert(frontier_campaign_progress_load(faction) == 2);

    /* The next nonzero generation wins across a sequence rollover. */
    u32 tag = FRONTIER_CAMPAIGN_SAVE_TAG + faction;
    second[3] = 0;
    sram_put32(first + 4,0xffffffffu);
    sram_put32(first + 12,frontier_campaign_progress_checksum(tag,0xffffffffu,1));
    assert(frontier_campaign_progress_load(faction) == 1);
    frontier_campaign_progress_save(faction,2);
    assert(sram_get32(second + 4) == 1);
    assert(frontier_campaign_progress_load(faction) == 2);
    frontier_campaign_progress_save(faction,4);
    frontier_campaign_progress_save(faction,5);
    assert(frontier_campaign_progress_load(faction) == 5);
    /* The predecessor reader rejects count five and can still load four
     * from the other record. A missing commit byte exercises the fallback. */
    assert(sram_get32(first + 8) == 4 && sram_get32(second + 8) == 5);
    second[3] = 0;
    assert(frontier_campaign_progress_load(faction) == 4);
    return 0;
}
