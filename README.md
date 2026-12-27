<h1 align="center">
  <img src="docs/readme/banner.svg" width="100%" alt="NBT-AAD — Native Android Auto for NBT Evo and iDrive 6">
</h1>

<p align="center">
  <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/releases/latest"><img alt="Latest GitHub release" src="https://img.shields.io/github/v/release/Sq00ky/Supra-iDrive6-Android-Auto?label=release&amp;color=dc432e"></a>
  <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/releases"><img alt="Total release asset downloads" src="https://img.shields.io/github/downloads/Sq00ky/Supra-iDrive6-Android-Auto/total?color=16786d"></a>
  <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/graphs/contributors"><img alt="GitHub contributors" src="https://img.shields.io/github/contributors/Sq00ky/Supra-iDrive6-Android-Auto?color=286394"></a>
  <a href="LICENSE.md"><img alt="PolyForm Noncommercial license" src="https://img.shields.io/badge/license-PolyForm%20Noncommercial-4b5261"></a>
</p>

<p align="center">
  <a href="#in-the-car">Features</a> ·
  <a href="#compatibility">Compatibility</a> ·
  <a href="#getting-started">Install &amp; update</a> ·
  <a href="#troubleshooting">Troubleshooting</a> ·
  <a href="#architecture">Architecture</a> ·
  <a href="#contributing">Contribute</a>
</p>

**NBT-AAD runs Android Auto directly on the factory NBT Evo head unit.** Open it from **Media/Radio** and use the iDrive controller, touchscreen and car microphone. No MMI box, dongle or extra phone app is needed.

Ronnie started with wireless projection on the Toyota GR Supra (J29). The project grew from rotary controls and Bluetooth audio into a native iDrive app. On compatible cars, you can now follow a map in the instrument cluster while music fills the centre display, or switch to turn guidance on the windscreen.

<p align="center">
  <a href="docs/readme/supra-map.webp"><img width="37%" src="docs/readme/supra-map.webp" alt="Google Maps in the J29 Supra instrument cluster behind the steering wheel"></a>
  <a href="docs/readme/temperatures.webp"><img width="21%" src="docs/readme/temperatures.webp" alt="Supra cluster showing oil, coolant and outside temperatures in Fahrenheit"></a>
  <a href="docs/readme/f36-hud.jpg"><img width="37%" src="docs/readme/f36-hud.jpg" alt="BMW F36 head-up display showing an upcoming roundabout"></a>
  <br>
  <sub>Supra <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/232#issuecomment-7465792663">cluster map</a> and <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/494#issuecomment-7783497990">temperatures</a> by Sq00ky · <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/303#issuecomment-7097469921">BMW F36 HUD</a> by charly313</sub>
</p>

> **NBT-AAD is free.** Get official builds from [GitHub Releases](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/releases). Do not pay a reseller. See the [license and bundling terms](#credits-and-license).

## Overview

I'm a believer of humans writing things, but this is well beyond my skillset, so I (me, Ronnie) am writing this (the words on the page you're reading). I'm not a C-dev, but I do know these things can be done... So... This repository contains code for the J29 Toyota Supra to run Android Auto natively on the NBT Evo head unit. Yeah, talk about a big one. I'll preface it with this: Big screw you to all the companies who have profited for **years** on MMI units. You could have drove innovation, yet you chose to implement a "just good enough" solution to get people to bite. Okay, now that that's out of the way...

## In the car

### Android Auto and iDrive

<p align="center">
  <img src="docs/readme/dashboard.webp" width="100%" alt="Android Auto split view with Google Maps, iDrive radio artwork and the Entertainment volume bar">
  <br>
  <sub>Captured directly from the head unit by sabifa in <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/379">PR #379</a>.</sub>
</p>

- **Control the screen.** Rotate, tilt or press the controller, pinch to zoom on supported touchscreens, or use the car microphone for voice commands. Hold **BACK** for 2.5 seconds to return to iDrive. Android Auto can step aside for the reversing camera.
- **Keep the factory controls.** Touch a BMW favourite key to preview its saved action over Android Auto. Press it to run the action. In **Settings → Screen & controls**, hide the preview bar, adjust display density or assign controller buttons to functions such as play/pause and voice assistant.
- **Listen through the car.** Choose Bluetooth or native audio, adjust how navigation prompts mix with music, and see which volume you’re changing. Enable the [iDrive radio tile](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/366) to see DAB/FM station, track and artwork data when available.

### Instrument cluster and head-up display

