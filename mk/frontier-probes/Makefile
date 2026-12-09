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
# it to the commit and REL or OPT.
FRONTIER_PROBE_WINDOW ?= full-melee
FRONTIER_PROBE_SAVE ?=
FRONTIER_PROBE_KIND ?= OPT
FRONTIER_PROBE_TAG ?= $(shell git rev-parse --short=7 HEAD 2>/dev/null || echo unknown) $(FRONTIER_PROBE_KIND)
FRONTIER_PROBE_MODE := $(if $(FRONTIER_PROBE_SAVE),warm,cold)
FRONTIER_PROBE_STEM := build/probes/frontier-probe-$(FRONTIER_PROBE_WINDOW)-$(FRONTIER_PROBE_MODE)
FRONTIER_PROBE_ROM := build/probes/Frontier-Probe-$(FRONTIER_PROBE_WINDOW)-$(FRONTIER_PROBE_MODE).gba
FRONTIER_PROBE_WRAPS := -Wl,--wrap=gba_init -Wl,--wrap=gfx_end

.PHONY: frontier-window-probe frontier-window-probe-data
frontier-window-probe: $(FRONTIER_PROBE_ROM)
	@echo "$(FRONTIER_PROBE_ROM)"
frontier-window-probe-data:
build/probes:
	mkdir -p $@
$(FRONTIER_PROBE_STEM)-data.c: frontier-window-probe-data tools/frontier_window_probe.py tools/frontier_win_replay.py tests/frontier_window_probes.json tests/frontier_dense_benchmarks.json | build/probes
	$(PYTHON) tools/frontier_window_probe.py data $(FRONTIER_PROBE_WINDOW) --tag "$(FRONTIER_PROBE_TAG)" $(if $(FRONTIER_PROBE_SAVE),--resume-save "$(FRONTIER_PROBE_SAVE)") $@
$(FRONTIER_PROBE_STEM).elf: $(FRONTIER_PROBE_STEM)-data.c common/frontier_window_probe.c $(COMMON) $(COMMON_HEADERS) $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.ld Makefile mk/frontier/Makefile mk/frontier-probes/Makefile $(FRONTIER_SIGHT_MASKS) | build/probes
	$(CC) $(CFLAGS) -DGBA_PRESENT_VBLANK_EPOCH $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=0 -DSC_FRONTIER_PACING_PROBE -DSC_FRONTIER_WINDOW_PROBE $(COMMON) $(STARCRAFT) common/frontier_window_probe.c $< $(LDFLAGS) $(FRONTIER_PROBE_WRAPS) -Wl,-Map,$(FRONTIER_PROBE_STEM).map -lgcc -o $@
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
