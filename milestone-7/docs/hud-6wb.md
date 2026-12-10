<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
     Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) -->

# 6WB cluster + windscreen HUD (`NBT_CLUSTER=6wb-hud`)

Status: **not driven yet.** Host tests only. Every handle and size comes from another program's car tests, not from
nbt-aad. The profile is opt-in and sends nothing unless `NBT_HUDTERM=on`.

## What it does

The existing 6WA driver (`cluster/hud6wa_display.*`) runs with a new profile, `hudterm::k6wbHud`, on the HUD's own
HUDTerminal, **82/02**. On a 6WB with a HUD the cluster (MOST device 0x0101) hosts two terminals: 82/00 is the
cluster screen and 82/02 the HUD. Until now nbt-aad always used 82/00 (`hudterm::kInst`).

| Role | Handle | HUD size | Source |
| --- | --- | --- | --- |
| guidance frame | 0x17 | 250 x 116 | [1] cells-6wb.md (seen) |
| street / distance / unit | 0x1A / 0x1B / 0x1C | text | [1] hud-texts.md (seen) |
| picture, double-buffered (20E) | 0x1F / 0x20 | 120 x 72 | [1] cells-6wb.md (seen), [2] src/hud.h |

Handles nbt-aad does not use, and why:

- 0x21/0x22: when shown they darken the picture's sides on the cluster. The profile never allows them.
- 0x23/0x24 (HUD lane cell): drawn at y 73..89 below the picture, not at the cell's own y 0..16. Not wired yet.
- 0x35 (distance bar): needs a 229 range call that `payloadShapeOk` does not allow. Not wired yet.
- Frame 0x26: the factory speed-camera warning. Not touched.

The factory navigation creates the handles at start-up. We draw into them and never send CreateInstance (0x200).

## Differences from the 6WA path

- `hudterm::Config::inst` selects the terminal. `buildCall`, the MOST route, `allowSend`, the registry host and the
  factory-navigation detection all use that instance. Only 0x00 and 0x02 are accepted. Anything else falls back to
  0x00.
- **No ImageGetSize.** A 6WB expects `[handle][01]` and answers in 7 bytes, but `hudterm::getSize` sends `[handle]`.
  #176 (MINI 6WB) logged ErrorAck 0x41 on ImageGetSize, so the canvas is fixed at 120 x 72.
- **Shadow mode is the default.** `NBT_HUDTERM` unset, `log` or anything else besides `on` means nothing is sent.
- **Junction views are off** unless `NBT_HUD_JUNCTION=1` is set. Their dark road edges (colours 7 and 9) do not show
  on a HUD, and they have not been seen on a 6WB.
- `NBT_HUD_INST=0` draws the same layout on the cluster screen (82/00) instead. This is a test aid.

## Known open points (car checks)

1. Whether 82/02 accepts nbt-aad's calls at all. If #176's ErrorAck 0x41 came from CreateInstance, ImageGetSize or
   the 6WA handles, this profile avoids all three.
2. The glyph box (36,12)-(83,59) is a guess. Pin it with `NBT_HUD_GLYPH`.
3. Roundabouts use ImageAddCircle (21E), which has not been seen on a 6WB.
4. [1] hud-texts.md: after ignition the HUD's distance text can sit too far right until `C07 00 26 00 17 02` is
   sent. That call is not in the send list yet.
5. Text cells: the street cell takes Hangul as UTF-16BE (encoding 00). The distance and unit cells show Latin
   letters and digits only.

## Probe first

`tools/hudprobe-layouts.txt` has three `6wb-hud-*` rows for terminal 2. Run them with
`hudprobe --visual`, as described in readme.md ("Visual HUD layout test").

## References

1. PirouetteFlip/bmw-evo-id6-carplay-advanced-6wb, `findings/` (BMW F33 LCI, 6WB + HUD, 2026-12-08/09).
2. st1ng/nbtevo-carplay-advanced, `src/hud.h` (`hud_inst`, `hud_only`, 6WB handles).
3. Issue #176 (MINI F60 6WB: ErrorAck 0x41).