Choose a mode in **Android Auto → Settings → Cluster & HUD**. The instrument cluster (KOMBI) and head-up display (HUD) have different capabilities across vehicles.

| To see | Choose |
| --- | --- |
| **Turn arrows** | Set **Cluster map profile → Off**, choose your layout under **HUD profiles** and enable **Show navigation in HUD/gauge cluster**. Supported layouts show distance, street names, lanes and junctions. |
| **A second map** | Select **Cluster map profile → Automatic** or a matching vehicle profile. Google Maps can send an independent map while another app fills the centre display. |
| **Now playing** | Under **Cluster panel**, choose a song title or a media card with Minimal or Square art styling. The card normally yields to an active route. You can also show the day and time when music stops. |
| **Vehicle temperatures** | Enable **Temperatures instead of map** for oil, coolant and outside readings in °C or °F. A missing or stale value appears as `--`. |

**Enabling a map profile turns off separate turn arrows in [v1.9.133](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/releases/tag/v1.9.133).** The media card and temperatures need an active Android Auto session and a QNX Screen map profile such as J29 or G30. While either occupies the map area, use the centre display or voice prompts for directions. See [how the cluster chooses what to show](milestone-7/docs/cluster-picture.md).

<details>
<summary><strong>Watch a G30 HUD map demo and explore F30 lane guidance</strong></summary>

<p align="center">
  <img src="docs/readme/g30-hud.gif" width="400" alt="Video moving from the G30 centre screen to the independent map projected onto the windscreen">
  <br>
  <sub>BMW G30 development build by ryseek · <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/226#issuecomment-7143619425">Full HUD video</a> · <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/226">Cluster map video</a></sub>
</p>

<p align="center">
  <img src="docs/readme/f30-hud.jpg" width="480" alt="Ten F30 6WA HUD photos showing distance, lane recommendations, exits, turns and roundabouts">
  <br>
  <sub>BMW F30 LCI with 6WA · Photos by sabifa in <a href="https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/420">PR #420</a> · <a href="milestone-7/docs/hud-preview/README.md">Renderer artwork sheets</a></sub>
</p>

