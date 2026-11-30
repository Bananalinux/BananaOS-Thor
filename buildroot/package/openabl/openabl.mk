################################################################################
#
# openabl
#
################################################################################

# the release ROCKNIX's projects/ROCKNIX/packages/tools/openabl pins
OPENABL_VERSION = 1.2
OPENABL_SOURCE = openabl-v$(OPENABL_VERSION).tar.gz
OPENABL_SITE = https://github.com/OpenHandheldCollective/OpenABL/releases/download/v$(OPENABL_VERSION)
# (the release archive is binaries, with the project's licence texts: GPL-3.0-or-later with a linking exception for
# OpenABL itself, the rest for what it is built from, LICENSES.md says which. Its source is the project's tag archive,
# which legal-info should save in its place: OPENABL_ACTUAL_SOURCE_SITE/_TARBALL with a "v1.2.tar.gz" line in
# openabl.hash, not added yet: see docs/review/patches/INDEX.md, BR-04)
OPENABL_LICENSE = GPL-3.0+ (with linking exception), BSD-2-Clause-Patent, BSD-2-Clause, Apache-2.0, MIT, OFL-1.1
OPENABL_LICENSE_FILES = LICENSE LICENSES.md
OPENABL_INSTALL_TARGET = NO
OPENABL_INSTALL_IMAGES = YES

# only the SM8550 image (the Thor, the Odin 2 family): board/thor/post-image.sh puts it on the boot partition with
# the flashing notes
define OPENABL_INSTALL_IMAGES_CMDS
	$(INSTALL) -D -m 0644 $$(find $(@D) -name 'abl_signed-SM8550.elf' | head -n 1) \
		$(BINARIES_DIR)/openabl/abl_signed-SM8550.elf
endef

$(eval $(generic-package))
