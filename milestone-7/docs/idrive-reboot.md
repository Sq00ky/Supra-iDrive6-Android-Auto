# "Restart iDrive": `OnOffDSICommander ecureset` and why it is safe

The Settings page has a **Restart iDrive** row on **Settings > Diagnostics** (raAction 490, `rhmiapp/idrive_reboot.hpp`).
It reboots the head
unit with the unit's own command:

```
/opt/car/bin/OnOffDSICommander ecureset        (falls back to /opt/core/bin/OnOffDSICommander)
```

This note records what that command does, what it does not touch, and which alternatives were rejected, so the
row can be reviewed without the dumps at hand.

## What `ecureset` is

`OnOffDSICommander` is BMW's DSI commander tool, shipped on the unit (Jacinto/Evo build in the `hu-jacinto` dump:
`/opt/car/bin/OnOffDSICommander`, ARM ELF, 177488 bytes, md5 `2f70b061e20552ba7eacfdb8e535e7f2`). Its commands
(usage text, file offsets 0x267c8-0x26b3c) are `help`, `info`, `boloreset`, `boloerror`, `appreset`, `apperror`,
`sysreset`, `syserror`, `ecureset`, `ecuerror`, `biosreset`, `bioserror`, `transport`, `garage`, `flash`,
`leavepers`, `kisuon`, `kisuoff`, `kisurec`, `powerdown`, `mostoff`, `moston`, `power_sync_amp`,
`toggle_ext_amp`, `cdeject`, `eager_reclaim`, `normal_reclaim`, `stop_reclaim`.

`ecureset` calls one method on the DSI service `PowerStateController.DSYSReset` with the reset type `ECUReset`
(strings `PowerStateController.DSYSReset` at 0x25cbc, `COnOffResetExecutor` / `DSYSReset connected: Execute %s`
at 0x28d68/0x28d80). The OnOff manager of the HU application (`/bin/HUJacintoStage1` with
`--activecomponents=onoff,env,most,persistency` on the Evo, `/opt/core/bin/OnOffHuOmapApp` on the OMAP NBT)
handles it as a *plan*:

```
STATE_EXECUTOR_PLAN_INT2ResetInterrupt
_preResetReadyForShutdown  _preResetPrePointOfNoReturn
Flushing_PersShutDownOrShuttingDown_68   WaitShutdownStore_96
CONN_ID_SHUTDOWN_MUTE / _RL / _RR        (audio muted)
COnOffV850Wrapper ("V850: %s")           (the reset is executed by the V850 power controller)
COnOffCtrlPlan::planFinished() - Plan processing succeeded (%s -> %s)
Component timeout! Component %s has reached plan timeout!   (failure mode if a part hangs)
```

The plan drives the wrappers for persistency, the system starter, connectivity, media, speech, navigation,
navigation guidance, HDD, tuner, Sirius tuner, amplifier, MOST, V850 and Ethernet. In short: mute, stop every HU
application in order, flush persistency (settings), then reset the SoC through the head unit's own V850.

## What it resets, and what it does not

* Resets the head unit only: SoC, QNX, HMI, AudioProcess, the plugin, nbt-aad, persistency, network and
  Bluetooth stacks. The V850 sits on the head unit's board.
* Does not reset DME/DDE, KOMBI, the amplifier or the camera/PDC ECUs; they only see the HU leave MOST/Ethernet
  for the downtime.
* Does not change coding, FSC, VIN, installed plugins or our settings files; everything is re-read at the next
  start (that is what makes the row useful after a plugin update).
* A requested reset stores a reset/wakeup reason (`WAKEUP_REASON_ECU_RESET`), not a fault. The error-reset
  variants are separate commands (`ecuerror`, `syserror`); `OnOffDSICommander info` reports a reset counter
  (`ErrResetCnt`) whose exact accounting was not verified. This is the same reset ISTA sends as UDS
  `ECUReset 11 01` after coding/flashing.

## Alternatives

| path | graceful? | scope | verdict |
|---|---|---|---|
| `OnOffDSICommander ecureset` | yes, full planned shutdown | HU ECU | used |
| `OnOffDSICommander appreset` | yes, application layer only | HU applications | fallback; does not re-read everything |
| `OnOffDSICommander sysreset` | yes | HU | equivalent reset, no advantage |
| `boloreset`, `transport`, `garage`, `flash`, `kisuon` | n/a | HU | persistent modes: wrong mode on return. Never. |
| `shutdown -S reboot` | OS only | SoC | no persistency flush, no ordered stop, no mute |
| `/bin/v850commander ecureset` | **no** | HU | raw V850 telegram; only for a hung unit |
| hold the power knob ~30 s | no | HU | last resort when the HMI is hung |

## Conditions the row enforces

1. Two presses within 10 s (`nbt::idrivereboot::decide`, host-tested in `tests/test_idrive_reboot.cpp`).
2. Refused with the car in R or a driving gear (CDS `driving.gear`); P, N and "not reported yet" are allowed.
3. Refused while `SwdlMaster`/`SwdlSlave` runs (`/proc/<pid>/exefile`), i.e. during a software update.
4. nbt-aad is stopped first through the Force Stop path, then `sync()`, then the tool is spawned with a clean
   environment (the HMI's `LD_PRELOAD` breaks non-graphics tools).
5. The bootloop guard file is deleted, so an intentional reboot does not count as a loop.
6. Every step is logged (`reboot iDrive: …`); a tool that exits without resetting the unit has its output copied
   into the app log and the row shows "Failed - see log".

Known limits: the reset path was read out of the 07-75/Jacinto-identical binaries, not observed on a car here;
the reboot takes tens of seconds (the ECU re-runs its bootloader, persistency and every application), not measured.
