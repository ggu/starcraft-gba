# Shared performance options of the race ROMs, and their optional checks.
# SPDX-License-Identifier: GPL-3.0-or-later

# Flip mode-4 pages from the VBlank interrupt so the next update overlaps the
# wait for VBlank. Drawing and simulation are unchanged; only the time at
# which a finished page appears moves. It takes effect in ROMs with the
# sampled-audio interrupt; host builds and other ROMs keep the polled gate.
SC64_PRESENT_FLAGS ?= -DGBA_ASYNC_PRESENT

# Pack the most frequently visible completed base buildings in each normal
# product. Clear the option to compare with the preceding sprite banks.
CANONICAL_TERRAN_BUILDING_WORDS ?= 1
SC64_TERRAN_WORD_BUILDINGS := command_center barracks supply_depot starport
ifneq ($(words $(filter 0 1,$(CANONICAL_TERRAN_BUILDING_WORDS))),1)
$(error CANONICAL_TERRAN_BUILDING_WORDS must be 0 or 1)
endif
ifneq ($(filter $(CANONICAL_TERRAN_BUILDING_WORDS),0 1),$(CANONICAL_TERRAN_BUILDING_WORDS))
$(error CANONICAL_TERRAN_BUILDING_WORDS must be 0 or 1)
endif
# Opt in to packed Protoss base structures on Terran, P10 and Showcase.
CANONICAL_PROTOSS_BASE_BUILDING_WORDS ?= 1
ifneq ($(words $(filter 0 1,$(CANONICAL_PROTOSS_BASE_BUILDING_WORDS))),1)
$(error CANONICAL_PROTOSS_BASE_BUILDING_WORDS must be 0 or 1)
endif
ifneq ($(filter $(CANONICAL_PROTOSS_BASE_BUILDING_WORDS),0 1),$(CANONICAL_PROTOSS_BASE_BUILDING_WORDS))
$(error CANONICAL_PROTOSS_BASE_BUILDING_WORDS must be 0 or 1)
endif
sc64_defines = $(filter -D$(1) -D$(1)=%,$(2))
sc64_can_pack_building_words = $(and $(call sc64_defines,SC64_UNIT_WORD_SPRITES,$(1)),$(if $(call sc64_defines,SC64_TILE_RENDERER,$(1)),,1))

# Size cached route fields to the active map, so the fixed route bank holds
# more of them on maps smaller than 128 by 128 (56 on the 64-by-64 custom
# maps instead of 14). Answers are unchanged; fewer fields are rebuilt.
# Empty this to compare a canonical ROM with the fixed 14-field layout.
CANONICAL_ROUTE_STRIDE_FLAGS ?= -DSC64_ROUTE_ACTIVE_STRIDE

# A structure change keeps the bytes of complete point fields. Each use is
# validated against the cells opened since the field was flooded, so every
# answer is the one a fresh flood gives, and cache residency is unchanged; only
# the re-flood cost goes away. Empty this to compare a canonical ROM that
# floods every field again after a grid change.
CANONICAL_ROUTE_KEEP_FLAGS ?= -DSC64_ROUTE_KEEP_FIELDS

# After a structure change, update only the walkability cells its footprint can
# have changed instead of rebuilding the whole grid (race maps only). The
# result is the grid a full rebuild gives. Empty this to compare a canonical
# ROM with the full rebuild; add -DSC64_PATH_GRID_VERIFY to a host build to
# compare every incremental update with a full rebuild.
CANONICAL_PATH_GRID_UPDATE_FLAGS ?= -DSC64_PATH_GRID_INCREMENTAL

# Snapshot Pylon power during defense passes. Campaign runtimes with Z/P
# target lists can also restrict target searches to nearby spatial cells.
CANONICAL_DEFENSE_CUSTOM_CELLS ?= 1
CANONICAL_ZP_DEFENSE_OWNER_MASK ?= 1
# Partition dense Pylon rosters; set to 0 for paired baseline builds.
CANONICAL_DEFENSE_PYLON_BUCKETS ?= 1
ifneq ($(CANONICAL_DEFENSE_CUSTOM_CELLS),0)
ifneq ($(CANONICAL_DEFENSE_CUSTOM_CELLS),1)
$(error CANONICAL_DEFENSE_CUSTOM_CELLS must be 0 or 1)
endif
endif
ifneq ($(CANONICAL_ZP_DEFENSE_OWNER_MASK),0)
ifneq ($(CANONICAL_ZP_DEFENSE_OWNER_MASK),1)
$(error CANONICAL_ZP_DEFENSE_OWNER_MASK must be 0 or 1)
endif
endif
ifneq ($(CANONICAL_DEFENSE_PYLON_BUCKETS),0)
ifneq ($(CANONICAL_DEFENSE_PYLON_BUCKETS),1)
$(error CANONICAL_DEFENSE_PYLON_BUCKETS must be 0 or 1)
endif
endif
DEFENSE_SPATIAL_FLAGS = -DSC64_DEFENSE_SPATIAL_PROBE -DSC64_DEFENSE_PYLON_ROSTER
DEFENSE_CUSTOM_CELL_FLAGS = $(DEFENSE_SPATIAL_FLAGS) -DSC64_DEFENSE_CUSTOM_CELLS_PROBE
CANONICAL_DEFENSE_FLAGS = $(DEFENSE_SPATIAL_FLAGS) \
	$(if $(filter 1,$(CANONICAL_DEFENSE_CUSTOM_CELLS)),-DSC64_DEFENSE_CUSTOM_CELLS_PROBE) \
	$(if $(filter 1,$(CANONICAL_ZP_DEFENSE_OWNER_MASK)),-DSC64_DEFENSE_ZP_OWNER_MASK_PROBE) \
	$(if $(filter 1,$(CANONICAL_DEFENSE_PYLON_BUCKETS)),-DSC64_DEFENSE_PYLON_BUCKET_PROBE)

