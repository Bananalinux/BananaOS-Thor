#
# BananaOS gaming product fragment: bench.mk
# Area: measurement: the on-device side of the stock-versus-ours release criteria (tools/gaming-lineage/bench).
#
# Included by android/product/banana.mk, in this fixed order:
#   cocoon.mk, strip.mk, home-boot.mk, thormenu.mk, parity.mk, perf.mk, gamemode.mk, bench.mk
#
# Intentionally empty: the harness needs nothing in the image. It drives the Thor from a PC over adb with tools
# that every Android build has (dumpsys meminfo/gfxinfo/SurfaceFlinger/alarm, getevent, sendevent, am, input,
# logcat, perfetto, cmd package), which the stock firmware has too, so both sides are measured the same way.
# Adding a helper here would make ours different from stock in exactly what is measured (its memory, its
# processes), so any future addition must be a debug-only package (userdebug/eng, never in a release build).
#
