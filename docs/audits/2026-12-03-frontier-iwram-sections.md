# Frontier fast-RAM headroom

Six optional graphics routines had shared an input section with live
IWRAM code. Frontier now links the framebuffer band reader and writer,
window blit, 16×16 blit, transparent sprite blit, and fallback circle
in individual sections. The linker drops each routine when nothing
references it. A referenced routine keeps its existing ARM state and
IWRAM placement. Host and non-Frontier builds keep their existing
attributes.

| Build | Previous IWRAM end | New IWRAM end | Bytes to the guard |
| --- | ---: | ---: | ---: |
| Foundry, Rovers, and Bulwark | `0x03005028` | `0x030044b0` | 3,408 |
| Standalone Frontier | `0x03004cf8` | `0x03004180` | 4,224 |

Each build recovers 2,936 bytes against the `0x03005200` linker guard.
The three faction ROMs remain 128 KiB and BSS sizes are unchanged.
All four ROM payloads match their ELF IWRAM sections at the address
that startup copies from. A forced-reference link places all six
routines inside the same copied section. A non-Frontier ARM build of
`common/gba.c` produced the same object bytes before and after the change.

## Paired playback

The six existing Foundry stress tapes retain the same per-input flip
intervals across 118,463 gameplay updates, with every interval taking
two VBlanks. Mean update, draw, and loop cycles each move by less than
0.0001%. Both mixed-team tapes match all 164 sampled world and display
checkpoints. Timing comes from mGBA guest cycles. Physical GBA SP
timing remains open.
