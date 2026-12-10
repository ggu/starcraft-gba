# SPDX-License-Identifier: GPL-3.0-or-later
# Independently authored battle maps and the deterministic standalone bot AI.
FRONTIER_ROUTE_CACHE_FLAGS ?= -DSC_FRONTIER_ROUTE_CACHE -DSC_FRONTIER_PACKED_BFS -DSC_FRONTIER_ROUTE_BIT_SPANS -DSC_FRONTIER_ROUTE_DETOUR -DSC_FRONTIER_ROUTE_SEPARATOR
FRONTIER_SIGHT_MASKS := build/frontier_sight_masks.h
# Code generation for the Frontier cartridges only (factions, skirmish and the
# pacing probe). Other builds keep the shared CFLAGS unchanged. Link-time
# optimization runs as one partition so static objects keep their names for
# the replay tools. GBA_IWRAM_NOINLINE stops ROM callers from inlining the
# IWRAM ARM functions of common/gba.c; GBA_WORD_MEMORY selects the word-loop
# memcpy and memcmp. See docs/audits/2026-12-09-frontier-global-levers.md.
FRONTIER_CODEGEN_FLAGS ?= -flto -flto-partition=one -DGBA_IWRAM_NOINLINE -DGBA_WORD_MEMORY
ORIGINAL_SKIRMISH_FLAGS := -DSC_FRONTIER_PHASE_SIGHT -Ibuild -DSC64_SKIRMISH -DSC_ORIGINAL_SKIRMISH -DSC_FRONTIER_WORLD_CLEAR -DSC_FRONTIER_TERRAIN_BANDS -DSC_FRONTIER_TOP_HUD_REUSE -DSC_FRONTIER_COMMAND_REUSE -DGBA_SCENE_CLIP -DSC_FRONTIER_TARGET_GRID -DSC_FRONTIER_STEERING -DSC_FRONTIER_PACKED_ACTORS -DSC_FRONTIER_FOG_SIGNAL -DSC64_PERSISTENT_COLLISION_BUCKETS $(FRONTIER_ROUTE_CACHE_FLAGS)
$(FRONTIER_SIGHT_MASKS): tools/frontier_sight_masks.py | build
	$(PYTHON) $< $@

# The Frontier link: common/gba.ld with libgcc's ARM division routines in
# IWRAM. Regions, the IWRAM guard and the stack reserve come from gba.ld.
FRONTIER_LD := build/frontier-gba.ld
FRONTIER_LDFLAGS = $(subst -Tcommon/gba.ld,-T$(FRONTIER_LD),$(LDFLAGS))
$(FRONTIER_LD): common/gba.ld tools/frontier_link_script.py | build
	$(PYTHON) tools/frontier_link_script.py common/gba.ld $@

.PHONY: original-skirmish test-original-skirmish
original-skirmish: build/Frontier-Skirmish-GBA.gba
	$(PYTHON) tools/verify_roms.py --frontier
build/frontier-skirmish.elf: $(COMMON) $(COMMON_HEADERS) $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.ld $(FRONTIER_LD) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CC) $(CFLAGS) $(FRONTIER_CODEGEN_FLAGS) $(OUTPOST_PRESENT_FLAGS) $(ORIGINAL_SKIRMISH_FLAGS) $(COMMON) $(STARCRAFT) $(FRONTIER_LDFLAGS) -Wl,-Map,build/frontier-skirmish.map -lgcc -o $@
	$(SIZE) $@
build/Frontier-Skirmish-GBA.gba: build/frontier-skirmish.elf tools/fix_rom.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/fix_rom.py $@ 'FRONTIER RTS' XFR1
build/test-original-skirmish-map: tests/original_skirmish_map.c starcraft/original_skirmish_map.h Makefile mk/frontier/Makefile | build
	$(CLANG) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
build/test-original-skirmish-game: tests/original_skirmish_game.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) $< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-original-skirmish: build/test-original-skirmish-map build/test-original-skirmish-game
	./build/test-original-skirmish-map
	./build/test-original-skirmish-game
test: test-original-skirmish

# Each cartridge has its own defaults and saves. All faction choices are shared.
define frontier_faction
.PHONY: frontier-$(1)
frontier-$(1): build/Frontier-$(2)-GBA.gba
	$(PYTHON) tools/verify_roms.py --frontier-$(1)