# Exact target-index rebuild and list insertion for the four shipped imported ROMs.
# Set to 0 for a baseline comparison with the same imported inputs.
CANONICAL_TARGET_INDEX ?= 1
ifneq ($(CANONICAL_TARGET_INDEX),0)
ifneq ($(CANONICAL_TARGET_INDEX),1)
$(error CANONICAL_TARGET_INDEX must be 0 or 1)
endif
endif
CANONICAL_TARGET_INDEX_FLAGS = $(if $(filter 1,$(CANONICAL_TARGET_INDEX)),\
	-DSC64_TARGET_BULK_REBUILD_PROBE -DSC64_TARGET_FAST_LINK_PROBE -DSC64_TARGET_BATCH_DIRTY_PROBE)
# Skip inactive cloak policies and exact redundant target checks.
CANONICAL_TARGET_POLICY ?= 1
ifneq ($(CANONICAL_TARGET_POLICY),0)
ifneq ($(CANONICAL_TARGET_POLICY),1)
$(error CANONICAL_TARGET_POLICY must be 0 or 1)
endif
endif
# Use the armed-type facts where the generated combat table is available.
CANONICAL_ARMED_TYPE_TABLE ?= 1
ifneq ($(CANONICAL_ARMED_TYPE_TABLE),0)
ifneq ($(CANONICAL_ARMED_TYPE_TABLE),1)
$(error CANONICAL_ARMED_TYPE_TABLE must be 0 or 1)
endif
endif
CANONICAL_TARGET_POLICY_FLAGS = $(if $(filter 1,$(CANONICAL_TARGET_POLICY)),-DSC64_TARGET_POLICY_PROBE) \
	$(if $(filter 1,$(CANONICAL_ARMED_TYPE_TABLE)),-DSC64_Z7_ARMED_TABLE_PROBE)

# Use the proven early collision bound in speed-optimized ROM kernels.
# Set to 0 for matched comparisons on the same prepared inputs.
CANONICAL_CONTACT_ROM_AXIS ?= 1
ifneq ($(CANONICAL_CONTACT_ROM_AXIS),0)
ifneq ($(CANONICAL_CONTACT_ROM_AXIS),1)
$(error CANONICAL_CONTACT_ROM_AXIS must be 0 or 1)
endif
endif
CANONICAL_CONTACT_ROM_AXIS_FLAGS = $(if $(filter 1,$(CANONICAL_CONTACT_ROM_AXIS)),-DSC64_CONTACT_EARLY_AXIS_ROM_PROBE)
# New Z10 campaign journal for bursts beyond the legacy eight rows.
CANONICAL_Z10_PADDED_IMPACTS ?= 1
ifneq ($(CANONICAL_Z10_PADDED_IMPACTS),0)
ifneq ($(CANONICAL_Z10_PADDED_IMPACTS),1)
$(error CANONICAL_Z10_PADDED_IMPACTS must be 0 or 1)
endif
endif
# Expanded typed journals use the same full queue as the combat engine.
CANONICAL_P10_PADDED_IMPACTS ?= 1
ifneq ($(CANONICAL_P10_PADDED_IMPACTS),0)
ifneq ($(CANONICAL_P10_PADDED_IMPACTS),1)
$(error CANONICAL_P10_PADDED_IMPACTS must be 0 or 1)
endif
endif
P10_PADDED_IMPACT_FLAGS = $(if $(filter 1,$(CANONICAL_P10_PADDED_IMPACTS)),-DSC64_P10_PADDED_IMPACT_SAVE)
CANONICAL_TARGET_SETTINGS = $(CANONICAL_TARGET_INDEX):$(CANONICAL_TARGET_POLICY):$(CANONICAL_DEFENSE_CUSTOM_CELLS):$(CANONICAL_ZP_DEFENSE_OWNER_MASK):$(CANONICAL_ARMED_TYPE_TABLE):$(CANONICAL_CONTACT_ROM_AXIS):$(CANONICAL_DEFENSE_PYLON_BUCKETS):batch-dirty$(if $(filter 1,$(CANONICAL_Z10_PADDED_IMPACTS)),:z10-padded-impacts)$(if $(filter 1,$(CANONICAL_P10_PADDED_IMPACTS)),:p10-padded-impacts)
CANONICAL_TARGET_INDEX_CONFIG := $(if $(shell test -f build/canonical-target-index-config && printf '%s\n' '$(CANONICAL_TARGET_SETTINGS)' | cmp -s - build/canonical-target-index-config && printf matched),,force-canonical-target-index-rebuild)
.PHONY: force-canonical-target-index-config force-canonical-target-index-rebuild
force-canonical-target-index-config:
force-canonical-target-index-rebuild:
build/canonical-target-index-config: force-canonical-target-index-config | build
	@printf '%s\n' '$(CANONICAL_TARGET_SETTINGS)' > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@
