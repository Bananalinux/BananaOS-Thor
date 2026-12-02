# Memory (milestone 5)

Target: the companion at most ~400 MB next to WoW on the Thor's 8 GB.

Measured with `tools/memprobe.sh` (headless, the start screen, no game feeding documents; linux-x86_64 cloud machine,
JDK 21; peak over the run, from /proc/<pid>/smaps_rollup):

| JVM options | peak PSS | peak RSS |
|---|---|---|
| `-Xmx320m -XX:+UseSerialGC -XX:TieredStopAtLevel=1` (the install's defaults) | 209 MB | 235 MB |
| `-Xmx192m -XX:+UseSerialGC -XX:TieredStopAtLevel=1 -Xss512k -XX:ReservedCodeCacheSize=48m -XX:MaxMetaspaceSize=96m` | 204 MB | 230 MB |
| `-Xmx192m -XX:+UseSerialGC -XX:TieredStopAtLevel=1` + AppCDS (`-XX:+AutoCreateSharedArchive`, 38 MB archive) | 199 MB | 224 MB |

`bin/dsf-companion` uses the last line. What the owner's Thor must add: the same probe with the game running and Home
showing (the map's art and the room caches are the companion's big users: its own MemWatch logs "owners (pss+swap MB)" to
stderr every few minutes), on aarch64 (Skiko's linux-arm64 native library).
