#
# BananaOS gaming product fragment: cocoon.mk
# Area: Cocoon as the HOME app (module Cocoon, its permissions, default-HOME and second-screen HOME wiring). Active
# only when BANANA_LAUNCHER=cocoon (lineage_banana_thor.mk); gate everything here with ifeq ($(BANANA_LAUNCHER),cocoon).
#
# Included by android/product/banana.mk, in this fixed order:
#   launcher.mk, cocoon.mk, strip.mk, home-boot.mk, thormenu.mk, parity.mk, perf.mk, gamemode.mk, bench.mk
# This is a placeholder created with the inclusion skeleton; the area's owner replaces it. It must stay a valid
# product makefile (only PRODUCT_* assignments, inherit-product calls and conditionals), because banana.mk includes
# it unconditionally. Every package or property added here gets a one-line reason.
#
