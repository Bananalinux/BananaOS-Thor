# sleep-test.sh scenario: L2 and R2 as analog triggers (the AYN Thor's pad: ABS_Z and ABS_RZ, no BTN_TL2/BTN_TR2). Past
# 60 % of their travel they do the job Settings gives L2 and R2 in a RetroArch game (run-retroarch's ra-buttons:
# bananad writes the command to RetroArch's pipe), once a pull; back under 40 % and pulled again, once more. Only on a
# board whose profile says so (BANANA_ANALOG_TRIGGERS, the Thor's), and only an axis resting at its low end: a pad's
# right stick on Z/Rz (0-255, centred at 128) never fires.
# (sourced by sleep-test.sh: its helpers start, stop, ev, ok and bad; BANANAD_TEST_TRIGGERS gives the FIFO pad's Z and
# Rz the absinfo a FIFO can't report, "<min> <max> <value>" each)
EV_ABS=3 ABS_Z=2 ABS_RZ=5
cmd() { head -n 1 /run/banana/retroarch.cmd 2>/dev/null; }
printf 'l2 SAVE_STATE\nr2 LOAD_STATE\n' > /run/banana/ra-buttons
echo "triggers 1. the Thor: L2 and R2 from the triggers' axes, once a pull"
export BANANA_ANALOG_TRIGGERS="AYN Odin2 Gamepad" BANANAD_TEST_PADNAME="AYN Odin2 Gamepad" BANANAD_TEST_TRIGGERS="0 255 0,0 255 3"
start; sleep 0.3; : > /run/banana/retroarch.cmd     # (bananad's own AUDIO_REINIT at its start, away)
ev $EV_ABS $ABS_Z 120; sleep 0.3
[ -z "$(cmd)" ] && ok "a light pull (47 %): nothing" || bad "fired at 47 %: $(cmd)"
ev $EV_ABS $ABS_Z 200; sleep 0.3
[ "$(cmd)" = SAVE_STATE ] && ok "L2 pulled: its job (SAVE_STATE)" || bad "L2: '$(cmd)'"
: > /run/banana/retroarch.cmd; ev $EV_ABS $ABS_Z 230; ev $EV_ABS $ABS_Z 130; sleep 0.3
[ -z "$(cmd)" ] && ok "held, and eased to 51 %: once" || bad "fired again while held: $(cmd)"
ev $EV_ABS $ABS_Z 40; ev $EV_ABS $ABS_Z 255; sleep 0.3
[ "$(cmd)" = SAVE_STATE ] && ok "let go and pulled again: again" || bad "a second pull: '$(cmd)'"
: > /run/banana/retroarch.cmd; ev $EV_ABS $ABS_RZ 255; sleep 0.3
[ "$(cmd)" = LOAD_STATE ] && ok "R2 pulled: its job (LOAD_STATE)" || bad "R2: '$(cmd)'"
stop
echo "triggers 2. a pad whose right stick is Z/Rz (centred at 128 when opened): a stick push does nothing"
export BANANAD_TEST_TRIGGERS="0 255 128,0 255 127"
start; sleep 0.3; : > /run/banana/retroarch.cmd
ev $EV_ABS $ABS_Z 255; ev $EV_ABS $ABS_RZ 255; ev $EV_ABS $ABS_Z 0; ev $EV_ABS $ABS_Z 255; sleep 0.3
[ -z "$(cmd)" ] && ok "a centred stick: no job" || bad "a stick fired a job: $(cmd)"
stop
echo "triggers 2b. the Thor with a generic pad plugged in (its right stick on Z/Rz reads 0 before its first report)"
export BANANAD_TEST_PADNAME="USB Gamepad" BANANAD_TEST_TRIGGERS="0 255 0,0 255 0"
start; sleep 0.3; : > /run/banana/retroarch.cmd
ev $EV_ABS $ABS_Z 255; ev $EV_ABS $ABS_RZ 255; sleep 0.3
[ -z "$(cmd)" ] && ok "another pad's axes: no job" || bad "a plugged-in pad fired a job: $(cmd)"
stop
export BANANAD_TEST_PADNAME="AYN Odin2 Gamepad"
echo "triggers 3. a board without analog triggers in its profile (the RG DS): nothing from Z/Rz, even resting at 0"
unset BANANA_ANALOG_TRIGGERS; export BANANAD_TEST_TRIGGERS="0 255 0,0 255 0"
start; sleep 0.3; : > /run/banana/retroarch.cmd
ev $EV_ABS $ABS_Z 255; ev $EV_ABS $ABS_RZ 255; sleep 0.3
[ -z "$(cmd)" ] && ok "no job from an axis" || bad "fired without the profile: $(cmd)"
stop
unset BANANAD_TEST_TRIGGERS BANANAD_TEST_PADNAME
rm -f /run/banana/ra-buttons /run/banana/retroarch.cmd