build/frontier-$(1).elf: $(COMMON) $(COMMON_HEADERS) $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.ld $(FRONTIER_LD) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CC) $(CFLAGS) $(FRONTIER_CODEGEN_FLAGS) $(OUTPOST_PRESENT_FLAGS) $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=$(3) $(COMMON) $(STARCRAFT) $(FRONTIER_LDFLAGS) -Wl,-Map,build/frontier-$(1).map -lgcc -o $$@
	$(SIZE) $$@
build/Frontier-$(2)-GBA.gba: build/frontier-$(1).elf tools/fix_rom.py
	$(OBJCOPY) -O binary $$< $$@
	$(PYTHON) tools/fix_rom.py $$@ '$(4)' $(5)
build/test-frontier-$(1): tests/frontier_factions_game.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=$(3) $$< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $$@
endef

$(eval $(call frontier_faction,foundry,Foundry,0,FR FOUNDRY,XFF1))
$(eval $(call frontier_faction,rovers,Rovers,1,FR ROVERS,XFR2))
$(eval $(call frontier_faction,bulwark,Bulwark,2,FR BULWARK,XFB1))

.PHONY: frontier-factions test-frontier-factions test-sc64-small-div
frontier-factions: frontier-foundry frontier-rovers frontier-bulwark

# Optional self-timing cartridge. The normal faction builds never use this data.
FRONTIER_PACING_TAPE := tests/frontier_battle_inputs/stone-gardens-bulwark-three-foundry-ffa.json
FRONTIER_PACING_SAVE ?=
FRONTIER_PACING_SAVE_ARG := $(if $(FRONTIER_PACING_SAVE),--resume-save "$(FRONTIER_PACING_SAVE)")
.PHONY: frontier-pacing-probe frontier-pacing-data
frontier-pacing-probe: build/Frontier-Pacing-Probe.gba
	$(PYTHON) tools/verify_roms.py --frontier-pacing-probe
frontier-pacing-data:
build/frontier-pacing-data.c: frontier-pacing-data tools/frontier_pacing_fixture.py tools/frontier_win_replay.py $(FRONTIER_PACING_TAPE) | build
	$(PYTHON) tools/frontier_pacing_fixture.py $(FRONTIER_PACING_TAPE) $(FRONTIER_PACING_SAVE_ARG) $@
build/frontier-pacing-probe.elf: build/frontier-pacing-data.c common/frontier_pacing_probe.c $(COMMON) $(COMMON_HEADERS) $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.ld $(FRONTIER_LD) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CC) $(CFLAGS) $(FRONTIER_CODEGEN_FLAGS) -DGBA_PRESENT_VBLANK_EPOCH $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=2 -DSC_FRONTIER_PACING_PROBE $(COMMON) $(STARCRAFT) common/frontier_pacing_probe.c build/frontier-pacing-data.c $(FRONTIER_LDFLAGS) -Wl,-Map,build/frontier-pacing-probe.map -lgcc -o $@
build/Frontier-Pacing-Probe.gba: build/frontier-pacing-probe.elf tools/fix_rom.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/fix_rom.py $@ 'FR PACE' XFPM

# Pacing gate over the dense benchmarks (emulated mGBA cycles, not a physical GBA).
# Skips with exit 0 when no profiling runner is found; see docs/DEVELOPMENT.md.
# Pass options with FRONTIER_PACE_ARGS, for example FRONTIER_PACE_ARGS=--quick.
FRONTIER_PACE_ARGS ?=
MGBA_PLAYTEST ?= $(HOME)/.local/share/starcraft-playtest
MGBA_SRC ?= $(MGBA_PLAYTEST)/mgba-0.10.5
MGBA_BUILD ?= $(MGBA_PLAYTEST)/mgba-build
.PHONY: frontier-pace frontier-pace-runner
frontier-pace:
	$(PYTHON) tools/frontier_pace_gate.py $(FRONTIER_PACE_ARGS)
# Local profiling runner; reads the mGBA 0.10.5 source and build tree, writes only build/.
frontier-pace-runner: build/sc64-headless-profile
build/sc64-headless-profile: tools/sc64_headless_replay.c | build
	@test -f "$(MGBA_BUILD)/libmgba.a" || { echo "no $(MGBA_BUILD)/libmgba.a; set MGBA_SRC and MGBA_BUILD to an mGBA 0.10.5 source and build tree" >&2; exit 1; }
	cc -std=gnu11 -O2 -DM_CORE_GBA -DUSE_DEBUGGERS -DBUILD_STATIC -DSC64_HEADLESS_PROFILE \
	  -I"$(MGBA_SRC)/include" -I"$(MGBA_BUILD)/include" $< "$(MGBA_BUILD)/libmgba.a" -lm -lpthread -o $@

