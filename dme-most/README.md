# dme-most: engine reader for MINI Sport Plus (NBT EVO)

`dme-most` reads the engine computer (DME/DDE) over the MOST diagnosis tunnel of the head unit
(`libsys_dsi_colibry`), **read only**: OBD mode 01 PIDs and `22 F1 50`. It writes `/dev/shmem/MiniSport.dme`
(13 numbers: count, boost, rail, exhaust, air, filter, volts, regeneration, timing, lambda, ambient, state,
readings) that MINI Sport Plus shows on Sport Tile and on its pages. Version in `dme_most.c` (`DME_MOST_VERSION`).

It stops at the first doubtful sign (tunnel refused, refusal or busy from the engine computer, a tester on the car)
and leaves `/dev/shmem/dme-most.stop`: nothing starts again until the head unit restarts.

## Files

| File | What it is |
|---|---|
| `dme_most.c` | the reader (2.0.1: boost up to 12 readings a second) |
| `build/build.sh` | build for QNX 6.5 ARM with clang + ld.lld (no QNX SDK): `sh build/build.sh` -> `out/dme-most` |
| `tests/` | PC tests with a stand-in library (`tests/host_fake.c`, `tests/prove.sh`) and their output; `tests/launcher-pc.sh`: the launcher with a fake reader and fake plugin files (scenarios A-F) |
| `launcher.sh` | keeps the ONE reader running by itself: only while MINI Sport Plus OR MINI Engine Plus runs AND the engine runs (0.9.15; details and safety points in its header) |
| `hook.txt` | the line `install-boot.sh` adds to `/opt/conn/bin/start_webserver.sh` (as nbt-aa-tile) |
| `install-boot.sh`, `remove-boot.sh`, `status.sh` | install, remove, look at the state, in the omap shell |

Built binaries go in the kits, not in the repository. In the F60: reader 2.0.1 since 08/12/2026; launcher 0.9.15 (one reader
for MINI Sport Plus 0.9.13 and MINI Engine Plus 0.1.10) and status.sh 0.9.16 since 14/12/2026.
