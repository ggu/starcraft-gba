# SPDX-License-Identifier: GPL-3.0-or-later
# Preserve builds from a prepared, headers-only input kit. The full local
# kit also has the keyed title and console graphics in the original ROM.
SC64_MENU_ROM ?= .local/sc64/rom/StarCraft64-USA.z64
SC64_MENU_DECODER := references/sc64-maps/decode_art.py
SC64_REQUIRE_FULL_MENU ?= 0
ifneq ($(filter $(SC64_REQUIRE_FULL_MENU),0 1),$(SC64_REQUIRE_FULL_MENU))
$(error SC64_REQUIRE_FULL_MENU must be 0 or 1)
endif
ifeq ($(SC64_REQUIRE_FULL_MENU),1)
ifeq ($(and $(wildcard $(SC64_MENU_ROM)),$(wildcard $(SC64_MENU_DECODER))),)
$(error Full menu art requires the local ROM and decoder; refusing fallback)
endif
endif
ifneq ($(and $(wildcard $(SC64_MENU_ROM)),$(wildcard $(SC64_MENU_DECODER))),)
SC64_MENU_BANK := build/generated/sc64_campaign_menu_generated.h
RACES_FLAGS += -DSC64_MENU_CONSOLE -Ibuild/generated
RACES_INPUTS += $(SC64_MENU_BANK)
$(SC64_MENU_BANK): tools/sc64_campaign_menu.py tools/sc64_chrome_assets.py tools/sc64_menu_assets.py tools/sc64_font_assets.py \
        .local/sc64/races/generated/sc64_menu_generated.h $(SC64_MENU_ROM) $(SC64_MENU_DECODER)
	$(PYTHON) -B $< --rom $(SC64_MENU_ROM) --out $@
endif