build/test-frontier-campaign-save: tests/frontier_campaign_save.c common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile | build
	$(CLANG) -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -DGBA_HOST -DSC_FRONTIER_FACTION=0 $< -o $@

test-frontier-factions: build/test-frontier-foundry build/test-frontier-rovers build/test-frontier-bulwark build/test-frontier-campaign-save
	./build/test-frontier-campaign-save
	./build/test-frontier-foundry
	./build/test-frontier-rovers
	./build/test-frontier-bulwark
test: test-frontier-factions

.PHONY: test-frontier-terrain-spans
build/test-frontier-terrain-spans: tests/frontier_terrain_spans.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) $< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-frontier-terrain-spans: build/test-frontier-terrain-spans
	./build/test-frontier-terrain-spans
test: test-frontier-terrain-spans

.PHONY: test-frontier-route-cache
build/test-frontier-route-cache: tests/frontier_route_cache.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) $< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-frontier-route-cache: build/test-frontier-route-cache
	./build/test-frontier-route-cache
test: test-frontier-route-cache

# Frontier minimap center-sample and framebuffer differential oracle.
.PHONY: test-frontier-minimap
build/gba-frontier-minimap-test.o: common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile | build
	$(CLANG) -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -DGBA_HOST -DGBA_SCENE_CLIP -DSC_FRONTIER_FACTION=0 -Wno-unused-variable -Icommon -c $< -o $@
build/test-frontier-minimap: tests/frontier_minimap.c starcraft/frontier_minimap.h build/gba-frontier-minimap-test.o Makefile mk/frontier/Makefile | build
	$(CLANG) -std=c11 -O1 -g -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -DGBA_HOST -DGBA_SCENE_CLIP -DSC_FRONTIER_FACTION=0 -Icommon -Istarcraft $< build/gba-frontier-minimap-test.o -o $@
test-frontier-minimap: build/test-frontier-minimap
	./build/test-frontier-minimap
test: test-frontier-minimap


.PHONY: test-frontier-visibility-spans
build/test-frontier-visibility-spans: tests/frontier_visibility_spans.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) $< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-frontier-visibility-spans: build/test-frontier-visibility-spans
	./$<
test: test-frontier-visibility-spans

.PHONY: test-frontier-command-band
build/test-frontier-command-band: tests/frontier_command_fixture.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=0 $< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-frontier-command-band: build/test-frontier-command-band
	./build/test-frontier-command-band
test: test-frontier-command-band

.PHONY: test-frontier-target-grid test-frontier-ring
build/test-frontier-target-grid: tests/frontier_target_grid_fixture.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=0 $< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-frontier-target-grid: build/test-frontier-target-grid
	./build/test-frontier-target-grid
build/test-frontier-ring: tests/frontier_ring_fixture.c common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -DGBA_SCENE_CLIP -Icommon -DSC_ORIGINAL_SKIRMISH $< common/gba.c -o $@
test-frontier-ring: build/test-frontier-ring
	./build/test-frontier-ring
test: test-frontier-target-grid test-frontier-ring

.PHONY: test-frontier-steering
build/test-frontier-steering: tests/frontier_steering_fixture.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) $< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-frontier-steering: build/test-frontier-steering
	./$<
test: test-frontier-steering

.PHONY: test-frontier-packed-actors
build/test-frontier-packed-actors: tests/frontier_packed_actors.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -DGBA_SCENE_CLIP -Icommon $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=0 $< common/gba.c $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-frontier-packed-actors: build/test-frontier-packed-actors
	./$<
test: test-frontier-packed-actors

# Division-free helpers of the shared death-effect painter, checked exhaustively.
build/test-sc64-small-div: tests/sc64_small_div.c starcraft/sc64_small_div.h Makefile mk/frontier/Makefile | build
	$(CLANG) -std=c11 -O2 -Wall -Wextra -Werror $< -o $@
test-sc64-small-div: build/test-sc64-small-div
	./build/test-sc64-small-div
test: test-sc64-small-div