More in-car demonstrations show [BMW favourite keys on a G30](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/222#issuecomment-6907435719) and the [optional Wi-Fi to USB prompt](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/419).

</details>

<details>
<summary><strong>Vehicle sensors and steering-wheel media controls</strong></summary>

The head unit can supply the phone with a GPS fix and satellite count. **Use Phone GPS** switches the location source. Wheel speed, gear and parking-brake signals depend on what the car reports. They feed Android Auto’s [sensor channels](milestone-7/readme.md#features).

On the J29, roll the steering-wheel thumbwheel to open the [now-playing list](milestone-7/readme.md#now-playing-list-on-the-cluster-j29-nbt_kombi_list). Select **Previous** or **Next** to skip. The title is display-only. A [G31 owner](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/472) confirmed the list with `NBT_KOMBI_LIST=1` on an Ethernet KOMBI.

</details>

## Compatibility

Check **Navigation → Settings → Position and software version → Software version** against the [community firmware list](requirements.md#confirmed-working-versions). These reports apply to specific vehicles and builds. Check cluster and HUD support separately from the centre display.

| Status | Tested setups and limits |
| --- | --- |
| **Confirmed** | **NBT Evo projection** · The firmware list includes J29 Supras, multiple BMW F/G models, the i3 and MINI F54. |
| **Confirmed** | **J29 Supra** · [Cluster and HUD arrows](milestone-7/readme.md#turn-arrows-in-the-cluster-and-hud-j29), [cluster map](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/releases/tag/v1.9.131), media card and temperatures. HUD map playback remains unverified. |
| **Confirmed** | **BMW F30 / F15 with 6WA** · [F30 HUD guidance](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/420) and [F15 cluster and HUD arrows](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/303) on tested layouts. |
| **Confirmed** | **BMW G30 IC High** · [Cluster and HUD maps](milestone-7/src/cluster/video/README.md#output-contract-and-validation) on earlier builds with the reference car. Other firmware and the unified build need retesting. |
| **Experimental** | **Wi-Fi Direct or wired USB** · [Owner reports](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/139) vary by hardware and coding. **Android Auto over USB** selects cable-only operation. |
| **Experimental** | **Rolls-Royce IC High and F-series 6WB HUD maps** · [Simulator-tested profiles](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/232). The F-series HUD bitmap path cannot show the media or temperature cards. |
| **Experimental** | **Wheel speed, gear and parking brake** · Implemented, with limited in-car validation. Manual gearbox values are unknown. |
| **Unsupported** | **Dedicated F-series 6WB arrow driver in v1.9.133** · The [separate test build](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/468) is outside this release. |
| **Unsupported** | **Bench setups, retrofits and ID4/ID5 conversions** · The author cannot provide support or guarantee compatibility, even where individual owners report success. |

### A Note on Bench Setups & Retrofits

I cannot provide support for bench setups. I cannot provide support for retrofits. I cannot guarantee hardware compatibility. I'm not familiar enough with 4 -> 6, or 5 -> 6, and cannot verify the hardware will work. I need to test on things I have easy access to, and I just don't have that hardware.
I went through maybe 60-90 rounds of testing on my real car, and I cannot do that with you remotely.

## Getting started

> **Use at your own risk.** The software comes as is, without warranty. The author accepts no responsibility for changes you make or damage to your device. A wrong command or file replacement can disable the head unit. Recovery may require Toyota or BMW to reflash and virginize it. Keep the car parked and awake, back up files and verify paths before making changes. Check camera and warning behaviour on your car before relying on it. [Some owners report display conflicts.](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/68)

1. **Check the hardware.** Start with an NBT Evo iDrive 6 head unit, [compatible coding](coding-requirements.md) and an Android Auto phone. Standard wireless setup uses Bluetooth, a Wi-Fi antenna and the car’s CarPlay hotspot. [Wi-Fi Direct and USB](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/170#issuecomment-6774767045) are alternatives on suitable hardware.
2. **Choose an installation method.** See [self-service or manual installation](install.md) and the [latest release](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/releases/latest). Manual installs need root SSH access, a computer with an SSH client, an OBD-to-ENET cable and a FAT32/exFAT USB drive. Wi-Fi and Bluetooth OBD adapters cannot replace the ENET cable. [NBTApps](https://github.com/tom-pryor/nbtapps) users can install the packaged app through its catalogue.
3. **Pair and launch.** Remove AAIDrive to avoid conflicts. Pair with **Phone** and **Audio** enabled and **Apps** unchecked. Open **Media/Radio → Android Auto → Start Android Auto**. Allow time for the first connection.

**For a manual install**, use `nbt-aad`, `kombi-player` and the contents of `Releases.zip` from the same release. Keep the inner text and image ZIPs compressed. Older instructions mention a separate `pf_aa` download. [v1.9.133 includes the firewall tool](milestone-7/src/pf_aa_embed.cpp) in the daemon. Follow the [built-in firewall checks](install.md#built-in-firewall-checks) before restarting. A failed automatic rule installation can [disable the packet filter](milestone-7/src/main.cpp#L2796-L2804).

| Maintenance | Guide |
| --- | --- |
| Update | [Manual update](updating.md) or update in NBTApps. **Force Stop** first. Move loaded files aside before replacing them to avoid a crash. |
| Roll back | [Restore the previous files](updating.md#something-went-wrong-roll-back). Keep the backups until you verify the new build. |
| Disable or uninstall | [Disable the app or remove its menu entry](milestone-7/readme.md#turning-things-off--uninstalling). This leaves daemon files and settings behind. Review [packet-filter behaviour](milestone-7/readme.md#phone-joins-the-wi-fi-but-no-picture) separately. **Uninstall PF Rules** switches the running filter off. |

## Troubleshooting

<details>
<summary><strong>Stuck on Connecting or missing /dev/btspp0</strong></summary>

Enable Bluetooth audio on both the phone and iDrive. Forget the pairing and reconnect with **Apps** unchecked so the companion app releases the serial connection. Turn off the phone hotspot. Check the [Bluetooth and coding checklist](coding-requirements.md) before changing any coding.

</details>

<details>
<summary><strong>Blank cluster, missing arrows or unreadable maps</strong></summary>

Check for a matching `kombi-player` and an active Android Auto session. On the J29, diagnostic mode alone can leave the cluster blank. End factory guidance before testing. For arrows, turn the map profile off. For small text, try **Settings → Screen & controls → Display density (DPI)**. Leaving Settings after a change restarts the daemon.

</details>

<details>
<summary><strong>Audio, microphone, camera or connection problems</strong></summary>

Start with the [troubleshooting guide](milestone-7/readme.md#troubleshooting). To collect evidence, enable **Settings → Diagnostics → Save logs to USB**, reproduce the issue while parked and save `nbt-aad.log` and `nbt-aad-app.log` before restarting. See [log locations](milestone-7/readme.md#logs) and [how to capture the centre display](milestone-7/readme.md#screenshot-of-the-display).

</details>

## Architecture

The phone sends the main display and, when available, a second H.264 stream. The QNX daemon handles the session, input and audio. A separate player decodes the second stream in hardware so the instrument cluster can show its own view.

![The iDrive app and phone communicate with nbt-aad, which handles the main screen and vehicle interfaces and feeds a separate map stream to kombi-player.](docs/readme/architecture.svg)

<details>
<summary><strong>Source tree, build requirements and tests</strong></summary>

| Location | Responsibility |
| --- | --- |
| [milestone-7/src](milestone-7/src/) | Daemon, Bluetooth setup, Wi-Fi and USB transports, Android Auto protocol, main display and input. |
| [rhmiapp](milestone-7/rhmiapp/) | Native iDrive menu, translations, settings and session controls. [plugin](milestone-7/plugin/) is the legacy integration. |
| [cluster](milestone-7/src/cluster/) · [video](milestone-7/src/cluster/video/) | SOME/IP guidance, MOST HUD terminals, vehicle profiles, player supervision and picture-in-picture output. |
| [car](milestone-7/src/car/) · [most](milestone-7/src/most/) | Controller input, GPS, temperature readings and vehicle messages. |
| [audio](milestone-7/src/audio/) · [radio](milestone-7/src/radio/) | Audio routing, microphone, prompt mixing and radio metadata. |
| [tests](milestone-7/tests/) · [docs](milestone-7/docs/) | Host regressions, fixtures, HUD artwork and validation notes. |
| [tools/nbtpkg](tools/nbtpkg/) | Release packaging for NBTApps. |

Build for **QNX SDP 6.5 / ARMv7LE** with a licensed toolchain and the required head-unit libraries. See [build and test prerequisites](milestone-7/readme.md#building-and-tests) and the [Docker build wrapper](build.sh). The author cannot vouch for archived Momentics downloads. Isolate untrusted toolchains in a VM.

```sh
# Cross-build with the QNX toolchain
make -C milestone-7 all

# Host regressions with Linux g++
make -C milestone-7 check
```

See the [protocol walkthrough](milestone-7/readme.md#how-it-works), [cluster video tests](milestone-7/tests/cluster_video/README.md) and [RHMI menu validation](milestone-7/docs/rhmi-menu-validation.md). Emulator and host results do not establish in-car compatibility.

</details>

## Contributing

- **Report a problem.** [Search existing issues](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues) first. Include vehicle, year, firmware, cluster, HUD, build, connection type and steps to reproduce. Remove VINs, credentials and private locations from logs and photos.
- **Confirm a vehicle.** Submit a pull request against [requirements.md](requirements.md) with your exact firmware and model. Describe which displays and controls you tested.
- **Share a change.** Keep pull requests focused and distinguish host tests, emulator checks and real-car results. Include screenshots or a short demo for visible changes.

## Credits and license

Created by **Ronnie (nanaisu / [Sq00ky](https://github.com/Sq00ky))**. The [iDrive About screen](milestone-7/rhmiapp/make_db.py) credits houssems, tom-pryor, dn00, sabifa, ryanriccio1, pstryju, owenashurst, BobW5, DreckSoft, FreZZZeR, LeongKY and ryseek. Thanks to [all contributors](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/graphs/contributors) and everyone testing in their cars.

**[PolyForm Noncommercial License 1.0.0](LICENSE.md)** · `SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0`

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

Keep the license terms or their URL and required notices with redistributed copies. Run `./nbt-aad --license` for the embedded terms. See also the [third-party notices](milestone-7/readme.md#third-party-code).

**Selling NBT-AAD or bundling it with anything sold is prohibited.** TurboCode is the only bundler authorized by the author, in recognition of free SSH unlocks and guidance on native integration. If someone charged you for NBT-AAD, [report the seller](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues) with [supporting evidence](WALL-OF-SHAME.md).

Android Auto is a trademark of Google LLC. BMW, iDrive, MINI, Toyota and GR Supra belong to their respective owners. This independent project has no affiliation with or endorsement from those companies.

## Feeling Generous?

I don't charge for this project, I don't charge for deployments, if this has helped you and you're feeling generous, here's my paypal: https://paypal.me/banananaisu
Please do not feel obligated to send me anything. I've had a couple people ask, if it makes you feel better, you can buy me a drink. I like Red Wine & Bourbon :) My goal in this was never to make any money. It is to provide a cheap/low cost solution so we don't have to deal with MMI products & don't have to deal with people selling native Android Auto integrations.
