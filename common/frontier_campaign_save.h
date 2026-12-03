/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Included by gba.c after the shared SRAM backing and byte access helpers. */
#define FRONTIER_CAMPAIGN_SAVE_BYTES 16u
#define FRONTIER_CAMPAIGN_SAVE_OFFSET (SAVE_SLOT_SIZE - FRONTIER_CAMPAIGN_SAVE_BYTES)
#define FRONTIER_CAMPAIGN_SAVE_TAG 0x31435046u /* FPC1, plus faction in byte 0. */

_Static_assert(FRONTIER_CAMPAIGN_MATCH_PAYLOAD_MAX ==
               SAVE_PAYLOAD_MAX - FRONTIER_CAMPAIGN_SAVE_BYTES,
               "Campaign progress must follow the entire Frontier match payload");

static volatile u8 *frontier_campaign_save_slot(unsigned slot)
{
    return (volatile u8 *)SRAM_BASE + slot * SAVE_SLOT_SIZE + FRONTIER_CAMPAIGN_SAVE_OFFSET;
}

static u32 frontier_campaign_progress_checksum(u32 tag,u32 generation,u32 completed)
{
    return (((tag ^ generation) * 16777619u) ^ completed) * 16777619u;
}

static u32 frontier_campaign_progress_read(const volatile u8 *record,u32 tag,unsigned *completed)
{
    if (sram_get32(record) != tag) return 0;
    u32 generation = sram_get32(record + 4);
    u32 count = sram_get32(record + 8);
    if (!generation || count > FRONTIER_CAMPAIGN_MISSION_COUNT ||
        sram_get32(record + 12) != frontier_campaign_progress_checksum(tag,generation,count))
        return 0;
    *completed = count;
    return generation;
}

static unsigned frontier_campaign_progress_latest(u32 tag,u32 *generation,unsigned *completed)
{
    unsigned first_completed = 0, second_completed = 0;
    u32 first = frontier_campaign_progress_read(frontier_campaign_save_slot(0),tag,&first_completed);
    u32 second = frontier_campaign_progress_read(frontier_campaign_save_slot(1),tag,&second_completed);
    if (second && (!first || (s32)(second - first) > 0)) {
        *generation = second;
        *completed = second_completed;
        return 1;
    }
    *generation = first;
    *completed = first_completed;
    return 0;
}

unsigned frontier_campaign_progress_load(unsigned faction)
{
    if (faction >= 3) return 0;
    u32 generation;
    unsigned completed;
    frontier_campaign_progress_latest(FRONTIER_CAMPAIGN_SAVE_TAG + faction,&generation,&completed);
    return completed;
}

void frontier_campaign_progress_save(unsigned faction,unsigned completed)
{
    if (faction >= 3 || completed > FRONTIER_CAMPAIGN_MISSION_COUNT) return;
    u32 tag = FRONTIER_CAMPAIGN_SAVE_TAG + faction;
    u32 generation;
    unsigned previous;
    unsigned newest = frontier_campaign_progress_latest(tag,&generation,&previous);
    if (completed <= previous) return;
    volatile u8 *record = frontier_campaign_save_slot(generation ? 1u - newest : 0);
    if (++generation == 0) generation = 1;

    /* SRAM stores bytes. Clear the commit byte before updating the record
     * and restore it only after all other bytes are durable. */
    record[3] = 0;
    sram_put32(record + 4,generation);
    sram_put32(record + 8,completed);
    sram_put32(record + 12,frontier_campaign_progress_checksum(tag,generation,completed));
    for (unsigned i = 0; i < 4; ++i) record[i] = (u8)(tag >> (8 * i));
}
