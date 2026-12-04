# Frontier crowded battle pacing

When a unit's intended step is blocked by another unit, Frontier now
scans the nearby collision buckets once. A 480-byte table maps each
neighbor's relative position to the headings it blocks at the mover's
speed. The old collision rule still allows a stacked unit to separate.
The heading loop retains its walkability rules and tie order. When a
bucket snapshot is unavailable or the speed is outside the table, the
loop uses the existing collision query.

The fighter and worker glyphs describe each original shape once in
source. The compiler packs those rows for each framebuffer alignment.
The renderer uses the same palette indices and draws the same movement
and cargo overlays. A selected unit's 13-pixel health meter uses packed
rows with exact percentage thresholds and falls back to the general
painter at clipped edges.

## Paired Stone Gardens replays

Both cases use Bulwark as the player. Each comparison replays the same
buttons on the Foundry cartridge before and after the change.

| Allied CPU seats | Live updates | Mean update cycles | Mean draw cycles | Late updates |
| --- | ---: | ---: | ---: | ---: |
| Foundry, Rovers, Bulwark | 21,572 | 162,414 → 136,679 | 212,754 → 197,801 | 74 → 0 |
| Foundry, Foundry, Rovers | 20,528 | 158,228 → 133,090 | 206,688 → 196,930 | 27 → 0 |

The repeated-faction team wins at game tick 20,184. Its three CPU seats
remain independent owners with the selected faction's unit profiles.
The default profiles use the same code in all three faction cartridges
and in standalone Frontier. The faction builds retain 2,144 bytes
before the IWRAM linker guard and stay at 128 KiB apiece.