build/starcraft-terran.elf build/starcraft-zerg-z10.elf build/starcraft-protoss-p10.elf build/starcraft-showcase.elf: build/canonical-target-index-config $(CANONICAL_TARGET_INDEX_CONFIG)
build/test-sc64-z5-cloak-runtime build/test-sc64-z6-cloak-game build/test-sc64-z8-game build/test-sc64-p10-p9-normal-home: build/canonical-target-index-config $(CANONICAL_TARGET_INDEX_CONFIG)

# Reconcile the existing collision buckets on all four normal products.
CANONICAL_GAME_ELFS := build/starcraft-terran.elf build/starcraft-zerg-z10.elf build/starcraft-protoss-p10.elf build/starcraft-showcase.elf
$(CANONICAL_GAME_ELFS): CFLAGS += -DSC64_PERSISTENT_COLLISION_BUCKETS $(CANONICAL_CONTACT_ROM_AXIS_FLAGS)
$(CANONICAL_GAME_ELFS): mk/combat-perf/Makefile

.PHONY: test-sc64-custom-defense-cells
test-sc64-custom-defense-cells: build/test-sc64-custom-defense-p10 build/test-sc64-custom-defense-terran
	./build/test-sc64-custom-defense-p10
	./build/test-sc64-custom-defense-terran

# Optional differential of the per-profile tick cache, the 32-bit flight and
# position paths against retained earlier code, over every prepared profile.
.PHONY: test-sc64-weapon-source-ticks-bank
test-sc64-weapon-source-ticks-bank: | build
	@if test ! -f "$(WEAPON_SOURCE_HEADER)"; then \
		echo "SKIP: prepared weapon source bank not present at $(WEAPON_SOURCE_HEADER)"; \
	else \
		$(CLANG) -std=c11 -O2 -g -fsanitize=address,undefined -Wall -Wextra -Werror -Wno-unused-function -I"$(WEAPON_SOURCE_DIR)" -Istarcraft tests/sc64_weapon_source_ticks_bank.c -o build/test-sc64-weapon-source-ticks-bank && \
		./build/test-sc64-weapon-source-ticks-bank; \
	fi

# Randomized differential test of the physical field bank. The reference build
# is the fixed layout (no ACTIVE_STRIDE, no KEEP_FIELDS); the candidates must
# give the same answers and leave the same logical cache residency after every
# query while flooding less. Variant A is the canonical configuration (packed
# grid, monotone probe), with and without survival across grid changes;
# variant B uses a byte grid, decay ages and no probe.
ROUTE_KEEP_TEST_BASE = -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-variable -fsanitize=address,undefined -I.
ROUTE_KEEP_TEST_A = -DSC64_ROUTE_PACK3 -DSC64_LARGE_MAPS -DSC64_ZP_CAMPAIGN_STORAGE -DSC64_ROUTE_VISIT_GRID -DSC64_ROUTE_WORD_CLEAR -DSC64_ROUTE_FLOOD_SPLIT -DSC64_ROUTE_NEW_CELL -DSC64_ROUTE_MONOTONE_PROBE -DSC64_IMPORTED_MISSION -DSC64_REACHABLE_FORMATION -DTEST_PACKED_GRID -DSC64_ROUTE_GRID_CELLS_PER_BYTE=8
ROUTE_KEEP_TEST_B = -DSC64_ROUTE_PACK3 -DSC64_LARGE_MAPS -DSC64_ROUTE_FLOOD_SPLIT -DSC64_ROUTE_DECAY_FREQ -DSC64_IMPORTED_MISSION -DSC64_REACHABLE_FORMATION
ROUTE_KEEP_TEST_DEPS = tests/sc64_route_keep_fields.c starcraft/sc64_routes.h starcraft/sc64_depot_goal.h starcraft/sc64_route_monotone_probe.h starcraft/sc64_map_math.h Makefile mk/combat-perf/Makefile
build/test-sc64-route-keep-fields-a-ref: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_KEEP_TEST_BASE) $(ROUTE_KEEP_TEST_A) $< -o $@
build/test-sc64-route-keep-fields-a-stride: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_KEEP_TEST_BASE) $(ROUTE_KEEP_TEST_A) -DSC64_ROUTE_ACTIVE_STRIDE $< -o $@
build/test-sc64-route-keep-fields-a: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_KEEP_TEST_BASE) $(ROUTE_KEEP_TEST_A) -DSC64_ROUTE_ACTIVE_STRIDE -DSC64_ROUTE_KEEP_FIELDS $< -o $@
build/test-sc64-route-keep-fields-b-ref: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_KEEP_TEST_BASE) $(ROUTE_KEEP_TEST_B) $< -o $@
build/test-sc64-route-keep-fields-b: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_KEEP_TEST_BASE) $(ROUTE_KEEP_TEST_B) -DSC64_ROUTE_ACTIVE_STRIDE -DSC64_ROUTE_KEEP_FIELDS $< -o $@
.PHONY: test-sc64-route-keep-fields
test-sc64-route-keep-fields: build/test-sc64-route-keep-fields-a-ref build/test-sc64-route-keep-fields-a-stride build/test-sc64-route-keep-fields-a build/test-sc64-route-keep-fields-b-ref build/test-sc64-route-keep-fields-b
	./build/test-sc64-route-keep-fields-a-ref --emit build/route-keep-a.ref
	./build/test-sc64-route-keep-fields-a-stride --compare build/route-keep-a.ref
	./build/test-sc64-route-keep-fields-a --compare build/route-keep-a.ref
	./build/test-sc64-route-keep-fields-b-ref --emit build/route-keep-b.ref
	./build/test-sc64-route-keep-fields-b --compare build/route-keep-b.ref
