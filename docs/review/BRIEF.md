# Review brief (shared by every review agent)

Repo: BananaOS (Buildroot Linux for the Anbernic RG DS family, being ported to the AYN Thor, SM8550, two panels).
Read CLAUDE.md-equivalents first if relevant: docs/ARCHITECTURE.md, docs/THOR-OS.md, docs/THOR-PORT.md, and the
skills in .claude/skills/*/SKILL.md that touch your area.

Goal: find real bugs and issues (correctness, crashes, memory/fd/resource leaks, races, security, data loss,
error handling, performance problems on the Thor, Thor-vs-RG-DS hardcoding, dead/broken code paths), then write a
SOLUTION for each that a separate "local agent" (a Claude Code session on the developer's machine, with the Thor
hardware) can implement without re-investigating.

Rules:
- Do NOT edit source files. Write only your report file (path given in your task).
- Verify every finding by reading the code; no speculation without saying so. Prefer fewer, real findings.
- You may build/run host tests (e.g. `make -C ui host`, `ui/tests/run.sh`, `system/tests/*`) to confirm a bug.
- Skip pure style nits.

Report format (Markdown), one section per finding, ranked most severe first:

### <AREA>-<NN>: <one-line title>
- Severity: critical | high | medium | low
- Location: path/to/file.ext:LINE (more if needed)
- Problem: what is wrong, and the concrete failure scenario (inputs/state -> wrong result/crash)
- Evidence: the code excerpt or test output that shows it
- Fix: exact change to make (a unified diff or precise code when possible)
- Verify: how the local agent checks the fix (test command, or what to look at on the Thor)
- Needs hardware: yes/no

End the report with a short "Summary" table (ID, severity, title) and a "Not checked" list.
