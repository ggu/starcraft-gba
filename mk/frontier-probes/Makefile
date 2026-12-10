# SPDX-License-Identifier: GPL-3.0-or-later
# Self-running Frontier window probes for handheld pacing measurements.
# Each build plays one benchmark window of tests/frontier_dense_benchmarks.json
# on the Foundry cartridge code and shows its pacing on screen. The normal
# cartridges and the Stone Gardens pacing probe never compile this code.
#
#   make frontier-window-probe FRONTIER_PROBE_WINDOW=full-melee
#   make frontier-window-probe FRONTIER_PROBE_WINDOW=full-melee FRONTIER_PROBE_SAVE=warm.sav
#
# FRONTIER_PROBE_SAVE starts from a save made through the pause menu
# (tools/frontier_window_probe.py save). FRONTIER_PROBE_TAG is the build
# tag shown on the result screen; tools/frontier_window_probe.py pack sets
# it to the commit and REL, OPT or EW1.
#
# FRONTIER_PROBE_EWRAM_ONE_WAIT=1 adds -DGBA_EWRAM_ONE_WAIT (one EWRAM wait
# state; GBA and GBA SP only, see common/gba.c). No product build sets it.
# FRONTIER_PROBE_LOOPS=N plays the window N times, restarting the
# cartridge from its first instruction, and reports how many loops ended
# with the same state.
FRONTIER_PROBE_WINDOW ?= full-melee
FRONTIER_PROBE_SAVE ?=
FRONTIER_PROBE_KIND ?= OPT
FRONTIER_PROBE_TAG ?= $(shell git rev-parse --short=7 HEAD 2>/dev/null || echo unknown) $(FRONTIER_PROBE_KIND)
FRONTIER_PROBE_EWRAM_ONE_WAIT ?=
FRONTIER_PROBE_LOOPS ?=
FRONTIER_PROBE_MODE := $(if $(FRONTIER_PROBE_SAVE),warm,cold)
FRONTIER_PROBE_VARIANT := $(if $(filter 1,$(FRONTIER_PROBE_EWRAM_ONE_WAIT)),-ew1)$(if $(FRONTIER_PROBE_LOOPS),-soak$(FRONTIER_PROBE_LOOPS))
FRONTIER_PROBE_STEM := build/probes/frontier-probe-$(FRONTIER_PROBE_WINDOW)-$(FRONTIER_PROBE_MODE)$(FRONTIER_PROBE_VARIANT)
FRONTIER_PROBE_ROM := build/probes/Frontier-Probe-$(FRONTIER_PROBE_WINDOW)-$(FRONTIER_PROBE_MODE)$(FRONTIER_PROBE_VARIANT).gba
# The probe observes gba_init and gfx_end. A tree with link-time optimization
# routes them in common/gba.h (GBA_PROBE_HOOKS), since LTO ignores --wrap;
# an older tree, such as the release used for REL probes, uses --wrap.
FRONTIER_PROBE_LINK_WRAPS := -Wl,--wrap=gba_init -Wl,--wrap=gfx_end
FRONTIER_PROBE_HOOKS = $(if $(FRONTIER_LD),-DGBA_PROBE_HOOKS)
FRONTIER_PROBE_WRAPS = $(if $(FRONTIER_LD),,$(FRONTIER_PROBE_LINK_WRAPS))
FRONTIER_PROBE_DEFS := $(if $(filter 1,$(FRONTIER_PROBE_EWRAM_ONE_WAIT)),-DGBA_EWRAM_ONE_WAIT)
# The probes compile and link exactly as the Frontier cartridges of the same
# tree do. A tree from before the generated link script and link-time
# optimization (the release, for REL probes) has neither variable and uses
# the plain LDFLAGS and no extra code generation flags, as its cartridges do.
FRONTIER_PROBE_LDFLAGS = $(if $(FRONTIER_LD),$(FRONTIER_LDFLAGS),$(LDFLAGS))

.PHONY: frontier-window-probe frontier-window-probe-data
frontier-window-probe: $(FRONTIER_PROBE_ROM)
	@echo "$(FRONTIER_PROBE_ROM)"
frontier-window-probe-data:
build/probes:
	mkdir -p $@