test-starcraft: test-sc64-route-keep-fields

# The probe is opt-in for normal ROMs. Exercise it against the same captured
# route answers and cache residency, including maps where it must fall back.
.PHONY: test-sc64-route-dense-flood
build/test-sc64-route-dense-flood: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_KEEP_TEST_BASE) $(ROUTE_KEEP_TEST_A) -DSC64_ROUTE_ACTIVE_STRIDE -DSC64_ROUTE_KEEP_FIELDS -DSC64_ROUTE_DENSE_FLOOD_PROBE $< -o $@
test-sc64-route-dense-flood: build/test-sc64-route-keep-fields-a-ref build/test-sc64-route-dense-flood
	./build/test-sc64-route-keep-fields-a-ref --emit build/route-dense-a.ref
	./build/test-sc64-route-dense-flood --compare build/route-dense-a.ref

ROUTE_LINEAR_TEST_FLAGS = $(ROUTE_KEEP_TEST_BASE) $(ROUTE_KEEP_TEST_A) -DTEST_LINEAR_FLOOD
ROUTE_LINEAR_BASE_FLAGS = -DSC64_ROUTE_ACTIVE_STRIDE -DSC64_ROUTE_KEEP_FIELDS -DSC64_ROUTE_DENSE_FLOOD_PROBE
ROUTE_LINEAR_CANDIDATE_FLAGS = $(ROUTE_LINEAR_BASE_FLAGS) -DSC64_ROUTE_LINEAR_FLOOD_PROBE
build/test-sc64-route-linear-ref: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_BASE_FLAGS) $< -o $@
build/test-sc64-route-linear: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_CANDIDATE_FLAGS) $< -o $@
build/test-sc64-route-linear-overflow: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_CANDIDATE_FLAGS) -DSC64_ROUTE_LINEAR_QUEUE_CAP=32 -DTEST_LINEAR_OVERFLOW $< -o $@
.PHONY: test-sc64-route-linear
test-sc64-route-linear: build/test-sc64-route-linear-ref build/test-sc64-route-linear build/test-sc64-route-linear-overflow
	./build/test-sc64-route-linear-ref --emit build/route-linear-base.ref
	./build/test-sc64-route-linear --emit build/route-linear-probe.ref
	./build/test-sc64-route-linear-overflow --emit build/route-linear-overflow.ref
	cmp build/route-linear-base.ref build/route-linear-probe.ref
	cmp build/route-linear-base.ref build/route-linear-overflow.ref
	cmp build/route-linear-base.ref.state build/route-linear-probe.ref.state
	cmp build/route-linear-base.ref.state build/route-linear-overflow.ref.state

build/test-sc64-route-linear-empty-goal: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_CANDIDATE_FLAGS) -DSC64_ROUTE_LINEAR_EMPTY_GOAL_PROBE $< -o $@
.PHONY: test-sc64-route-linear-empty-goal
test-sc64-route-linear-empty-goal: build/test-sc64-route-linear-ref build/test-sc64-route-linear-empty-goal
	./build/test-sc64-route-linear-ref --emit build/route-linear-empty-goal.ref
	./build/test-sc64-route-linear-empty-goal --emit build/route-linear-empty-goal.probe
	cmp build/route-linear-empty-goal.ref build/route-linear-empty-goal.probe
	cmp build/route-linear-empty-goal.ref.state build/route-linear-empty-goal.probe.state

# Compare the same route and residency receipts with and without pointer FIFO
# access, including the forced small queue that exercises fallback.
ROUTE_LINEAR_POINTER_FLAGS = $(ROUTE_LINEAR_CANDIDATE_FLAGS) -DSC64_ROUTE_LINEAR_POINTER_FIFO_PROBE
build/test-sc64-route-linear-pointer: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_POINTER_FLAGS) $< -o $@
build/test-sc64-route-linear-pointer-overflow: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_POINTER_FLAGS) -DSC64_ROUTE_LINEAR_QUEUE_CAP=32 -DTEST_LINEAR_OVERFLOW $< -o $@
.PHONY: test-sc64-route-linear-pointer
test-sc64-route-linear-pointer: build/test-sc64-route-linear build/test-sc64-route-linear-pointer build/test-sc64-route-linear-overflow build/test-sc64-route-linear-pointer-overflow
	./build/test-sc64-route-linear --emit build/route-linear-pointer-stock.ref
	./build/test-sc64-route-linear-pointer --emit build/route-linear-pointer-probe.ref
	./build/test-sc64-route-linear-overflow --emit build/route-linear-pointer-overflow-stock.ref
	./build/test-sc64-route-linear-pointer-overflow --emit build/route-linear-pointer-overflow-probe.ref
	cmp build/route-linear-pointer-stock.ref build/route-linear-pointer-probe.ref
	cmp build/route-linear-pointer-stock.ref.state build/route-linear-pointer-probe.ref.state
	cmp build/route-linear-pointer-overflow-stock.ref build/route-linear-pointer-overflow-probe.ref
	cmp build/route-linear-pointer-overflow-stock.ref.state build/route-linear-pointer-overflow-probe.ref.state

