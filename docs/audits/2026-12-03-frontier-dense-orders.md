# Frontier combat frame pacing

The orders pass builds column and row masks for the existing live
owner lists. Intersect the requested rows and columns with the
hostile-owner mask before checking the original strict range and fog
rules. Iterate in actor slot order so equal-distance targets keep
their original priority. Units crossing a sector boundary update
both masks. Actor births invalidate the snapshot and force the
ordinary scan. Invalid coordinates and queries also use that scan.

The planner counts workers, fighters, queued units, providers, and
supply in one pass over units and one over buildings. A completed
command center proves the same minimum-distance coordinates as an
actor scan. A planner with too few fighters to attack can skip
building the target list. The checked-in controller tapes keep
their prior setup and winning ticks.

The route search can prove a crossing on either axis. Candidate
directions retain the native right, left, down, up order even when
the proof transposes the grid. A near point target may use a four-step
detour certificate before the full search. Both changes preserve the
existing fallback. The selection ring has a short packed-pixel path
for its fixed interior shape. At viewport edges it uses the clipped
ellipse painter. The HP bar shares its percentage calculation
between color and fill.

All three faction images remain 128 KiB. Foundry adds 1,408 bytes of
IWRAM and 688 bytes of BSS. The build leaves 472 bytes before the
IWRAM linker guard, which reserves room for the stack.

## Paired pacing

The six Foundry tapes use the same ordinary input on release
`7ff08bbf` and the candidate. A gameplay update is late when it takes
more than two VBlanks to present.

| Mixed Team match | Previous mean update cycles | Candidate mean update cycles | Previous mean draw cycles | Candidate mean draw cycles | Late updates |
| --- | ---: | ---: | ---: | ---: | ---: |
| Stone Gardens | 174,769 | 157,470 | 207,080 | 200,740 | 24 → 0 |
| Transit Yard | 158,945 | 144,148 | 195,668 | 190,787 | 7 → 0 |

All 118,463 gameplay updates across both mixed matches and the four
earlier stress runs present within two VBlanks in the candidate.
The mixed matches average 29.864 updates per second in mGBA.

## Qualification

The target fixture compares 8,192 seeded queries with the old scan
and covers ties, range limits, crossing updates, death, and the
out-of-map fallback. The route fixture compares first steps with
independent BFS, including short detours and both separator axes.
The selection fixture compares the specialized ring with the
original painter across clipped edges, aligned and unaligned
positions, and a poisoned framebuffer.

Physical GBA SP pacing remains open.
