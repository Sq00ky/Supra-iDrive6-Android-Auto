# NBT Evo emulator compatibility — 2026-11-30

This is the historical tested **v1.9.124 / RHMI 102 integration** (`7df8f67ee2d245c3`). The upstream-main v1.9.125 port has a [separate, narrower revalidation](MAIN_REVALIDATION.md); these full settings/app results are not inferred for that newer binary.

The pinned [IDEmu execution/fixture guide](https://github.com/FreZZZeR/IDEmu/blob/7eb8444a52e7da406bea453e156b62ab4bdc9352/docs/verification/NBT_EMULATION_SETUP.md) and [stock-file BOM](https://github.com/FreZZZeR/IDEmu/blob/7eb8444a52e7da406bea453e156b62ab4bdc9352/docs/verification/NBT_STOCK_SERVICE_BOM_2026-11-30.json) describe the modified boot chain, graphics translation, native PPS/MM-Renderer, synthetic diagnostics and extra RAM overlays. The normal builder does not assemble this extended application fixture.

Five exact firmware stands passed the checks below with the same frozen IDEmu shim and NBT-AAD candidate003. These results cover guest HMI menus, settings, synthetic diagnostic reads, patch installation and process lifecycle. **No vehicle or phone was connected; projection and hardware compatibility are not established.**

| Firmware | Cold HMI | N57 | CarPlay scope | NBT-AAD |
|---|---:|---|---|---|
| `006_016_002` | 38.0s | 6/6 + Diesel | Full patch: 26 fixed + 4 hook words verified | 21 + 9 settings; ready 77.5s; Restart/Stop PASS |
| `007_001_016` | 36.7s | 6/6 + Diesel | HUD menu only; full scanner unsupported | 21 + 9; ready 78.6s; Restart/Stop PASS |
| `007_030_001` | 38.0s | 6/6 + Diesel | Existing local full port: 13 fixed + 4 hook + 5 touch-trampoline words | 21 + 9; Start 78.46s and restarted 78.42s; Stop PASS |
| `007_039_008` | 35.5s | 6/6 + Diesel | HUD menu; 7 native words unchanged before/after AAD | 21 + 9; ready 78.7s; Restart/Stop PASS |
| `007_051_002` | 39.0s | 6/6 + Diesel | HUD menu; 7 native words unchanged before/after AAD | 21 + 9; two complete cycles, ready 77.4/77.5s; PASS |

Times were recorded with parallel stands and do not compare firmware performance. Every final stand retained its initial HMI PID without an HMI exit or core dump. Across the five runs, 411 rendered screenshots passed nonempty-frame checks and 1,748 serialized test responses were retained. Key pages were reviewed visually, including Stop, About, Version, Media and Home.

N57 coverage included ShiftDeck 800 RPM/0 MPH, BoostDeck Diesel 18.9 psi, five synthetic EngineCodes, xDrive status read as AWD, LaunchDeck READY and PowerDeck 704 Nm/59.0 kW. No DTC clear or drive-mode request was made. Synthetic PowerDeck recording and mature Saved curves passed on 030/051; 051's 66-sample CSV remained byte-identical across both AAD cycles. This does not measure a vehicle's power.

All 21 AAD checkboxes changed only their own preference file; all 9 radio choices changed only their own setting. Original preferences were restored. Settings/Favorites re-entry and independence of Manufacturer Auto from HUD character mode passed. Long observations began only after idle and native MM-Renderer connectivity; `starting` did not count as ready. Restart changed the daemon PID, Stop removed it, and post-lifecycle pages remained rendered. The native Media adapter recognized Build 66; it stayed guarded off for all tested 007 fingerprints.

For 006 CarPlay, the INI template and Connectivity wrapper passed, but the working Connectivity INI was absent because Connectivity was not launched. The 030 full port is a separate existing local source snapshot, not an upstream support claim. HUD output remained disabled, and no CarPlay or Android Auto phone session was tested.

The changes under test fix 001 controller layout through guarded full JSON ABI2, isolate each guest process's GL packet/response buffers, and make AAD startup cancellation and Stop/Restart use verified process identity. Exact HMI/companion hashes and instruction checks remain required. A separate native QNX regression measured normal quit-only Stop at 0.66s and early Stop at 1.04s during the default 90s service-unavailable MMR wait, without a wait override or TERM/KILL. Fault injection also proved no signals while identity was unavailable and exactly one Restart after the old process exited. That fixture deliberately paused the daemon: after identity was restored, an elapsed watchdog deadline legitimately allowed SIGTERM. It is separate from the quit-only timings.

Host validation: IDEmu 416 tests, 404 PASS, 12 SKIP, 0 failures. Skips were 4 unavailable CIC-package checks and 8 unavailable iDrive8 coding-fixture checks; none concerns these five NBT Evo profiles. Three AAD production-path regression programs, menu/resource checks, a clean QNX build and strong-import checks against all five firmware frameworks passed.

Tested provenance:

- IDEmu base `471e91cd14a07c2e4070ad96c3cf090c2c1ad8f3`; frozen source-manifest SHA-256 `afe5ff01ebba978ddbe083a8edf784fee48b93091aca184248b46ac8067e0696`.
- Common `libscreen.so.1` SHA-256 `8e6ef3e30b9d40d8ae59b4654d61dfad2272886a2719b86c50ad59f51c286d30`.
- NBT-AAD v1.9.124/RHMI 102, base `ab2812986f5341cacc588ac09dc628d620ba169e`, tested working-tree fingerprint `7df8f67ee2d245c3`. Full source-manifest and binary hashes are in the companion JSON.
- N57 `888c1c2511860c77a29950723e6f27d81464e970`; 105 production inputs match `e4f0d1681591823b7fa1a35bae4354c319d554fd`. CarPlay baseline `2b1877f02f23324650d448cdbf2ff490ee0fe05a`; the local 030 port is based on `5a2a44fce0e55f9fee2b7e318f08ca661302a275`.

This document was added after the tested code freeze; it does not relabel a later documentation commit as a separately boot-tested build. SHA-256 checks confirmed unchanged original/stock-copy images and matching frozen code, libraries and staged applications. The boot IFS was repacked and the shim patched HMI memory; this was not an untouched stock boot chain. All owned VMs/renderers stopped. Runs used cold boot, SMP 2, no snapshots, no NIC, no external SSH/CAN/GPS bridges or map downloads, and native PPS/MM-Renderer. Internal CAN/GPS, V850, MOST and local MapService plumbing remained active; the AAD-only fault fixture used a smaller service set.

Earlier input, blackout and false early-Stop failures remain regression evidence. External host Quit events and sleep affected superseded attempts and are excluded from final counts; no host sleep occurred during the final window. On 030, pausing the test controller after AAD pages caused a host timeout while recapturing the mature graph; a separate finalizer checked fresh HMI health and completed cleanup.

Hardware video/audio, physical HUD, touchscreen behavior and real ECU compatibility remain untested. Typed native Screen-window requests return ENOSYS 89; the existing white selected-row rendering artifact remains. Raw firmware, application payloads, screenshots and logs are retained privately and are not included here.

Machine-readable results: [COMPATIBILITY_MATRIX_2026-11-30.json](COMPATIBILITY_MATRIX_2026-11-30.json).