ROUTE_IWRAM_FIFO_FLAGS = $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_POINTER_FLAGS) -DSC64_ROUTE_LINEAR_WORD_PACK_PROBE
build/test-sc64-route-iwram-base: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_IWRAM_FIFO_FLAGS) $< -o $@
build/test-sc64-route-iwram-fifo: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_IWRAM_FIFO_FLAGS) -DSC64_ROUTE_IWRAM_FIFO_PROBE $< -o $@
build/test-sc64-route-iwram-spill: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_IWRAM_FIFO_FLAGS) -DSC64_ROUTE_IWRAM_FIFO_PROBE -DSC64_ROUTE_IWRAM_FIFO_CAP=16 $< -o $@
.PHONY: test-sc64-route-iwram-fifo
test-sc64-route-iwram-fifo: build/test-sc64-route-iwram-base build/test-sc64-route-iwram-fifo build/test-sc64-route-iwram-spill build/test-sc64-facility-wide-iwram
	./build/test-sc64-route-iwram-base --emit build/route-iwram-base.ref
	./build/test-sc64-route-iwram-fifo --emit build/route-iwram-fifo.ref
	./build/test-sc64-route-iwram-spill --emit build/route-iwram-spill.ref
	cmp build/route-iwram-base.ref build/route-iwram-fifo.ref
	cmp build/route-iwram-base.ref build/route-iwram-spill.ref
	cmp build/route-iwram-base.ref.state build/route-iwram-fifo.ref.state
	cmp build/route-iwram-base.ref.state build/route-iwram-spill.ref.state
	./build/test-sc64-facility-wide-iwram

build/test-sc64-route-point-pointer: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_POINTER_FLAGS) -DSC64_ROUTE_POINT_POINTER_PROBE $< -o $@
build/test-sc64-route-point-pointer-range: tests/sc64_range_copy_alignment.c $(filter-out tests/sc64_route_keep_fields.c,$(ROUTE_KEEP_TEST_DEPS)) starcraft/sc64_range_work.h | build
	$(CLANG) $(filter-out -DTEST_PACKED_GRID -DSC64_ROUTE_GRID_CELLS_PER_BYTE=8 -DTEST_LINEAR_FLOOD -DSC64_ROUTE_DENSE_FLOOD_PROBE,$(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_BASE_FLAGS)) -DSC64_RANGE_WORK -DSC64_DIRECT_FIRING_POINTS -DSC64_ROUTE_POINT_POINTER_PROBE $< -o $@
.PHONY: test-sc64-route-point-pointer
test-sc64-route-point-pointer: build/test-sc64-route-point-pointer build/test-sc64-route-point-pointer-range
	./$< --point-pointer-only
	./build/test-sc64-route-point-pointer-range

ROUTE_POINT_TAIL_FLAGS = $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_POINTER_FLAGS) -DTEST_POINT_TAIL_DONOR_FREE
ROUTE_POINT_TAIL_CANDIDATE = -DSC64_ROUTE_POINT_POINTER_PROBE -DSC64_ROUTE_POINT_TAIL_PROBE
build/test-sc64-route-point-tail-baseline: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_POINT_TAIL_FLAGS) $< -o $@
build/test-sc64-route-point-tail: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_POINT_TAIL_FLAGS) $(ROUTE_POINT_TAIL_CANDIDATE) $< -o $@
build/test-sc64-route-point-tail-overflow: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_POINT_TAIL_FLAGS) $(ROUTE_POINT_TAIL_CANDIDATE) -DSC64_ROUTE_LINEAR_QUEUE_CAP=32 -DTEST_LINEAR_OVERFLOW $< -o $@
build/test-sc64-route-point-tail-range: tests/sc64_range_copy_alignment.c $(filter-out tests/sc64_route_keep_fields.c,$(ROUTE_KEEP_TEST_DEPS)) starcraft/sc64_range_work.h | build
	$(CLANG) $(ROUTE_POINT_TAIL_FLAGS) $(ROUTE_POINT_TAIL_CANDIDATE) -DSC64_RANGE_WORK -DSC64_DIRECT_FIRING_POINTS $< -o $@
.PHONY: test-sc64-route-point-tail
test-sc64-route-point-tail: build/test-sc64-route-point-tail build/test-sc64-route-point-tail-baseline build/test-sc64-route-point-tail-overflow build/test-sc64-route-point-tail-range
	./$< --point-pointer-only
	./build/test-sc64-route-point-tail-overflow --point-pointer-only
	./build/test-sc64-route-point-tail-range
	./build/test-sc64-route-point-tail-baseline --emit build/route-point-tail-base.ref
	./$< --emit build/route-point-tail-candidate.ref
	cmp build/route-point-tail-base.ref.state build/route-point-tail-candidate.ref.state

ROUTE_POINT_PREFIX_TEST_FLAGS = $(ROUTE_POINT_TAIL_FLAGS) $(ROUTE_POINT_TAIL_CANDIDATE) -DSC64_ROUTE_POINT_PREFIX_PROBE -DSC64_ROUTE_POINT_COMPONENT_PROBE -DSC64_ROUTE_POINT_NEAR_COMPONENT_PROBE -DSC64_ROUTE_POINT_NEAR_DISTANCE_PROBE -DSC64_ROUTE_LINEAR_EMPTY_GOAL_PROBE
build/test-sc64-route-point-prefix: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h | build
	$(CLANG) $(ROUTE_POINT_PREFIX_TEST_FLAGS) $< -o $@
