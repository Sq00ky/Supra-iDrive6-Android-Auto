<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
<!-- Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) -->
# The cluster picture: who gets it, and how to use each tier

The **cluster picture** is the map area in the middle of the instrument cluster that nbt-aad's map player
(`kombi-player`) draws into: the phone's map, the media card or the temperatures page. Only one of them can be on it
at a time, and the car's own navigation or another program may want it too. nbt-aad decides with five tiers.

Applies to the Screen-based Cluster map profiles: **Automatic**, **Toyota Supra (J29)**, **BMW G30** and
**Rolls-Royce IC High HUD**. Not to the two **BMW F-series 6WB HUD** profiles (they draw over MOST, not into a picture).
Everything here needs an Android Auto session: the map player runs only while the phone is connected.

## The five tiers

| # | Tier | When | What nbt-aad does |
|---|---|---|---|
| 1 | **OEM** | the car's own navigation has a route up | steps back |
| 2 | **Third party** | another program has a window on the cluster display | steps back |
| 3 | **Diagnostics** | **Temperatures instead of map** is ticked | shows the temperatures page |
| 4 | **Navigation** | Android Auto has a route up | shows the phone's map |
| 5 | **Media** | music plays and **Media card instead of map** is ticked | shows the media card |

The highest tier that applies wins. With none of them, the phone's map shows as before.
**Media card before navigation** swaps tiers 4 and 5: the card stays on during an Android Auto route.

**Stepping back** means nbt-aad's map player stops: it closes its window and its guidance session on the cluster, so
the other party has the cluster to itself. The phone keeps sending its map (its frames are acknowledged, not drawn),
so nothing has to reconnect. A step back starts within 2 s of the first sign and ends **3 s after the last one**, so a
sign that flickers does not make the map flash. Coming back, the map returns with the phone's next keyframe.

## Settings

iDrive: **Settings > Cluster & HUD > Cluster panel**. nbt-aad reads the boxes once a second, so a change shows on the
cluster while Settings is still open; leaving Settings after a change restarts nbt-aad once, as for every Settings row.

| Row | Default | What it does | `nbt-aad.env` (wins over the box) |
|---|---|---|---|
| Media card instead of map (needs Cluster map profile) | off | tier 5 on | `NBT_KOMBI_CARD=1` / `0` |
| Media card style > | Minimal | Minimal or Square art | `NBT_KOMBI_CARD_STYLE=minimal` / `square` |
| Media card before navigation | off | tier 5 above tier 4 | `NBT_KOMBI_CARD_FIRST=1` / `0` |
| Temperatures instead of map | off | tier 3 on | `NBT_KOMBI_TEMPS=1` / `0` |
| Temperatures in Fahrenheit | off (Celsius) | the unit of the page | `NBT_KOMBI_TEMPS_UNIT=F` / `C` |

Tiers 1 and 2 are always on. Their switches are for problem cases only:

| `nbt-aad.env` | Effect |
|---|---|
| `NBT_KOMBI_NAV_YIELD=0` | no iDrive-route watch: tier 1 is off for the picture **and** for the cluster/HUD arrows |
| `NBT_KOMBI_IGNORE_WINDOWS=<id>,<id>` | windows with these id strings never count as tier 2 (see below) |

## Tier 1: OEM (the car's own navigation)

How it is seen: nbt-aad follows the head unit's system log (`sloginfo -w`), the same watch that makes the cluster/HUD
arrows give way. `RouteGuidanceStarted` from the navigation means an iDrive route is up; it ends with the
`disable route` line for the route on screen. The watch runs while a Cluster map profile is selected (or the arrows,
song title or day/time are on). On an F-series 6WA cluster the factory navigation drawing on the HUD terminal counts too.

To use it: start a route in iDrive navigation. The cluster picture goes to the factory map within 2 s; end the route
and nbt-aad takes the cluster back 3 s later.

One exception, kept from the arrows: if an **Android Auto** route starts while nbt-aad still believes an iDrive route is
up, it assumes the iDrive route ended without a log line and takes the cluster back. (The log does not always say when
a route ends; without this the picture could stay with the factory map until the next reboot.)

## Tier 2: third party (another program on the cluster)

How it is seen: every 2 s, while the map player runs, nbt-aad lists the QNX Screen windows on the cluster's video
display (`/dev/screen/*/dpy-2`, the second display) and reads each window's id string. These are known and never count:

| Window id | Whose |
|---|---|
| `268444456` | nbt-aad's own map window |
| `50000`-`59999` | nbt-aad's video decoder windows |
| `1056` | the factory navigation's window (tier 1 covers the factory) |
| anything in `NBT_KOMBI_IGNORE_WINDOWS` | listed by the user |

