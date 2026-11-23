################################################################################
#
# moonlight-embedded
#
################################################################################

# Moonlight Embedded, the command-line GameStream client (docs/THOR-VS-ANDROID.md D12): a PC running Sunshine (or
# NVIDIA GameStream) streams its games to the handheld. Chosen over moonlight-qt: no Qt Quick/QML is in the image
# (Azahar's Qt 6 has widgets, not Quick), and its SDL platform runs under run-wayland's compositor like the other
# standalone programs. v2.7.1, pinned by its commit; its submodules (moonlight-common-c with ENet, SDL_GameControllerDB)
# come with the git download. Video: FFmpeg's software H.264/HEVC decoder through SDL (the Snapdragon's Iris decoder
# is unusable as configured: MEDIA_SUPPORT off); sound through ALSA (PipeWire's default device).
# WRITTEN FROM UPSTREAM'S CMakeLists.txt, NEVER BUILT.
MOONLIGHT_EMBEDDED_VERSION = 775444287305849ebdf4736c75298ad0713e2d5d
MOONLIGHT_EMBEDDED_SITE = https://github.com/moonlight-stream/moonlight-embedded.git
MOONLIGHT_EMBEDDED_SITE_METHOD = git
MOONLIGHT_EMBEDDED_GIT_SUBMODULES = YES
MOONLIGHT_EMBEDDED_LICENSE = GPL-3.0+
MOONLIGHT_EMBEDDED_LICENSE_FILES = LICENSE
MOONLIGHT_EMBEDDED_DEPENDENCIES = host-pkgconf opus libevdev udev sdl2 ffmpeg libcurl openssl expat util-linux avahi alsa-lib
# (no X11, PulseAudio or HDMI-CEC here; the Raspberry Pi, i.MX, Amlogic and Rockchip decoders find nothing and are left out)
MOONLIGHT_EMBEDDED_CONF_OPTS = -DCMAKE_BUILD_TYPE=Release -DENABLE_SDL=ON -DENABLE_FFMPEG=ON -DENABLE_X11=OFF \
	-DENABLE_PULSE=OFF -DENABLE_CEC=OFF

$(eval $(cmake-package))
