# Upstream-main NBT-AAD revalidation — 2026-11-30

This validates the standalone startup/stop fix on upstream **v1.9.125 / RHMI 102**, based on `84201d07a8a7c33e7a9e11385dd638ebc1a316e9`. The frozen build is `84201d0+working-tree-05f5b5d9419c7764`. It is separate from the [historical v1.9.124 integration matrix](COMPATIBILITY_MATRIX_2026-11-30.md).

Only the changes to four production files were transferred from the previously tested integration. The three regression programs are unchanged; the Makefile adds their check target while retaining every upstream target, the new KOMBI-list code and the Native Functionality Media Controls Restore policy. The eight tested source/test file hashes are recorded in the companion JSON; adding these documents does not relabel a documentation commit as a newly built binary.

## Five-firmware guest results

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

## Host reproduction and what it covers

From the repository root, with Python 3 and a host C++11 compiler:

```sh
make -C milestone-7/tests run-test_daemon_stop
```

This target runs all three production-path regression programs:

- `test_daemon_identity.py` compiles the actual QNX identity-query body with
  procfs/devctl/stat boundaries substituted. It checks kernel PID/start time,
  executable path/device/inode, missing identity and a confirmed different process.
- `test_daemon_stop.py` compiles the actual RHMI state/start/Stop/Restart bodies
  with process/clock/control boundaries substituted. It checks stale/unknown/reused
  PIDs, retained spawn identity, missing state/pong, exit between kill(0) and procfs,
  bounded unavailable identity, signal refusal and exactly-one Restart.
- `test_video_startup_stop.py` compiles the actual `VideoManager::stop` and
  renderer-launcher cleanup with synthetic partial resources. It checks cleanup
  order/idempotence, stopping an owned renderer and preserving the factory one.

Unavailable identity never authorizes a PID signal or a duplicate/replacement
launch: an unknown-PID Stop gives up after 10 seconds, or after 12 seconds for
a captured PID whose identity stays unavailable. A confirmed different generation
cancels Stop/Restart. The ordinary watchdog can escalate only for a verified target.

These host stand-ins do not run the whole `main()` or `VideoManager::init` wait
loop. The separate native-006 fixture above establishes actual startup
cancellation during the default MMR wait; its single timings are not a bound
on every startup call or on hardware shutdown latency.

The complete host target is:

```sh
make -C milestone-7 check
```

The required 32-bit follow-up on an x86 Linux multilib toolchain is:

```sh
make -C milestone-7/tests run-test_aa_proto32 HOST_CXX=g++-13 OUT=build/full32
```

The full host suite retains upstream RHMI/resource/settings/text, audio-config, KOMBI-list/client/
frame and SDR regressions, plus schema, ThreadSanitizer and 32-bit checks. A run
that skips missing prerequisites is not the complete 107-check validation: the
recorded Linux g++ 13 run had protobuf `protoc` and TSAN, and its native lack of
`-m32` was covered by a mandatory separate x86 multilib run. The push guard is
local infrastructure, not a GitHub check. No PR check runs are configured by the
repository's release/dispatch-only packaging workflow.

The clean offline QNX ARM build and strong-import closures against all five
exact firmware frameworks also passed on November 30. Import resolution alone
does not establish C++ object-layout, native-hook, decoder or phone compatibility.

## Emulator fixture and limits

These runs used the common shim from [IDEmu PR #16](https://github.com/herrbimmer/IDEmu/pull/16),
including its 001 input and cross-process GL transport fixes. The app-side
startup/Stop changes in this PR are separate from those emulator fixes.
The pinned [execution/fixture guide](https://github.com/FreZZZeR/IDEmu/blob/7eb8444a52e7da406bea453e156b62ab4bdc9352/docs/verification/NBT_EMULATION_SETUP.md)
and [42-file stock-service BOM](https://github.com/FreZZZeR/IDEmu/blob/7eb8444a52e7da406bea453e156b62ab4bdc9352/docs/verification/NBT_STOCK_SERVICE_BOM_2026-11-30.json)
document the matching SWFL inputs, custom QEMU, boot/service changes, library
ordering and manual RAM overlays. No proprietary files are supplied here, and a
normal IDEmu build does not assemble the historical extended application fixture.

- Genuine guest HMI/plugin/daemon code and native stock PPS/MM-Renderer ran.
  The builder normally omits `/opt/conn`; the private fixture restored selected
  dependencies, both `libmmrndclient.so` records and their absolute paths before
  HMI, with CarPlay-first MMR library ordering. Connected/idle MMR establishes
  service availability. No phone connected, so hardware decoder context and
  projected video were not exercised.
- The boot IFS was repacked; the common shim patched HMI memory for coding,
  input/power/display and graphics. Synthetic BMW/F30, English, metric, `A4A=1`
  coding was used (006: 1280x480; four 007 cases: 1440x540). Unchanged stock source
  images do not imply an untouched factory boot chain or vehicle coding/FSC acceptance.
- Screen/EGL/GLES/ILM/OTF behavior was translated by partial shim models and a
  host renderer, rather than native PowerVR/QNX composition. Typed native Screen
  window creation returns `-1`, ENOSYS 89 and a null handle. The white selected-row
  artifact remains. Native USB/AOA/iAP2, wireless pairing, decoder, audio/microphone,
  physical touch/HUD/cluster and projected frames remain untested.
- Cold boot, SMP=2, 2 GiB, no snapshots and QEMU `-nic none` were used. Host
  SSH/CAN/GPS bridges and map downloads were off; **internal CAN/GPS, V850/MOST
  and local MapService plumbing remained active** in the normal five-firmware
  stands. The separate AAD-only fault runner started only ShellMux and V850.
  No car, real ECU, phone, firmware flash, snapshot restore or map behavior was tested.
- Menu actions used rotor/direct controller events; the standard `Runtime.key`
  path was separately checked on 001 by the emulator work. This does not validate
  the default CCS route on every firmware or physical input hardware. The private
  UART/UI harness and exact app payloads are not a public one-command replay.

The frozen common `libscreen.so.1` is
`8e6ef3e30b9d40d8ae59b4654d61dfad2272886a2719b86c50ad59f51c286d30`.
Raw firmware, binaries, screenshots and logs stay private. The full v1.9.124
settings/N57/CarPlay matrix remains historical context, not additional coverage
for this v1.9.125 binary.

## Documentation audit and host rerun, 2026-12-02

The full Linux host validation was repeated on a clean `git archive` of the
published fix `dcb44b18a0772891f35df126b08e701c0b1fafd8`: **107 checks passed**
(106 native, including protobuf schema and ThreadSanitizer, plus the required
x86 multilib `-m32` check). Both runs exited zero. The native ARM64 image's
missing `-m32` toolchain was covered by the separate x86 run, which had no skips.
The focused three-program target also passed on the host.

All eight source/test files still match the frozen hashes above; the subsequent
PR update changes only four verification documents. The fixture interpretation,
JSON, links and public-path scan were checked offline. No guard was bypassed,
no new guest VM or native QNX build was run, and no car or phone was connected.
The five-firmware and native-QNX observations remain dated November 30.

Machine-readable results, payload hashes and source-file hashes: [MAIN_REVALIDATION.json](MAIN_REVALIDATION.json).
