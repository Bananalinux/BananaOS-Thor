#
# BananaOS gaming product fragment: launcher.mk
# Area: BananaOS's own launcher (module BananaLauncher, built from source in android/launcher), the default HOME
# on both screens. Active only when BANANA_LAUNCHER=banana (the default, set and checked in lineage_banana_thor.mk);
# gate everything here with ifeq ($(BANANA_LAUNCHER),banana). cocoon.mk covers BANANA_LAUNCHER=cocoon.
#
# Included by android/product/banana.mk, with the other gaming fragments (see android/product/gaming/README.md).
# This is a placeholder created with the inclusion skeleton; the area's owner replaces it. It must stay a valid
# product makefile, because banana.mk inherits it unconditionally. Every package or property added here gets a
# one-line reason.
#