build/test-sc64-route-point-prefix-compaction: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h | build
	$(CLANG) $(ROUTE_POINT_PREFIX_TEST_FLAGS) -DSC64_ROUTE_POINT_SECOND_EXACT_HIT $< -o $@
build/test-sc64-route-point-prefix-range: tests/sc64_range_copy_alignment.c $(filter-out tests/sc64_route_keep_fields.c,$(ROUTE_KEEP_TEST_DEPS)) starcraft/sc64_range_work.h starcraft/sc64_route_point_prefix_probe.h | build
	$(CLANG) $(ROUTE_POINT_PREFIX_TEST_FLAGS) -DSC64_RANGE_WORK -DSC64_DIRECT_FIRING_POINTS $< -o $@
.PHONY: test-sc64-route-point-prefix
test-sc64-route-point-prefix: build/test-sc64-route-point-prefix build/test-sc64-route-point-prefix-compaction build/test-sc64-route-point-prefix-range build/test-sc64-route-point-tail-baseline
	./$< --point-prefix-only
	./build/test-sc64-route-point-prefix-compaction --point-prefix-compaction-only
	./$< --point-component-only
	./$< --point-near-distance-only
	./build/test-sc64-route-point-prefix-range
	./build/test-sc64-route-point-tail-baseline --emit build/route-point-prefix-reference.ref
	./$< --emit build/route-point-prefix-candidate.ref
	cmp build/route-point-prefix-reference.ref.state build/route-point-prefix-candidate.ref.state

build/test-sc64-route-point-certificate: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h | build
	$(CLANG) $(ROUTE_POINT_PREFIX_TEST_FLAGS) -DSC64_ROUTE_POINT_SECOND_EXACT_HIT -DSC64_ROUTE_POINT_COLD_CERTIFICATE $< -o $@
build/test-sc64-route-point-certificate-range: tests/sc64_range_copy_alignment.c $(filter-out tests/sc64_route_keep_fields.c,$(ROUTE_KEEP_TEST_DEPS)) starcraft/sc64_range_work.h starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h | build
	$(CLANG) $(ROUTE_POINT_PREFIX_TEST_FLAGS) -DSC64_ROUTE_POINT_SECOND_EXACT_HIT -DSC64_ROUTE_POINT_COLD_CERTIFICATE -DSC64_RANGE_WORK -DSC64_DIRECT_FIRING_POINTS $< -o $@
.PHONY: test-sc64-route-point-certificate
test-sc64-route-point-certificate: build/test-sc64-route-point-certificate build/test-sc64-route-point-certificate-range build/test-sc64-route-point-tail-baseline
	./$< --point-certificate-only
	./build/test-sc64-route-point-certificate-range
	./build/test-sc64-route-point-tail-baseline --emit build/route-point-certificate-reference.ref
	./$< --emit build/route-point-certificate-candidate.ref
	cmp build/route-point-certificate-reference.ref.state build/route-point-certificate-candidate.ref.state

ROUTE_POINT_FAR_TEST_FLAGS = $(ROUTE_POINT_PREFIX_TEST_FLAGS) -DSC64_ROUTE_POINT_SECOND_EXACT_HIT -DSC64_ROUTE_POINT_COLD_CERTIFICATE -DSC64_RANGE_WORK -DSC64_DIRECT_FIRING_POINTS -DSC64_ROUTE_POINT_FAR_READ
ROUTE_POINT_FAR_TEST_DEPS = tests/sc64_range_copy_alignment.c $(filter-out tests/sc64_route_keep_fields.c,$(ROUTE_KEEP_TEST_DEPS)) starcraft/sc64_range_work.h starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h starcraft/sc64_route_point_far_read.h
build/test-sc64-route-point-far-read: $(ROUTE_POINT_FAR_TEST_DEPS) | build
	$(CLANG) $(ROUTE_POINT_FAR_TEST_FLAGS) $< -o $@
build/test-sc64-route-point-far-read-without-monotone-movement: $(ROUTE_POINT_FAR_TEST_DEPS) | build
	$(CLANG) $(filter-out -DSC64_ROUTE_MONOTONE_PROBE,$(ROUTE_POINT_FAR_TEST_FLAGS)) -DSC64_TEST_FAR_READ_WITHOUT_MONOTONE_MOVEMENT $< -o $@
.PHONY: test-sc64-route-point-far-read
test-sc64-route-point-far-read: build/test-sc64-route-point-far-read build/test-sc64-route-point-far-read-without-monotone-movement
	./$<
	./build/test-sc64-route-point-far-read-without-monotone-movement

ROUTE_POINT_RESERVE_FLAGS = $(filter-out -DSC64_ROUTE_MONOTONE_PROBE,$(ROUTE_POINT_PREFIX_TEST_FLAGS)) \
	-DSC64_ROUTE_POINT_SECOND_EXACT_HIT -DSC64_ROUTE_POINT_COLD_CERTIFICATE \
	-DSC64_ROUTE_LINEAR_WORD_PACK_PROBE -DSC64_ROUTE_LINEAR_SPARSE_PACK_PROBE \
	-DSC64_ROUTE_POINT_PREFIX_SPARSE_PACK_PROBE -DSC64_ROUTE_POINT_NEAR_DEMAND_PROBE \
	-DSC64_ROUTE_POINT_NEAR_RESERVE_PROBE
