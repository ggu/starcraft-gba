# SPDX-License-Identifier: GPL-3.0-or-later
# Independently authored battle maps and the deterministic standalone bot AI.
FRONTIER_ROUTE_CACHE_FLAGS ?= -DSC_FRONTIER_ROUTE_CACHE -DSC_FRONTIER_PACKED_BFS -DSC_FRONTIER_ROUTE_BIT_SPANS -DSC_FRONTIER_ROUTE_DETOUR -DSC_FRONTIER_ROUTE_SEPARATOR
FRONTIER_SIGHT_MASKS := build/frontier_sight_masks.h
ORIGINAL_SKIRMISH_FLAGS := -DSC_FRONTIER_PHASE_SIGHT -Ibuild -DSC64_SKIRMISH -DSC_ORIGINAL_SKIRMISH -DSC_FRONTIER_WORLD_CLEAR -DSC_FRONTIER_TERRAIN_BANDS -DSC_FRONTIER_TOP_HUD_REUSE -DSC_FRONTIER_COMMAND_REUSE -DGBA_SCENE_CLIP -DSC_FRONTIER_TARGET_GRID -DSC_FRONTIER_STEERING -DSC_FRONTIER_PACKED_ACTORS -DSC64_PERSISTENT_COLLISION_BUCKETS $(FRONTIER_ROUTE_CACHE_FLAGS)
$(FRONTIER_SIGHT_MASKS): tools/frontier_sight_masks.py | build
	$(PYTHON) $< $@

.PHONY: original-skirmish test-original-skirmish
original-skirmish: build/Frontier-Skirmish-GBA.gba
	$(PYTHON) tools/verify_roms.py --frontier
build/frontier-skirmish.elf: $(COMMON) $(COMMON_HEADERS) $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.ld Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CC) $(CFLAGS) $(OUTPOST_PRESENT_FLAGS) $(ORIGINAL_SKIRMISH_FLAGS) $(COMMON) $(STARCRAFT) $(LDFLAGS) -Wl,-Map,build/frontier-skirmish.map -lgcc -o $@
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
build/frontier-$(1).elf: $(COMMON) $(COMMON_HEADERS) $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.ld Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CC) $(CFLAGS) $(OUTPOST_PRESENT_FLAGS) $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=$(3) $(COMMON) $(STARCRAFT) $(LDFLAGS) -Wl,-Map,build/frontier-$(1).map -lgcc -o $$@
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

.PHONY: frontier-factions test-frontier-factions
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
build/frontier-pacing-probe.elf: build/frontier-pacing-data.c common/frontier_pacing_probe.c $(COMMON) $(COMMON_HEADERS) $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.ld Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CC) $(CFLAGS) -DGBA_PRESENT_VBLANK_EPOCH $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=2 -DSC_FRONTIER_PACING_PROBE $(COMMON) $(STARCRAFT) common/frontier_pacing_probe.c build/frontier-pacing-data.c $(LDFLAGS) -Wl,-Map,build/frontier-pacing-probe.map -lgcc -o $@
build/Frontier-Pacing-Probe.gba: build/frontier-pacing-probe.elf tools/fix_rom.py
	$(OBJCOPY) -O binary $< $@
	$(PYTHON) tools/fix_rom.py $@ 'FR PACE' XFPM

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

# Optional headless smoke: build Foundry, start a match from the title with
# buttons, issue orders and assert the win from guest state. It needs a runner
# built from tools/sc64_headless_replay.c and prints SKIP without one, so it
# is not part of `make test`. See docs/DEVELOPMENT.md.
MGBA_SRC ?=
MGBA_BUILD ?=
HEADLESS_RUNNER_LIBS ?= $(if $(filter Darwin,$(shell uname -s)),-framework CoreFoundation,-lm -lpthread)
FRONTIER_SMOKE_ARGS ?=
.PHONY: headless-runner frontier-smoke
headless-runner: | build
	@test -n "$(MGBA_SRC)" -a -n "$(MGBA_BUILD)" || { echo "set MGBA_SRC and MGBA_BUILD to the mGBA 0.10.5 source and its static USE_DEBUGGERS build" >&2; exit 2; }
	$(CLANG) -std=gnu11 -O2 -Wall -Wextra -DM_CORE_GBA -DUSE_DEBUGGERS -DBUILD_STATIC -I"$(MGBA_SRC)/include" -I"$(MGBA_BUILD)/include" tools/sc64_headless_replay.c "$(MGBA_BUILD)/libmgba.a" $(HEADLESS_RUNNER_LIBS) -o build/sc64-headless-replay
frontier-smoke:
	$(PYTHON) tools/frontier_smoke.py $(FRONTIER_SMOKE_ARGS)

# Full-population skirmish save resumed in a fresh process; see the fixture.
.PHONY: test-frontier-dense-save
build/test-frontier-dense-save: tests/frontier_dense_save.c $(STARCRAFT) $(wildcard starcraft/*.h) common/gba.c $(COMMON_HEADERS) Makefile mk/frontier/Makefile $(FRONTIER_SIGHT_MASKS) | build
	$(CLANG) -std=c11 -O1 -g -fsanitize=address,undefined -DGBA_HOST -Icommon $(ORIGINAL_SKIRMISH_FLAGS) -DSC_FRONTIER_FACTION=2 $< $(filter-out starcraft/game.c,$(STARCRAFT)) -o $@
test-frontier-dense-save: build/test-frontier-dense-save
	rm -rf build/frontier-dense-save && mkdir -p build/frontier-dense-save
	./build/test-frontier-dense-save write build/frontier-dense-save
	./build/test-frontier-dense-save resume build/frontier-dense-save
test: test-frontier-dense-save

# The same check on the Bulwark ARM ROM in the headless mGBA runner, with a
# fresh process for the load. Prints SKIP without the runner. Not part of test.
FRONTIER_HEADLESS_RUNNER ?= $(HOME)/.local/share/starcraft-playtest/sc64-headless-replay
.PHONY: check-frontier-dense-save-arm
check-frontier-dense-save-arm: frontier-bulwark
	rm -rf build/frontier-dense-save-arm
	$(PYTHON) tools/frontier_dense_save_replay.py --runner "$(FRONTIER_HEADLESS_RUNNER)" --output build/frontier-dense-save-arm