Any other window, also one with no id string, is a third party: nbt-aad steps back until it has been gone for 3 s.

**For developers of another cluster program** that should have the cluster while it runs:
- Put a QNX Screen window on the cluster's video display for as long as you draw (the display `/dev/screen/*/dpy-2`
  describes, the same one nbt-aad's own window `268444456` is on), and destroy it when you are done. nbt-aad gives way
  within 2 s and comes back 3 s after the window is gone.
- Give it an id string (`SCREEN_PROPERTY_ID_STRING`) outside the table above, so it shows by name in the log.
- A program that talks to the cluster only over the network (the SOME/IP guidance or display-sink services) and has
  no window on the head unit is **not seen**. Until a shared standard exists, ask the user to set
  **Cluster map profile** to **Off** while your program runs.
- The shared cluster/HUD service proposed in iDriveDeck #251 (`clusterhud-service`) is the planned replacement for this
  check: once it is released and car-tested, nbt-aad will join it as a client.

**For users**, if the map vanishes and the log shows `another program draws on the cluster: window <id> ...` for a
window that is not a program you installed (for example one the car keeps there itself), add that id to
`NBT_KOMBI_IGNORE_WINDOWS` in `nbt-aad.env` and report it, so the next release knows it.

## Tier 3: diagnostics (the temperatures page)

Tick **Temperatures instead of map**. The page shows engine **oil**, **coolant** and **outside** temperature, each
with a bar over its usual range and a mark where "hot" starts:

| Colour | Oil | Coolant | Outside |
|---|---|---|---|
| blue (cold) | under 70 C | under 60 C | 3 C or lower (ice possible) |
| white | normal | normal | normal |
| orange (hot) | from 130 C | from 115 C | - |
| red (very hot) | from 140 C | from 120 C | - |

`--` = no value from the car (none yet, or none for 15 s). Thresholds work in C whatever unit is shown.

Where the values come from: the same MOST signals the head unit's own firmware reads, asked for every 2 s while the
page is ticked (read-only requests, from a MOST client of nbt-aad's own that is opened only once the box is ticked):
FBlock 05 function `CB8` (coolant and oil, C = raw - 48) and FBlock 71 function `256` (outside, C = raw / 2 - 40).
The "O. temp." rows of the cluster's own test menu are this outside temperature, not an oxygen sensor.

## Tiers 4 and 5: navigation and media

- **Navigation**: an Android Auto route is up (Google Maps or another nav app guiding). The phone's map shows.
- **Media**: **Media card instead of map** is ticked and the phone plays music (a title is known). A track change
  keeps the card (gaps under 2 s are ignored).
- By default navigation wins: the card gives way when a route starts and comes back when it ends.
- **Media card before navigation** ticked: the card stays during a route. Note what that costs: with a Cluster map
  profile selected the cluster/HUD turn arrows are off (the map player owns the cluster's guidance: the start-up line
  `[KombiNav] cluster/HUD arrows off (the Cluster map profile owns it)`), so while the card is up there are **no directions in the
  cluster**: they come from the iDrive screen and the voice prompts. The same holds for the temperatures page (tier 3)
  during a route.
- With neither a route nor music (or the card off), the phone's map shows: what Android Auto shows when idle.

## What the log says

Every change of owner is one line (with **Save logs to USB** ticked, in `nbt-aad.log`):

```
[AA cluster] cluster picture: diagnostics (factory navigation no, other program no, temperatures on, route yes, music yes, media before navigation off)
[AA cluster] stepping back: the factory navigation has the cluster
[AA cluster] stepping back: another program draws on the cluster (window 4242 (win-93, screen client 12))
[AA cluster] the cluster is free again: navigation
[KombiNav] cluster picture: factory navigation active, nbt-aad steps back
[Temps] oil 92, coolant 88, outside 21 (C; 30 asks, 60 answers)
```

Owner names: `step back`, `diagnostics`, `navigation`, `media`, `map`. The `[Temps]` line comes once a minute while
the page is ticked; `0 answers` means the car does not answer the temperature requests (the page then shows `--`).

## Limits

- Needs an Android Auto session and a Screen-based Cluster map profile (see the top).
- Tier 2 sees windows only. Network-only cluster programs are not seen.
- Tier 1 is as good as the system log: a route the log does not report is not seen.
- The temperature signals are the firmware's; a car that does not answer them shows `--`.

Code: `src/cluster/video/picture_priority.hpp` (tiers, window check), `src/cluster/video/bridge.cpp` (the decision,
once per loop), `src/cluster/nav_core.cpp` (`picturePriorityTick`, tier 1), `src/car/engine_temps*.hpp` and
`src/cluster/video/temps_card.hpp` (tier 3). Tests: `test_picture_priority`, `test_engine_temps`, `test_temps_card`.