build/test-sc64-route-point-reserve: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h | build
	$(CLANG) $(ROUTE_POINT_RESERVE_FLAGS) $< -o $@
.PHONY: test-sc64-route-point-reserve
test-sc64-route-point-reserve: build/test-sc64-route-point-reserve
	./$< --point-near-distance-only
	./$< --point-certificate-only
	./$< --point-near-demand-only
	./$< --sparse-linear-only

build/test-sc64-route-point-cold-component-bypass: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h | build
	$(CLANG) $(ROUTE_POINT_RESERVE_FLAGS) -DSC64_ROUTE_POINT_COLD_COMPONENT_BYPASS $< -o $@
.PHONY: test-sc64-route-point-cold-component-bypass
test-sc64-route-point-cold-component-bypass: build/test-sc64-route-point-cold-component-bypass
	./$< --point-component-only

build/test-sc64-route-small-component: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h | build
	$(CLANG) $(ROUTE_POINT_RESERVE_FLAGS) -DSC64_ROUTE_POINT_COLD_COMPONENT_BYPASS -DSC64_ROUTE_SMALL_COMPONENT_PROBE $< -o $@
.PHONY: test-sc64-route-small-component
test-sc64-route-small-component: build/test-sc64-route-small-component
	./$< --small-component-only

build/test-sc64-route-small-component-resume: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h | build
	$(CLANG) $(ROUTE_POINT_RESERVE_FLAGS) -DSC64_ROUTE_POINT_COLD_COMPONENT_BYPASS -DSC64_ROUTE_SMALL_COMPONENT_PROBE -DSC64_ROUTE_SMALL_COMPONENT_RESUME_PROBE $< -o $@
.PHONY: test-sc64-route-small-component-resume
test-sc64-route-small-component-resume: build/test-sc64-route-small-component-resume
	./$< --small-component-only

build/test-sc64-route-point-warm-blocked-gap: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h | build
	$(CLANG) $(ROUTE_POINT_RESERVE_FLAGS) -DSC64_ROUTE_POINT_WARM_BLOCKED_GAP_PROBE $< -o $@
.PHONY: test-sc64-route-point-warm-blocked-gap
test-sc64-route-point-warm-blocked-gap: build/test-sc64-route-point-warm-blocked-gap
	./$< --point-certificate-only

ROUTE_POINT_COMPOSED_TEST_FLAGS = $(ROUTE_POINT_RESERVE_FLAGS) $(POINT_PREFIX_COMPOSED_FLAGS)
build/test-sc64-wide-point-memo: tests/sc64_wide_point_memo.c $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_wide_memo.h starcraft/sc64_route_portal_local.h | build
	$(CLANG) $(ROUTE_POINT_COMPOSED_TEST_FLAGS) -DSC64_WIDE_POINT_MEMO_PROBE $< -o $@
.PHONY: test-sc64-wide-point-memo
test-sc64-wide-point-memo: build/test-sc64-wide-point-memo
	./$<

.PHONY: bench-sc64-wide-point-memo
bench-sc64-wide-point-memo: build/test-sc64-wide-point-memo
	./$< --bench

build/test-sc64-route-composed: $(ROUTE_KEEP_TEST_DEPS) starcraft/sc64_route_point_prefix_probe.h starcraft/sc64_route_point_certificate.h | build
	$(CLANG) $(ROUTE_POINT_COMPOSED_TEST_FLAGS) $< -o $@
build/test-sc64-route-composed-far-read: $(ROUTE_POINT_FAR_TEST_DEPS) mk/combat-perf/Makefile | build
	$(CLANG) $(ROUTE_POINT_COMPOSED_TEST_FLAGS) -DSC64_RANGE_WORK -DSC64_DIRECT_FIRING_POINTS -DSC64_ROUTE_POINT_FAR_READ -DSC64_TEST_FAR_READ_WITHOUT_MONOTONE_MOVEMENT $< -o $@
.PHONY: test-sc64-route-composed
test-sc64-route-composed: build/test-sc64-route-composed build/test-sc64-route-composed-far-read
	./$< --point-prefix-compaction-only
	./$< --point-component-only
	./$< --point-certificate-only
	./$< --point-near-distance-only
	./$< --point-near-demand-only
	./$< --sparse-linear-only
	./$< --small-component-only
	./build/test-sc64-route-composed-far-read

build/test-sc64-route-linear-word-pack: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_CANDIDATE_FLAGS) -DSC64_ROUTE_LINEAR_WORD_PACK_PROBE $< -o $@
build/test-sc64-route-linear-word-pack-overflow: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_TEST_FLAGS) $(ROUTE_LINEAR_CANDIDATE_FLAGS) -DSC64_ROUTE_LINEAR_WORD_PACK_PROBE -DSC64_ROUTE_LINEAR_QUEUE_CAP=32 -DTEST_LINEAR_OVERFLOW $< -o $@
.PHONY: test-sc64-route-linear-word-pack
test-sc64-route-linear-word-pack: build/test-sc64-route-linear-ref build/test-sc64-route-linear-word-pack build/test-sc64-route-linear-word-pack-overflow build/test-sc64-facility-word-pack build/test-sc64-facility-word-pack-overflow
	./build/test-sc64-facility-word-pack
	./build/test-sc64-facility-word-pack-overflow
	./build/test-sc64-route-linear-ref --emit build/route-linear-word-ref
	./build/test-sc64-route-linear-word-pack --emit build/route-linear-word-candidate
	./build/test-sc64-route-linear-word-pack-overflow --emit build/route-linear-word-overflow
	cmp build/route-linear-word-ref build/route-linear-word-candidate
	cmp build/route-linear-word-ref build/route-linear-word-overflow
	cmp build/route-linear-word-ref.state build/route-linear-word-candidate.state
	cmp build/route-linear-word-ref.state build/route-linear-word-overflow.state

