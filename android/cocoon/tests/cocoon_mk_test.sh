#!/bin/sh
# Evaluates android/product/gaming/cocoon.mk with GNU make in the four cases that matter (soong_config_set_bool
# stubbed), from a fake tree top where vendor/banana points at this repository.
#   sh android/cocoon/tests/cocoon_mk_test.sh
set -eu
REPO=$(cd "$(dirname "$0")/../../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/vendor"
ln -s "$REPO" "$T/vendor/banana"
cat > "$T/harness.mk" <<'EOF'
soong_config_set_bool = $(eval SOONG_$(1)_$(2) := $(3))
include vendor/banana/android/product/gaming/cocoon.mk
all:
	@echo "packages=[$(strip $(PRODUCT_PACKAGES))] have_apk=[$(SOONG_banana_cocoon_have_apk)]"
EOF
APK=$REPO/android/cocoon/prebuilt/Cocoon.apk
made_apk=
[ -e "$APK" ] || { : > "$APK"; made_apk=1; }
fail=0
run() {  # $1 expect-substring, rest: make args
    want=$1; shift
    out=$(cd "$T" && make -s -f harness.mk "$@" 2>&1) || true
    case $out in *"$want"*) echo "ok   $* -> $out" ;; *) echo "FAIL $* -> $out (wanted $want)"; fail=1 ;; esac
}
run "packages=[] have_apk=[]"
run "packages=[] have_apk=[]" BANANA_LAUNCHER=banana
run "packages=[Cocoon CocoonSetup CocoonFrameworksOverlay CocoonSystemUIOverlay CocoonLineageSDKOverlay] have_apk=[true]" BANANA_LAUNCHER=cocoon
[ -n "$made_apk" ] && rm -f "$APK"
if [ ! -e "$APK" ]; then
    run "Cocoon.apk is missing" BANANA_LAUNCHER=cocoon
    run "building WITHOUT Cocoon" BANANA_LAUNCHER=cocoon BANANA_COCOON_ALLOW_MISSING=true
    run "packages=[] have_apk=[]"
fi
exit $fail
