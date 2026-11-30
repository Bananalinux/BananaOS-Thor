# AzaharPlus work not in patches/ (yet)

Exported 2026-11-30 from the local source tree (`~/Projects/thor-rocknix/azaharplus/src`, branches below), each series
on top of patches/0007 (c2918978). patches/ is what ships; these are unfinished or unmeasured.

- `cand/` (branch bananaos/cand): candidate build - 0009 shader preparation, 0008 cheats via SIGUSR2, 0010 Game-menu
  control FIFO, the upstream #2889 surface-recycling port. Built and staged on the Thor, not the default. Does NOT have
  patches/0008 (the settings-reload fix) yet.
- `thor-exp/` (branch bananaos/thor-exp): performance experiments (vertex shader bool-uniform specialisation, licence
  headers, #2889 port). Unmeasured; drop if no gain (PERF-FINDINGS.md).
- `shaderprep/` (branch bananaos/shaderprep): the shader-preparation work on its own.
