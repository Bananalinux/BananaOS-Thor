# sleep-test.sh scenario: L2 and R2 as analog triggers (the AYN Thor's pad: ABS_Z and ABS_RZ, no BTN_TL2/BTN_TR2). Past
# 60 % of their travel they do the job Settings gives L2 and R2 in a RetroArch game (run-retroarch's ra-buttons:
# bananad writes the command to RetroArch's pipe), once a pull; back under 40 % and pulled again, once more.
# (sourced by sleep-test.sh: its helpers start, stop, ev, ok and bad; the FIFO pad is given a 0-255 range through
# BANANAD_TEST_TRIGGERS, which a FIFO can't report itself)
EV_ABS=3 ABS_Z=2 ABS_RZ=5
cmd() { head -n 1 /run/banana/retroarch.cmd 2>/dev/null; }
printf 'l2 SAVE_STATE\nr2 LOAD_STATE\n' > /run/banana/ra-buttons
: > /run/banana/retroarch.cmd
echo "triggers 1. L2 and R2 from the triggers' axes, once a pull"
export BANANAD_TEST_TRIGGERS="0 255"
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
echo "triggers 2. a pad without trigger axes (the RG DS's): an axis event does nothing"
unset BANANAD_TEST_TRIGGERS
start; sleep 0.3; : > /run/banana/retroarch.cmd
ev $EV_ABS $ABS_Z 255; sleep 0.3
[ -z "$(cmd)" ] && ok "no job from an axis" || bad "fired without triggers: $(cmd)"
stop
rm -f /run/banana/ra-buttons /run/banana/retroarch.cmd