ROUTE_LINEAR_SPARSE_FLAGS = $(ROUTE_POINT_TAIL_FLAGS) $(ROUTE_POINT_TAIL_CANDIDATE) -DSC64_ROUTE_LINEAR_WORD_PACK_PROBE
build/test-sc64-route-linear-sparse-ref: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_SPARSE_FLAGS) $< -o $@
build/test-sc64-route-linear-sparse: $(ROUTE_KEEP_TEST_DEPS) | build
	$(CLANG) $(ROUTE_LINEAR_SPARSE_FLAGS) -DSC64_ROUTE_LINEAR_SPARSE_PACK_PROBE $< -o $@
.PHONY: test-sc64-route-linear-sparse
test-sc64-route-linear-sparse: build/test-sc64-route-linear-sparse-ref build/test-sc64-route-linear-sparse
	./build/test-sc64-route-linear-sparse --sparse-linear-only
	./build/test-sc64-route-linear-sparse-ref --emit build/route-linear-sparse-ref
	./build/test-sc64-route-linear-sparse --emit build/route-linear-sparse-probe
	cmp build/route-linear-sparse-ref build/route-linear-sparse-probe
	cmp build/route-linear-sparse-ref.state build/route-linear-sparse-probe.state

# Randomized differential test of the incremental walkability update against
# the whole-grid rebuild it replaces, over the footprint kinds of each product
# family. The -full builds run the same scenarios with the update disabled.
PATH_GRID_TEST_BASE = -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter -fsanitize=address,undefined
PATH_GRID_TEST_DEPS = tests/sc64_path_grid_incremental.c starcraft/path_grid_build.h Makefile mk/combat-perf/Makefile
PATH_GRID_VARIANTS = terran zerg scenario plain
define PATH_GRID_VARIANT_RULES
build/test-sc64-path-grid-$(1): $$(PATH_GRID_TEST_DEPS) | build
	$$(CLANG) $$(PATH_GRID_TEST_BASE) -DVARIANT_$(2) $$< -o $$@
build/test-sc64-path-grid-$(1)-full: $$(PATH_GRID_TEST_DEPS) | build
	$$(CLANG) $$(PATH_GRID_TEST_BASE) -DVARIANT_$(2) -DNO_INCREMENTAL $$< -o $$@
endef
$(eval $(call PATH_GRID_VARIANT_RULES,terran,TERRAN))
$(eval $(call PATH_GRID_VARIANT_RULES,zerg,ZERG))
$(eval $(call PATH_GRID_VARIANT_RULES,scenario,SCENARIO))
$(eval $(call PATH_GRID_VARIANT_RULES,plain,PLAIN))
.PHONY: test-sc64-path-grid-incremental
test-sc64-path-grid-incremental: $(foreach v,$(PATH_GRID_VARIANTS),build/test-sc64-path-grid-$(v) build/test-sc64-path-grid-$(v)-full)
	$(foreach v,$(PATH_GRID_VARIANTS),./build/test-sc64-path-grid-$(v) && ./build/test-sc64-path-grid-$(v)-full && ) true
test-starcraft: test-sc64-path-grid-incremental

# The 32-bit fast path of the depot goal-cell test against the original 64-bit
# computation, over in-range and out-of-range arguments.
build/test-sc64-depot-cell-point-diff: tests/sc64_depot_cell_point_diff.c starcraft/sc64_depot_goal.h mk/combat-perf/Makefile | build
	$(CLANG) -std=c11 -O2 -g -Wall -Wextra -Werror -fsanitize=address,undefined $< -o $@
.PHONY: test-sc64-depot-cell-point-diff
test-sc64-depot-cell-point-diff: build/test-sc64-depot-cell-point-diff
	./build/test-sc64-depot-cell-point-diff
test-starcraft: test-sc64-depot-cell-point-diff

# Optional procedural Outpost seed: exercise byte and packed layouts and the
# incremental/full path across map, mode and scene transitions.
.PHONY: test-sc64-outpost-grid-seed
test-sc64-outpost-grid-seed: | build
	$(CLANG) $(PATH_GRID_TEST_BASE) tests/sc64_outpost_grid_seed.c -o build/test-sc64-outpost-seed-byte
	./build/test-sc64-outpost-seed-byte
	$(CLANG) $(PATH_GRID_TEST_BASE) -DTEST_PACKED tests/sc64_outpost_grid_seed.c -o build/test-sc64-outpost-seed-packed
	./build/test-sc64-outpost-seed-packed
	$(foreach v,$(PATH_GRID_VARIANTS),$(CLANG) $(PATH_GRID_TEST_BASE) -DSC64_OUTPOST_GRID_SEED -DVARIANT_$(shell echo $(v) | tr a-z A-Z) tests/sc64_path_grid_incremental.c -o build/test-sc64-outpost-$(v) && ./build/test-sc64-outpost-$(v) && ) true
