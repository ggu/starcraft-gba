# Walking animation phase on ARM7TDMI

A walking pose needs the source animation tick modulo its one-byte cycle
length. For positive length, the high word of the phase multiplied by
`floor(UINT32_MAX / length)` is at most one below the true quotient. One
conditional subtraction gives the exact remainder. Slot staggering and
unsigned phase rollover still apply before the modulo. The source-clock
conversion remains shared per frame.

The ROM table takes 1,024 bytes and the Thumb caller invokes an ARM
`UMULL` helper with a conditional correction. All five products retain
their EWRAM and IWRAM endpoints and their cartridge sizes. Linked text
increases by 1,088–1,136 bytes. Six host profiles passed the walk and hover
frame checks and the arithmetic oracle across every stored cycle length,
the first 65,536 phases and the top 1,024 unsigned phases. An independent
synthetic mGBA digest matched all 12,288 cases. That test loop, including
input generation and checksumming, takes about 124 cycles per input with
the helper and 409–568 with the old software divide.

## Gameplay replays

Each race ran 256 neutral and 256 recorded inputs from the same earned
battle journal against the pre-route release. All 1,542 completed pages
match. Seven input boundaries present different completed pages around
a VBlank. The sampled worlds, final gameplay checks and neutral SRAM
exports agree. Neutral mean changes are −0.39% Terran, −0.89% Z10, and
−0.05% P10. Terran, P10, Showcase and Unified rebuild to the identical
candidate bytes after the routing release.

The combined Z10 ROM was replayed against the routing release across
4,901 ordinary dense Z7 inputs. All advancing-frame and route count
samples and all 72 world, palette, raw and presented page samples match.
The walk change lowers total cycles by 0.053%. Peak is effectively flat
at 8.04 million cycles and p95 rises from 2,556,582 to 2,556,769 cycles.
These are mGBA guest measurements. Physical pacing remains open.