$(FRONTIER_PROBE_STEM)-data.c: frontier-window-probe-data tools/frontier_window_probe.py tools/frontier_win_replay.py tests/frontier_window_probes.json tests/frontier_dense_benchmarks.json | build/probes
	$(PYTHON) tools/frontier_window_probe.py data $(FRONTIER_PROBE_WINDOW) --tag "$(FRONTIER_PROBE_TAG)" $(if $(FRONTIER_PROBE_SAVE),--resume-save "$(FRONTIER_PROBE_SAVE)") $(if $(FRONTIER_PROBE_LOOPS),--loops $(FRONTIER_PROBE_LOOPS)) $@
# The probe hashes game objects that are static in starcraft/game.c, so it
# links twice: the first link (with a zero table) gives their addresses, the
# second links the same code with the filled table, and the tool checks that
# nothing moved. See common/frontier_window_probe.c.
FRONTIER_PROBE_LINK = $(CC) $(CFLAGS) $(FRONTIER_CODEGEN_FLAGS) -DGBA_PRESENT_VBLANK_EPOCH $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=0 -DSC_FRONTIER_PACING_PROBE -DSC_FRONTIER_WINDOW_PROBE $(FRONTIER_PROBE_HOOKS) $(FRONTIER_PROBE_DEFS) $(COMMON) $(STARCRAFT) common/frontier_window_probe.c
FRONTIER_PROBE_DEPS = common/frontier_window_probe.c $(COMMON) $(COMMON_HEADERS) $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.ld $(FRONTIER_LD) Makefile mk/frontier/Makefile mk/frontier-probes/Makefile $(FRONTIER_SIGHT_MASKS)
$(FRONTIER_PROBE_STEM)-world0.c: tools/frontier_window_probe.py | build/probes
	$(PYTHON) tools/frontier_window_probe.py world $@
$(FRONTIER_PROBE_STEM)-pass1.elf: $(FRONTIER_PROBE_STEM)-data.c $(FRONTIER_PROBE_STEM)-world0.c $(FRONTIER_PROBE_DEPS) | build/probes
	$(FRONTIER_PROBE_LINK) $(FRONTIER_PROBE_STEM)-data.c $(FRONTIER_PROBE_STEM)-world0.c $(FRONTIER_PROBE_LDFLAGS) $(FRONTIER_PROBE_WRAPS) -lgcc -o $@
$(FRONTIER_PROBE_STEM)-world.c: $(FRONTIER_PROBE_STEM)-pass1.elf tools/frontier_window_probe.py
	$(PYTHON) tools/frontier_window_probe.py world $@ --from-elf $<
$(FRONTIER_PROBE_STEM).elf: $(FRONTIER_PROBE_STEM)-pass1.elf $(FRONTIER_PROBE_STEM)-world.c $(FRONTIER_PROBE_DEPS) | build/probes
	$(FRONTIER_PROBE_LINK) $(FRONTIER_PROBE_STEM)-data.c $(FRONTIER_PROBE_STEM)-world.c $(FRONTIER_PROBE_LDFLAGS) $(FRONTIER_PROBE_WRAPS) -Wl,-Map,$(FRONTIER_PROBE_STEM).map -lgcc -o $@
	$(PYTHON) tools/frontier_window_probe.py world $(FRONTIER_PROBE_STEM)-world.ok --check $< $@
	$(SIZE) $@
$(FRONTIER_PROBE_ROM): $(FRONTIER_PROBE_STEM).elf tools/fix_rom.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/fix_rom.py $@ 'FR PROBE' XFPW

# The probe pack: every window, cold and warm, from this tree and from a
# second commit (the release by default), checked in mGBA when a runner is
# given. See docs/FRONTIER-HANDHELD-PACING.md.
FRONTIER_PROBE_PACK ?= build/probe-pack
FRONTIER_PROBE_RUNNER ?=
FRONTIER_PROBE_COMPARE ?= 7b7bdb0c
.PHONY: frontier-probe-pack
frontier-probe-pack:
	$(PYTHON) tools/frontier_window_probe.py pack --output $(FRONTIER_PROBE_PACK) $(if $(FRONTIER_PROBE_RUNNER),--runner $(FRONTIER_PROBE_RUNNER)) $(if $(FRONTIER_PROBE_COMPARE),--compare-ref $(FRONTIER_PROBE_COMPARE))
