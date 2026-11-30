# Upstream-main NBT-AAD revalidation — 2026-11-30

This validates the standalone startup/stop fix on upstream **v1.9.125 / RHMI 102**, based on `84201d07a8a7c33e7a9e11385dd638ebc1a316e9`. The frozen build is `84201d0+working-tree-05f5b5d9419c7764`. It is separate from the [historical v1.9.124 integration matrix](COMPATIBILITY_MATRIX_2026-11-30.md).

Only the four production-file fix hunks were transferred from the previously tested integration. The three regression programs are unchanged; the Makefile adds their check target while retaining every upstream target, the new KOMBI-list code and the Native Functionality Media Controls Restore policy. The eight tested source/test file hashes are recorded in the companion JSON; adding these documents does not relabel a documentation commit as a newly built binary.

| Guest firmware | Cold HMI | Ready, same daemon PID | Restart / Stop | HMI, native MMR/PPS | Pages |
|---|---:|---:|---|---|---|
| `006_016_002` | 36.8s | 77.96s | PASS | unchanged | colored, reviewed |
| `007_001_016` | 40.6s | 78.12s | PASS | unchanged | colored, reviewed |
| `007_030_001` | 38.3s | 77.94s | PASS | unchanged | colored, reviewed |
| `007_039_008` | 35.1s | 77.89s | PASS | unchanged | colored, reviewed |
| `007_051_002` | 36.7s | 77.96s | PASS | unchanged | colored, reviewed |

Each observation began after a matching positive kernel process and `idle`/`connecting`/`connected` record; `starting` did not count as ready. Restart waited for the old process to exit before one new ready PID appeared. Force Stop removed that process without a normal-cycle TERM/KILL watchdog signal. The initial HMI PID, factory MM-Renderer and PPS remained unchanged, with no HMI exit/core. AA entry, Settings, About, Version (v1.9.125 / RHMI102), post-Stop and Home were rendered and visually reviewed. All five owned VMs/renderers stopped. Cold times were measured with parallel stands and are not firmware performance comparisons.

Across the five cases, 55 rendered screenshots and 255 serialized responses passed the final checks. Original stock images and independent copies remained unchanged; the staged code and resources matched the frozen manifests.

This is a basic menu/lifecycle smoke test. It does **not** repeat the historical 21-checkbox/9-radio settings matrix or the full N57/CarPlay checks, and does not validate the new KOMBI-list/native-audio features with a device.

A separate exact-006 native QNX fixture exercised the bug paths:

- Normal quit-only daemon cleanup completed in 0.88s.
- Early Force Stop cancelled the default 90-second missing-service MMR initialization, logged partial-resource cleanup and observed exit 0.177s after the positive-PID quit; no wait override or TERM/KILL was used. This single observation is not a latency guarantee.
- With the owned daemon deliberately paused and its executable check temporarily unavailable, no signals were sent during that unavailable window. Exact kernel PID/start time and current executable device/inode were checked before resuming it. The queued Restart survived and launched exactly one replacement after actual exit. After verification returned, the expired watchdog deadline legitimately permitted SIGTERM; that fault fixture is separate from the quit-only timings.

Three tests execute the production identity query, state/Stop/Restart and partial Screen/MMR cleanup with only OS/BMW boundaries substituted. They cover stale/unknown/reused PIDs, wrong executable, missing start time/stat/maps, late initialization, retained spawn identity, exit between kill(0) and procfs, bounded unavailable identity, exactly-one Restart, owned-renderer cleanup and factory-renderer preservation. Current upstream RHMI/resource/settings/text, audio-config, KOMBI-list/client/frame and SDR regressions passed. The clean offline QNX ARM build and strong-import closures against all five exact firmware frameworks passed.

All runs used the frozen common IDEmu shim `8e6ef3e30b9d40d8ae59b4654d61dfad2272886a2719b86c50ad59f51c286d30`, cold boot, SMP=2, no snapshots/NIC/device bridges and native stock PPS/MM-Renderer. No car or phone was connected. Projection, physical audio/video/HUD, touchscreen and real ECU compatibility remain untested. Typed native Screen-window calls return ENOSYS in the emulator, and the known white selected-row artifact remains. Raw firmware, binaries, screenshots and logs stay private.

Machine-readable results, payload hashes and source-file hashes: [MAIN_REVALIDATION.json](MAIN_REVALIDATION.json).
