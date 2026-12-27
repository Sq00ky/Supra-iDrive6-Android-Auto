# NBT-AAD: native wireless Android Auto for NBT Evo (ID6) head units

**BMW Favorite Keys:** native 1–8 previews over Android Auto, a visibility toggle,
ambient/preset/custom colours, matching volume colour and an Android Auto menu icon.
See [features, implementation, validation and update/restore instructions](FAVOURITE-KEYS.md).

Wireless Android Auto running natively on the BMW NBT Evo ID6 head unit, as fitted to the Toyota GR Supra (J29)
and several BMWs. A daemon on the head unit (`/opt/aa/nbt-aad`) speaks the Android Auto protocol directly. A native
iDrive app (`NbtAad`) adds an **Android Auto** entry to the Media/Radio menu. You don't need a dongle, a phone-side
companion app, developer mode, or "Start head unit server". iDrive's own binaries are not patched or hooked.

**Version:** daemon `v1.8.47-gesture3`, iDrive app `rhmiapp-22` (Fork F, the main tree), plus the fixes in [FIXES.md](FIXES.md). This folder is milestone-7.

> **v1.9.134 / rhmiapp-109: Supra turn arrows in the HUD with the cluster map, music after the Assistant without
> dropouts, USB logging without stutter, MENU opens iDrive cleanly, BMW G-series HUD profile, 48 kHz option, volume bar
> styles, Bluetooth auto-source option, Polish texts.**
> - **Toyota Supra (J29): the Android Auto map in the cluster and the turn arrows in the HUD at the same time** (#514,
>   ryseek): Cluster map profile **Toyota Supra (J29)**, **Show navigation in HUD/gauge cluster** ticked and HUD
>   navigation on in iDrive. Also: the map comes back when the factory navigation releases the cluster or the cluster
>   asks for it again (#471); F-series 6WB HUD map data goes out in batches with stale updates dropped, so less lag
>   (#450); `NBT_CLUSTER_ROUTE_ONLY=1` shows the map only during a route (off by default, #452).
> - **Music after a Google Assistant session no longer drops out** (native audio, #516, araemo): each media start holds
>   until about 350 ms is queued (`NBT_BROWSER_MEDIA_PREROLL_MS`, `0` = only the old 60 ms pre-roll) and the
>   deferred-ack window is 16 frames (`NBT_AA_MAX_UNACKED`, was 10), so music starts about 0.3 s later. Log:
>   `[Browser] media start cushion: ..`.
> - **Entertainment audio at 48 kHz** (Settings > Audio, off by default, #515, araemo): native audio only; the
>   Entertainment input opens at 48000 Hz and the phone's media plays without resampling, with a catch-up instead of
>   drift correction. `NBT_BROWSER_ENT_RATE=44100|48000` wins. Start-up line `[Browser] Entertainment input rate: ..`.
> - **Save logs to USB no longer stalls audio or video** (#511, araemo): lines go to RAM first and one background thread
>   copies them to the stick every 2 s. A restart appends to `nbt-aad.log` instead of starting fresh (only the 5 MB
>   limit rotates); `[Log] queue full` says when lines were dropped.
> - **MENU opens iDrive** (#504, Pitros): with **MENU key opens iDrive** on, the blank "Connected via Wi-Fi" screen
>   after MENU is much rarer and shorter.
> - **HUD profile BMW G-series** (Settings > Cluster & HUD > HUD profiles, `NBT_CLUSTER=g30`, #493, JannoPP): the same
>   turn arrows as the Supra, and the now playing list in the cluster / HUD on by default (#472). **G Series/Supra** is
>   now called **Toyota Supra (J29)**; it still saves `j29`, so nothing changes for anyone who picked it.
> - **Volume bar style** (Settings > Screen & controls, #507, Piciu713): **With labels (BMW style)**, the default, names
>   the audio channel in the iDrive language; **Classic (AA style)** is the compact overlay without labels.
> - **Automatically switch audio source to Bluetooth when Android Auto connects** (Settings > Audio, ticked = as before,
>   #506, Piciu713): untick it to keep FM playing when Android Auto starts; calls and choosing Bluetooth by hand still
>   work. `NBT_BT_AUTO_SOURCE=0|1` wins.
> - **Polish texts** corrected; the Car manufacturer page, Auto, Disable Favorites Bar and the cluster list's
>   Previous / Next follow the iDrive language (#505, Piciu713).
> - Run together on a J29 as v1.9.134-prs1 with no problems reported; most were also driven by their authors (F30,
>   F31, G30).
>
> **v1.9.133 / rhmiapp-108: temperatures page in the cluster, cluster picture priority, Display density and
> Controller buttons pages, favourite-key and car-screen fixes.**
> - **Temperatures instead of map** (Settings > Cluster & HUD > Cluster panel): engine oil, coolant and outside
>   temperature on the cluster, in large figures with a bar each; blue = cold, orange = hot, red = very hot, `--` = no
>   value. **Temperatures in Fahrenheit** switches the unit (Celsius by default). Read from the car's own MOST data the
>   way the head unit's firmware reads it (05/00 fkt CB8 coolant + oil, 71/00 fkt 256 outside), only while ticked;
>   needs a Cluster map profile and an Android Auto session, like the media card. `NBT_KOMBI_TEMPS=1|0`,
>   `NBT_KOMBI_TEMPS_UNIT=C|F`.
> - **Who gets the cluster picture**, highest first: the factory navigation (an iDrive route) and any other program
>   drawing on the cluster (nbt-aad steps back for both), the temperatures page, Android Auto navigation (a route), the
>   media card. **Media card before navigation** swaps the last two (`NBT_KOMBI_CARD_FIRST=1`). A harmless window the
>   car itself keeps on the cluster can be named in `NBT_KOMBI_IGNORE_WINDOWS` (ids, comma separated). How to use each
>   tier: [docs/cluster-picture.md](docs/cluster-picture.md). With a Cluster map profile the HUD shows no turn
>   directions (the map player owns the cluster's guidance); set the profile to Off for arrows in the cluster and HUD.
> - **Display density (DPI) page** (Settings > Screen & controls): value line, **Type a value** (iDrive's number
>   speller, digits only), +1 / +5 / +10, -1 / -5 / -10, Reset to default; saved as `vid-dpi`, `NBT_VID_DPI` still
>   wins (#453, #122).
> - **Controller buttons page** (Settings > Screen & controls, #474): pick a function, then press the button that should
>   do it. iDrive first opens that button's own screen (the page says so), then the page comes back with Saved.
>   Standard / ID4 layout rows; MENU and BACK stay Home and Back; `NBT_KEY_<SLOT>` in nbt-aad.env wins.
> - **Every Settings control restarts nbt-aad on the way out**, Cluster panel / media card / map profile / DPI included.
> - **Favourite keys over Android Auto**: a favourite that opens an iDrive screen makes Android Auto step aside at once
>   (was ~1 s), also when Android Auto came on screen while a favourite key was held (it did not step aside at all).
> - **Driving-mode / DSC display**: Android Auto waits up to 15 s for it instead of stepping aside (#400, #113).
> - **iDrive's Media/Radio screen right after nbt-aad's own audio-source request** is not a car screen: state 13 is put
>   back once instead of stepping aside (#466, #426; `NBT_AA_OWN_SOURCE=0` = old behaviour).
> - **Context 2026** (untitled Bluetooth notice on the i3 HMI) kept like 1013 (#418; `NBT_AA_CAR_KEEP` overrides).
> - **Mic uplink AGC**: quiet car-mic speech raised to -20 dBFS rms with a limiter and gate (#386, #277, #469;
>   `NBT_MIC_AGC=0 NBT_MIC_GAIN=0` = old path, `[Mic] uplink gain:` at start).
> - **Car refuses the Bluetooth link while the phone has Bluetooth audio off**: the status names the phone's Audio
>   setting (text 342) instead of coding (#480).
> - **Cluster map profile without its player** no longer takes the factory guidance graph (#448, #452, #287).
> - **6WA profiles** show the route's departure at 0 m like the factory navigation (#275, #347).
> - **`[Settings]` lines at the top of every nbt-aad log**: the `NBT_` variables it started with (passwords masked, VIN
>   shortened) and every menu choice in the settings folder, so an attached log says how the car is set up.
> - Docs: install remount path (#153), DPI / map zoom / wide-panel troubleshooting (#230, #46), NBT_KOMBI_LIST (#472),
>   the cluster picture tiers.
> - Car-tested on a J29 as v1.9.133-temps4 (temperatures page, DPI number speller, favourite keys).
>
> **v1.9.132 / rhmiapp-107 (pre-release): cluster panel (day and time, media card), Settings submenus.**
> - **Cluster panel** (Settings > Cluster & HUD > Cluster panel): the day and time in the cluster when no song plays,
>   in the car's local time (MOST E0/01 fkt 515; QNX itself runs on UTC); a **media card** instead of the map while
>   music plays and no route is up (needs a Cluster map profile), style Minimal or Square art (264 px art).
> - The card keeps through track skips (2 s grace for the phone's brief "stopped"), and no longer makes the router
>   cycle the cluster's video focus every 10 s (map flashing over the card).
> - Titles in Japanese, Chinese, Korean, Arabic, Persian, Hebrew, Cyrillic, Greek, Thai... drawn from the head unit's
>   own fonts (Arabic joined, right-to-left lines right-aligned); `AA_CLUSTER_CARD_FONTS faces=N` in the log names
>   them, `NBT_CARD_FONTS` overrides the list. Emoji are left out instead of '?'.
> - The J29 HUD no longer shows the captured route's right-turn arrow while the cluster map runs
>   (`NBT_KOMBI_PIP_ARROW=1` brings the old graph back).
> - **Settings** split into Connection, Audio, Screen & controls, Cluster & HUD and Diagnostics; leaving Settings
>   after a change still restarts nbt-aad once.
> - Host-tested and built; the clock, card, menu and fonts ran on a J29 (84928a2); the skip fix, the 264 px art and
>   the HUD arrow are not car-tested yet.
> - **#466** (@araemo): iDrive opens its Media/Radio screen 200-450 ms after nbt-aad asks for its own audio source
>   (`audioconn -b 0x1d0`, e.g. after every Assistant answer). That screen no longer makes Android Auto step aside -
>   state 13 goes straight back. `NBT_AA_OWN_SOURCE=0` restores the old behaviour.
>
> **v1.9.131 / rhmiapp-106: the Android Auto map in the instrument cluster (and HUD).**
> - **#232** (@ryseek): Google Maps' second map (the phone's cluster display) is decoded in hardware and shown in the
>   cluster's navigation area over the factory picture-in-picture link. Settings **Cluster map profile**: Off,
>   Automatic, Toyota Supra (J29), BMW G30, Rolls-Royce IC High HUD, BMW F-series 6WB HUD (two layouts). Details in
>   [src/cluster/video/README.md](src/cluster/video/README.md).
> - Car-tested on a J29 (NBTevo_T21424I): the map shows at 460x237 in the cluster with the **ignition fully on**. In
>   diagnostic mode (ignition without READY) the cluster accepts the session and asks for the picture but keeps its
>   video input off, so it stays blank there. Also checked against the J29 cluster firmware 006_001_002 in HMIEmu.
> - The Makefile creates its object folders with cmd.exe too (the Windows SDP host has no `mkdir -p`).
>
> **v1.9.130 / rhmiapp-105: iDrive radio in the Android Auto media tile (opt-in), USB offer popup (opt-in),
> `--screenshot`, Stop/Restart during start-up, radio and Bluetooth pages no longer pull Android Auto off the screen.**
> - **#366** (@sabifa): the iDrive radio (DAB and FM, station, text and art) as a source in Android Auto's media tile.
>   Opt-in: Settings **Show iDrive radio in Android Auto** or `NBT_RADIO_TILE=1`. Review fixes: the tile is not
>   "playing" while USB / Bluetooth plays; channel 18 is advertised only when the tile attached.
> - **#331** (@Pitros, #234): the FM page iDrive raises when the tuner follows a station (523, 1325) no longer makes
>   Android Auto step aside; iDrive goes straight back to it. **#426**: the same for the `Bluetooth: <phone>` notice
>   (context 1013) NBTevo_K shows after the phone's SPP request; `NBT_AA_CAR_KEEP` lists such contexts.
> - **#419** (@supermegamau): `NBT_USB_OFFER=1` offers a switch to USB with a knob push while on Wi-Fi (opt-in).
> - **#401** (@FreZZZeR): Stop and Restart work while nbt-aad is still starting; Restart restarts even when the
>   daemon's pid cannot be verified.
> - **#379** (@sabifa): `nbt-aad --screenshot > shot.png` captures the head unit display.
> - **#427** (@adziusmaster): the phone closing Bluetooth after accepting Wi-Fi counts as joining in handshake mode 0.
>   **#374** (@sabifa): `NBT_USB_LOG_KEEP` keeps more than one old USB log. **#435** (@ashefi): long right-to-left
>   titles in the J29 cluster list are cut at their end.
> - Host-tested (132) and built; the radio tile was driven on an F30 with DAB, the rest by the PR authors.
>
> **v1.9.129 / rhmiapp-104: 6WA HUD guidance like the iDrive navigation, F30 HUD artwork, HUD fixes.**
> - **#420** (@sabifa): on the F30's HUD (default `6wa` profile, picture field measured at 126x77) the guidance follows
>   the factory navigation: a far view the whole way, BMW's junction views and the lanes on the approach, the near
>   view at 10 s / 100 m. Only the profile it was driven on takes it; `6wa-f15` / `6wa-f30` keep their look. A refused
>   batch of the new handles turns the far view and lanes off for the run instead of stopping the HUD guidance.
> - **#318 / #317** (@FreZZZeR): unified F30 artwork (arrows, 60 px roundabouts, centred exit captions, night colours)
>   on the 126x77 field where #420's look is not active (`6wa-f30`, or after #420's fallback). `NBT_HUD_GLYPHS=0`
>   still brings back the old arrow; other profiles keep the roundabout junction view; batches stay at 32 calls
>   except for the opt-in lanes / hides / glyphs.
> - **#346** (@FreZZZeR): the native speed bars are hidden on verified compact 6WA terminals, and put back when
>   Android Auto's frame goes off, the terminal leaves or nbt-aad stops.
> - **#422** (@LeongKY): a late ImageGetSize refusal no longer stops the HUD. **#392** (@FreZZZeR): a replaced queued
>   text keeps its reply ordering.
> - Host-tested; the 6WA changes were driven on F30s by their authors, not on this release build.
>
> **v1.9.128 / rhmiapp-104: cluster list back to J29-only, thumb wheel fixed on F-series (#431).**
> - v1.9.127 started the now-playing cluster list on every car. On F-series the KOMBI is on MOST, the list never
>   connects, and it still took every thumb-wheel turn and press: the wheel did nothing until `NBT_KOMBI_LIST=0`.
> - The wheel now belongs to the list only after the KOMBI accepted its instance, and goes back after three refusals
>   (root cause and fix by @sabifa in #431).
> - Without `NBT_KOMBI_LIST` the list is on only for a J29 Supra (Toyota head unit, cluster profile `j29`); other cars
>   need `NBT_KOMBI_LIST=1`. `NBT_KOMBI_LIST=0` still turns it off on the Supra. Remove a workaround
>   `NBT_KOMBI_LIST=0` line once on this release if you like; it is harmless.
>
> **v1.9.127 / rhmiapp-104: v1.9.126 plus the cluster list on by default, Night Vision, English Restart iDrive text.**
> - v1.9.126 was tagged but never released; this is the release that carries it (everything below under v1.9.126).
> - **Now-playing list on the cluster / HUD is on by default** (was `NBT_KOMBI_LIST=1` only; car-tested on the Supra
>   as kl4). `NBT_KOMBI_LIST=0` in `nbt-aad.env` turns it off. The thumb wheel press binding (C31) and the wheel log
>   follow the same setting; the list still only pops up when the wheel rolls (`NBT_KOMBI_LIST_SHOW_ON_TRACK=0`).
> - **#412**: Night Vision (iDrive context 835, G31) is a camera view by default, so Android Auto steps aside for it
>   like the reverse / Top View cameras. Default `NBT_AA_CAMERA_CTX` is now `692,1023,835`; if you added
>   `NBT_AA_CAMERA_CTX=835` by hand, remove it (setting it replaces the whole list and drops 1023).
> - Settings -> Diagnostics -> Restart iDrive showed the German text ("iDrive neu starten") in English and every untranslated
>   language; it reads "Restart iDrive" again.
>
> **v1.9.126 / rhmiapp-103: calls over Bluetooth, Settings -> Restart iDrive.**
> - **#385**: Android Auto never carries call audio - a call is Bluetooth HFP between the phone and the car - and the
>   phone only sets that up when the service discovery response announces the car's Bluetooth adapter. Every session
>   sent no Bluetooth channel (`BT channel: none`), so calls stayed on the handset. The adapter address is now read from
>   the head unit itself (`/var/opt/conn/bdaddr.txt`, named by `Bluetooth.BT_ADDR_FILE` in `pss_config.cfg`), and
>   `BluetoothPairingRequest` is answered with `already_paired`, so HFP comes up. `NBT_BT_ADDR` and
>   `<data dir>/bt-addr` still override it.
> - **Settings -> Diagnostics -> Restart iDrive**: two presses (so it cannot happen by accident), refused while the car is in R or a
>   driving gear and while a software update is running; nbt-aad is stopped cleanly first, then the unit runs its own
>   `OnOffDSICommander ecureset`. The head unit only: [docs/idrive-reboot.md](docs/idrive-reboot.md).
>
> **v1.9.122 / rhmiapp-99: iDrive freeze with other iDrive apps, every script on the 6WA HUD, Settings restart.**
> - Supersedes the v1.9.121-pr370 test build (#370 only), which was published without an NBTApps package.
> - **#370** (@alabalag1, #364): the iDrive app's daemon probe no longer waits up to 200 ms on iDrive's shared plugin
>   threads (one non-blocking socket; driver actions still wait); `slow status tick` / `slow ... handler` log lines.
> - **#372** (@JongChane, #358): 6WA street names and idle text keep every script with no ASCII form; refused text
>   falls back to ASCII. Settings "Extended character set in HUD" (default on, flag `hud-ascii` when off) replaces
>   "Cyrillic street names in HUD" (`hud-cyrillic` no longer read); `NBT_HUD_UNICODE`, `NBT_HUD_STREET_MAX`.
> - Settings: every control restarts nbt-aad on leaving Settings when it changed (song title, gesture mute, nav prompt
>   mix, HUD profile, favourites bar added).
> - `nbt-aad.env`: 63 settings passed (was 15).
>
> **v1.9.120 / rhmiapp-97: NBTApps install fix, wireless connect fix, BMW F15 HUD profile, Turkish, log privacy.**
> - **#332**: dropped 8 orphaned textIdModels (230-237 -> texts 301-308, the old favourites submenu) that every language
>   lacked; the NBTApps installer refused the release. `tests/test_text_ids.py` now fails `make check` on any missing text.
> - **F15 HUD profile** (@LeongKY, #326): opt-in `F-Series (6WA-F15)` under HUD profiles, plus `tools/hudprobe`.
>   `NBT_MFL_WHEEL_FALLBACK=0` no longer counts as on.
> - **HUD late answers** (@sabifa, #316): a cold cluster's late answers no longer turn the arrows off.
> - **Turkish** texts (@Deepblow0, #320).
> - **Wireless connect after a slow join** (#341): listener sockets are close-on-exec (a long-lived child such as
>   `sloginfo -w` kept 5277 bound, so re-creating the listener failed until a restart); 20 s for the phone's connect
>   after Bluetooth closes (`NBT_WIFI_JOIN_WAIT_S`, was 8 s); the re-pair hint only after 3 failed joins in a row.
> - **Log privacy** (#324): GPS position, full phone Bluetooth address, raw DSI payloads, raw Bluetooth handshake
>   bytes and per-frame Android Auto lines only with `NBT_VERBOSE=1` (which now needs a real 1/on).
>
> **v1.9.117 / rhmiapp-94: native audio media controls, nav prompts on their own channel, volume pill labels.**
> - **Nav prompts in native audio** play on the car's nav prompt channel again while Android Auto music plays
>   (navigation volume; the car mutes the music for the prompt). **Nav prompts mixed into Music** (Settings, off by
>   default; `NBT_SPEECH_OWN_CHANNEL`) keeps them in the music mix with the music ducked, the v1.9.78-v1.9.116 way.
> - **Head-unit previous / next buttons** (MOST 15/0C fkt `C07`: `01` previous, `02` next) are AA media keys in native
>   audio, defaults of `NBT_MFL_NEXT` / `NBT_MFL_PREV`, behind Native Functionality Media Controls Restore (car-tested, J29).
> - **Thumb-wheel press on BMW F-series** (#299): with no Ethernet KOMBI on the network, the row comes from the wheel's
>   last notch (`C30` below `7f` = Next title, above = Previous title, within 4 s).
> - **Two-finger gesture** (gesture camera, #163): next track in native audio, read with a receive-only capture of the
>   camera's UDP 30567 PDUs. **Switch 2 Finger Gesture to Mute** (Settings, off by default; `NBT_GESTURE_SKIP`) for cars
>   where iDrive mutes on two fingers. `NBT_GESTURE_SNIFF=0` / `NBT_GESTURE_IF`.
> - **PTT long press** starts the Google Assistant by default (`NBT_PTT_ASSISTANT=0` turns it off).
> - **Volume pill** (@sabifa, #278): iDrive-style bar naming the volume (Entertainment / Navigation / Phone call).
> - Settings (@FreZZZeR, #305): Car manufacturer -> Auto no longer toggles Cyrillic (action 421/426), and the saved
>   Favorites bar state shows on entry. @FreZZZeR added to the About contributors.
>
> **v1.9.116 / rhmiapp-93: song title in the cluster, native-audio track list behind one setting.**
> - **Song title in gauge cluster** (PR #288, @bejusxd, opt-in): while no turn is shown, the song the phone plays is
>   shown in the cluster's navigation area. Which way follows the **Gauge cluster** setting:
>   - `6wa` (BMW F-series, MOST HUDTerminal): the 6WA's street line (PR #288).
>   - `j29` (Toyota GR Supra, Ethernet SOME/IP KOMBI): the title as the road name of a guidance panel of our own, with
>     no arrow and no distance (direction 0, car-verified on the J29). It also shows in the HUD. A real Android Auto
>     turn replaces it; it is cancelled when playback stops. Tuning: `NBT_KOMBI_MEDIA_DIR`, `_DIST`, `_UNIT`,
>     `_CHARS`, and the search mode `NBT_KOMBI_MEDIA_CYCLE=dir|unit`.
>   - `6wb`: no driver yet, nothing is shown.
>   `NBT_KOMBI_MEDIA` belongs to this feature.
> - **Native Functionality Media Controls Restore (beta)** (the old "Media Controls for LCI Steering Wheels") now also
>   turns on, in native audio mode, the Android Auto track title in the J29 cluster's track list and the thumb-wheel
>   press on Previous / Next title (branch `feat/native-audio-kombi-media`, car-confirmed). Its env override is
>   `NBT_KOMBI_TRACKS` (was `NBT_KOMBI_MEDIA`, now PR #288's).
> - The Android Auto row says "Waiting for Bluetooth device" while no phone is connected over Bluetooth: the car's
>   device list is now always read (it was only with `NBT_BT_TRACE=1`).
> - "Android Auto over USB" is no longer marked beta.
>
> **v1.9.115 / rhmiapp-92: the Android Auto row says what to fix, in order.** While waiting for a phone the row
> picks the first that applies:
> 1. "Car refused phone: see coding-requirements.md (GitHub)": 5 ServiceRequestErrors in a row (the car turning the
>    phone's Android Auto link down). Reset when the car accepts a link or a session starts. When the phone's service
>    list, read at that moment, has no Bluetooth audio link to the car (`A2DP_SOURCE(0)`), the row says "Car refused
>    phone: turn on Bluetooth audio (Audio)" instead and the log prints the same in one line: the car refuses the link
>    while the phone's Audio is off, which is a phone/iDrive setting, not coding (#480).
> 2. "Phone not on Wi-Fi: forget phone in car, pair again": the phone took the Wi-Fi details and has not connected
>    20 s later (working phones connect within 14 s). Shown over "Connecting to the phone..." while it keeps retrying.
>    "No Bluetooth link: forget phone in car, pair again": on Bluetooth for 90 s without opening the link.
> 3. "No usable Wi-Fi in car: use USB": no CarPlay hotspot config, or Use WiFi Direct Network with no address on wfd0.
> 4. "Can't use WiFi Direct: set SSID name manually": Wi-Fi Direct is up and the passphrase is fine, but the group
>    name was not found (`NBT_WFD_SSID=DIRECT-...` in nbt-aad.env pins it).
> 5. "Waiting for Bluetooth device": no phone connected over Bluetooth (the car's device list is now always read;
>    before, only with `NBT_BT_TRACE=1`, so the row stayed on "Waiting: CarPlay Wi-Fi").
>
> The row and its hint are refreshed every second (they used to change only with the menu state). Hungarian
> translations (PR #291).
>
> **v1.9.114-status / rhmiapp-89-status: Gesture Control after a move to NBTApps, the favourite bar in nbt-aad only,
> and a status row that says why the phone is stuck.**
> - Gesture Control under Android Auto (issue #281): the touch controller's learned address (`touch-peer`) is kept in
>   the data dir, which for an NBTApps install is `/var/opt/nbtapp/data/com.github.sq00ky.android-auto`. A car moved
>   from a hand install had none there, so gestures were swallowed until the screen was touched once. A package
>   install now takes `/var/opt/aa/touch-peer` and copies it over.
> - The favourite bar's files (`favourite-bar.disabled`, `-colour`, `-custom`) and the Car manufacturer choice
>   (`vehicle`) were always at `/var/opt/aa`, which nothing creates on a fresh NBTApps install. They now live in the
>   install's data dir (unchanged on a hand install; a car moved to NBTApps sets them again once).
> - The favourite bar is built into nbt-aad only: the `nbt-aa-favourites` helper, its launch from `/opt/aa` and
>   `NBT_FAVOURITE_INPROC=0` are gone; the favourites updater ships nbt-aad and the plugin and keeps an old helper in
>   its backup.
> - The Android Auto row's waiting text names the network nbt-aad really offers ("Waiting for phone on Wi-Fi Direct"
>   with Use WiFi Direct Network on a CarPlay car, where it used to say "CarPlay Wi-Fi"), and says why a phone is stuck:
>   "No Bluetooth link: forget phone in car, pair again" (the phone is connected over Bluetooth but has not opened the
>   Android Auto link for 90 s), "Phone not on Wi-Fi: forget phone in car, pair again" (it took the Wi-Fi details and
>   never joined; shown for 10 minutes or until a session starts), and "Car refused phone: see coding-requirements.md
>   (GitHub)" (5 ServiceRequestErrors in a row, the car turning the link down; the log line points there too). The
>   daemon writes these to `/dev/shmem/nbt-aad-hint` ("net|hint", `src/status_hint.hpp`), next to the unchanged
>   `/dev/shmem/nbt-aad-status`, so an older iDrive app is not confused by a newer daemon.
>
> **v1.9.88-autors / rhmiapp-68-autors: Settings changes apply at once.** The app notes every Settings
> checkbox when the Settings page opens and compares when you go back to the Android Auto main page (Start / Force Stop
> / Restart / Settings / About). If any checkbox changed and nbt-aad is running, it restarts nbt-aad, the same as the
> Restart row, so no manual Restart is needed. A box ticked and unticked again counts as no change. Left another way (a
> hard key), the check happens the next time the main page shows. A running phone session drops and reconnects.
> `nbt-aad.env` edits are not watched. `NBT_SETTINGS_RESTART=0` turns it off. App log: `settings changed (...) ->
> restarting nbt-aad`. Confirmed on the J29: three restarts, phone back on wireless Android Auto in 4.5-6 s each.
>
> **v1.9.94-wfdssid: the Wi-Fi Direct group name from the car's connection manager.** In DIRECT mode, when the
> head unit's files, `ifconfig` and mwud give no group name (Y24073J: no ssid line, mwud refuses with errno 261),
> nbt-aad asks the car's connection manager for its stored group (`getPersistedGroupList`, `DIRECT-xx-<name>`) and
> offers that, also with the car's own `WFDPass.conf` (before, only the own-passphrase path asked it). Asked again at
> most every 30 s until it answers, then kept. The "wireless Android Auto is unavailable" line now says what is
> missing: the passphrase, the group name, or both. `NBT_WFD_SSID` still pins a name.
>
> **v1.9.93-wfdpass3 / rhmiapp-69-wfdpass (test build): Use WiFi Direct Network (own password).** Not every car has
> a usable `/var/opt/conn/WFDPass.conf`, and the group's passphrase cannot be read anywhere else. With **Use WiFi
> Direct Network (own password)** ticked (or `NBT_ALT_WIFI=DIRECT`) and no usable `WFDPass.conf` (missing, empty or
> not decodable), nbt-aad sets the passphrase itself through the car's own connection manager
> (`Wlan_ConnMngr_WFD_disable`, then `Wlan_ConnMngr_WFD_enable` with the car's own group name and our passphrase) and
> offers the phone exactly that. The group name stays the car's (`DIRECT-03-<brand><last5>`, read from the connection
> manager; the car refuses any other name). The passphrase is random, generated once and kept in
> `/var/opt/aa/wfd-own-pass` (`NBT_WFD_PASS` pins one; 8..63 characters, no quotes, `;`, `\` or braces). The car's
> `WFDPass.conf` is left alone, and a reboot gives the car its own group back until nbt-aad starts again. A car with a
> usable `WFDPass.conf` is left alone and offered that passphrase as before. `NBT_WFD_OWN_PASS`: unset/`auto` = only
> without a usable file, `1` = always (to test it on a car that has the file; stops after 3 failed tries there),
> `0` = never. A watch (`NBT_WFD_WATCH_S`, default 20 s, `0` = off) logs whether the car takes the group back
> (Wi-Fi Direct off, the group set up again, another name, a rewritten `WFDPass.conf`) and then sets ours again before
> the next phone link, never during a session. Log: `[WfdOwn] ...` lines.

> **v1.9.64-navset: navigation settings on the Settings page.** The cluster/HUD checkbox is now **Show navigation in
> HUD/gauge cluster** (same flag file, `/var/opt/aa/kombi-nav`). A new **Show directions at any distance** checkbox
> (`/var/opt/aa/kombi-nav-anydist`) shows the next maneuver as soon as the phone reports it, instead of only inside
> the last mile / the last seconds - `NBT_KOMBI_NAV_APPROACH` and `NBT_KOMBI_NAV_APPROACH_MI` still win. A new
> **Version** row opens a page with the daemon build (the `NBT-AAD-VERSION=` tag scanned out of `/opt/aa/nbt-aad`, so
> it is right even while the daemon is stopped) and the iDrive app's own version.
>
> **v1.9.65-nolog: "Disable logging (performance test)" checkbox** (`/var/opt/aa/no-log`). Silences both sides for
> the measurement: the daemon sends stdout/stderr to `/dev/null` and stops the RAM and USB logs, and the iDrive app
> returns from `alog()` before formatting, so nothing reaches the app log or slog. `NBT_NO_LOG=1` in `nbt-aad.env`
> wins over the checkbox. The `--pf-*` / `--license` one-shot commands keep their output. The printf call sites still
> run - this removes the I/O, not the formatting - so it answers "does writing the log cost anything", not "are the
> printf calls free".
>
> **v1.9.91-sppreq3 (v1.9.89-sppreq car-tested on the J29; v1.9.90 counts only the phone's SPP requests, keeps the schedule's short steps through a hold, and a handshake-failure bounce always registers again; v1.9.91 adds the hold setting and cap and always registers after a deregister): no Bluetooth re-registration while the phone is asking for the link.** The periodic re-registration no longer runs then.
> A phone that sent a ServiceRequest in the last 30 s is connected and already sees the service, and Android Auto
> retries every ~5 s by itself; re-registering only removed the service under it. The request informs are now
> watched on every car (Toyota too, also with `NBT_SPP_DIRECTION=0`), read-only. A deregister answered with
> GapErrorCode 5 is followed by the register as before; when that answers 5 too (250 of 250 logged rounds), both
> codes are logged and no "use Restart" warning is printed (what 5 means there is not known). `NBT_SPP_REREG_HOLD_S`
> sets the hold (default 30 s, 0 = none); during a continuous hold one re-registration still runs every 60 s, so a
> phone that keeps being refused does not switch the recovery off. The hint after refused links no longer blames Bluetooth audio (a Z Fold8 was refused
> with A2DP connected and the security check passed): it points at the phone's functions in iDrive and re-pairing.
>
> **v1.9.92-usbfix: a phone nbt-aad switched to Android Auto itself is no longer reset at start-up.** With the phone
> already plugged in when nbt-aad starts (boot, Restart, a settings change), nbt-aad switches it to accessory mode;
> a fast phone (Samsung S25, 0.5 s) came back inside the 1 s start window and was taken for one left in accessory
> mode by an earlier run and reset. The phone then attached twice and its Android Auto session never started, three
> tries, then "unplug and replug". Present since v1.9.26 (the start-up reset). Now an accessory that appears after
> nbt-aad's own switch is never reset; one that really was there before still is. Sessions on the same plug-in are
> retried 5 s and then 10 s apart (was 3 s) and a reset is followed by 5 s of quiet (was 3 s), so the phone has
> given up on the failed session first. Every `[UsbAccessory]` / `[UsbDirect]` line now carries the seconds since
> boot, and the accessory line says why it is or is not reset.
> Log: `accessory 18d1:2d00 at usb0.2.0 (interface 0): switched by nbt-aad 0.48 s ago: no reset`.
> Log: `[Wireless] ... not re-registering the service under it`, `held for 60 s while the phone keeps asking: one
> re-registration anyway`, `deregister answered 5 and register answered 5`.

> **v1.8.73-wfd: `NBT_ALT_WIFI` (experiment, off): the Wi-Fi Direct group instead of the CarPlay hotspot.**
> Cars without the CarPlay licence have no usable `iap2.cfg`, so they were told "no Wi-Fi hotspot config" and wireless
> Android Auto never started. They do run the Marvell Wi-Fi Direct group `wfd0` whenever Miracast is coded
> (`wifi, mira`): Connectivity starts it at boot (`NetworkingService_wfd0.autogo = yes`), SSID `DIRECT-03-` + VIN,
> group owner 172.16.222.1, DHCP .100-.110. Its WPA2 passphrase is stored in `/var/opt/conn/WFDPass.conf` as 20 hex
> chars: the passphrase XORed with the hard-coded key `NBTEvo0715` (`CWifiSecurity::encDecyrptPsk` in `Connectivity`),
> then hex - so the file itself is not the password and typing it fails. `NBT_ALT_WIFI=DIRECT` offers that group
> instead of the CarPlay AP and nothing else; `CARPLAY` is the old behaviour (hotspot only); `BOTH` (**the default
> since v1.8.78**) offers the CarPlay hotspot first - the path that is car-verified wherever it exists - and falls back
> to the DIRECT group once the phone has taken the hotspot details twice without connecting. A car with no hotspot
> config has none, so `BOTH` is DIRECT-only there, with no env line at all. The group's name is `"DIRECT-03-"` +
> the head unit's own accessory name without spaces. It is read from `NBT_WFD_SSID` if set, else `ifconfig wfd0`, else
> `mwud` on 127.0.0.1:9096, else the car's iAP2 configs (`iap2.cfg [accessory] name=` - `Toyota51807` on a J29,
> `BMW 34567` in the factory BMW config - and `iap2_Wifi.cfg` carries `SSID=<name> CarPlay`), else Connectivity's WLAN
> persistency, which can hold the group SSID itself, otherwise the `<name> CarPlay` pair, otherwise (cars without any
> CarPlay config) the device name sitting directly before the encrypted passphrase. On a J29 `ifconfig` prints
> no `ssid` line and mwud does not answer on 9096, so the config/persistency rungs are what work there; pin
> `NBT_WFD_SSID` if the phone shows a different group. The decoded passphrase is printed in the log, once per value, so it can be typed into a phone's Wi-Fi settings
> to join the group by hand. Log: `[Wireless] Wi-Fi source: ...`, `[Wireless] Wi-Fi Direct AP: ssid=...`.
>
> **v1.8.42-stability / rhmiapp-20 (not car-verified):** after a tester's head unit reset 5 times in a row
> (phone ending every session right after setup, `audioconn` requests piling up until memory ran out; fixed in
> v1.8.41-routeguard): the phone's `ByeByeRequest` is answered with `ByeByeResponse` and ends the session at once
> (logged with its reason); three sessions in a row that end within 15 s print a hint to fetch the phone's logcat;
> session, `audioconn` and shutdown lines carry uptime timestamps (same clock as the iDrive app log) and every shutdown
> step is timed; Force Stop waits 10 s (was 6 s) before SIGKILL. **"Start with the car" bootloop guard:** after 3
> autostarts within 15 minutes (cold boots, so only when something resets the unit) the next boot skips the autostart
> (`start with the car: SKIPPED by the bootloop guard`); menu Start, a clean daemon exit or 10 minutes of uptime reset
> it (`/var/opt/aa/bootguard`).
>
> **rhmiapp-32-bootguard:** the guard also counts boots while the head unit's clock is unset (1980 at boot on many
> cars, issue #84); before, those boots were never counted and the guard could not trip. The iDrive app also resets it
> once it has stayed up 5 minutes after starting with the car.
>
> **v1.9.11-cameras / rhmiapp-35-cameras (not car-verified):** the volume overlay steps aside with Android Auto (in
> v1.9.08 it kept surface 1280 up, so the reverse camera stayed under the picture). iDrive screens the car opens by
> itself - the camera button, Side View / Top View / 360, the safety and driver-assistance button, Check Control - now
> make Android Auto step aside and stay aside until the Android Auto entry is chosen: when iDrive leaves the blank state
> or takes its focus and the daemon saw no driver input (knob, controller keys, steering-wheel volume / voice, a
> driving-mode or DSC change) in that time, the car did it. `NBT_AA_CAR_ASIDE=0` turns that off. The DSC / DTC button
> (`driving.DSCActive`) steps aside for iDrive's own display and comes back, like a driving-mode change, with the same
> "Show driving mode changes" box. Every `hmi.graphicalContext` change is logged, so the camera and safety screens'
> ids can be learned from a car log.
>
> **v1.9.12-osdoff:** the volume overlay is OFF by default again; `NBT_VOL_OSD=1` turns it on. To be drawn at all its
> window has to be LayerManager surface 1280, the Android Auto picture's own surface, and on some cars it takes that
> surface over: a black screen with only the volume pill, and the PDC / camera view stays under Android Auto.
>
> **v1.9.13-osdon:** the volume overlay is on by default again; `NBT_VOL_OSD=0` turns it off (needed on cars where it
> takes surface 1280 over, e.g. the G30 above).
>
> **v1.9.14-osdorder (not car-verified):** the volume overlay window is created only after the current decoder context
> has sent 30 frames, so mm-renderer's own `winid=1280` window always exists first, and it is taken down and recreated
> whenever the decoder context is rebuilt (reconnects). A volume level from before the overlay existed no longer shows
> it at once. Log: `[VolOsd] video running (decoder context N, M frames): creating the overlay after it`.
>
> **v1.9.15-osdcam (not car-verified):** reverse camera broken after the volume pill had been shown once (G30, log 3:
> reverse fine for a whole drive, broken right after the first volume change). LayerManager gives surface 1280 to the
> newest window with that id that has drawn, so the pill's window took the surface over and `LayerManagerControl set
> surface 1280 visibility 0` hid the pill instead of the picture. Now, once the pill has been drawn, stepping aside
> (reverse, park assist, camera views, MENU, ...) also closes the decoder context (the picture goes with mm-renderer's
> window) and removes the overlay window; coming back builds a new context and asks the phone for a keyframe, the same
> path as coming back from CarPlay. Sessions where the pill never appeared are unchanged. Log:
> `[VolOsd] overlay was drawn, so it holds surface 1280: closing the video ...` and
> `[Main] back to Android Auto after iDrive (overlay had surface 1280): rebuilding the decoder context`.
>
> **v1.9.16-idr (not car-verified):** v1.9.15 fixed the reverse camera on the G30, but the picture came back grey,
> jittery and in wrong colours: the rebuilt decoder got the phone's running stream of P-frames with no keyframe. Now the
> phone is told it lost the screen (video focus UNFOCUSED) when the decoder is closed, FOCUSED on the way back makes it
> restart with SPS/PPS + IDR, and frames are held until that IDR arrives. No keyframe within 2 s: focus off/on again
> (twice); after 6 s frames pass anyway. Log: `[VideoManager] keyframe after the decoder rebuild (N frames ... dropped)`,
> `[Main] picture back after the decoder rebuild (N ms)`.
>
> **v1.9.17-mmrwin (experiment, opt-in `NBT_MMR_WIN_HIDE=1`):** keeps the decoder open when Android Auto steps aside after
> the pill was drawn. mm-renderer's output window joins our window group `cpvideogrp<pid>`, so our Screen context gets
> its handle in a SCREEN_EVENT_CREATE (event numbers read from the unit's libscreen.so); stepping aside sets that window
> VISIBLE 0 at z -1000 and coming back restores the values read before. Without the flag, or when no window was seen, the
> v1.9.16 close-and-rebuild runs. The events are logged either way: `[VideoManager] screen event 1 (create) window ...
> id '1280'`. Open question for the car run: whether Screen visibility on that window clears the camera (on this unit the
> video may be drawn by LayerManager, which only follows surface 1280).
>
> **v1.9.18-osd1281 (car-verified on the Supra 2026-11-05; first probed with `tools/osd1281probe`):** the volume
> pill is LayerManager surface **1281** of its own instead of sharing the picture's surface 1280. LayerManagerService
> creates the surface for a window whose id string is a number on its first post and binds the window to it (decompiled
> 2026-11-05, probe on the Supra the same day). While Android Auto is shown the layer's order is `0x501,0x500`: on this
> unit the FIRST surface of a layer's list is drawn on top (`1280,1281` left the pill under the video). The hide order
> `0x100` holds neither, so the pill always leaves with the picture: the decoder stays open on every step-aside, and the
> v1.9.14-v1.9.17 workarounds are gone (overlay created after 30 frames and rebuilt with the decoder, decoder
> close/rebuild + keyframe wait, `NBT_MMR_WIN_HIDE`, which is now ignored). This removes the black screen with only the
> pill, Android Auto staying over the reverse camera, and the grey picture after reverse. The first two-surface order is
> read back; if LayerManagerControl did not take it, the plain order is put back and the pill stays off for that run.
> Log: `[VolOsd] LayerManager surface 1281 ready`, `[VolOsd] Android Auto layer render order is now 1281, 1280`.
> Also new: after 5 refused Bluetooth link requests in a row (`ServiceRequestError`) the daemon says why the car refuses
> them (it only accepts the phone's link while that phone's Bluetooth audio is connected) and logs the phone's services.
>
> **rhmiapp-36-overlays (not car-verified): "Show iDrive warnings" rebuilt on hmi.graphicalContext.** Any iDrive screen
> that comes up on its own over Android Auto (no knob / key / volume / touch input behind it) makes Android Auto step
> aside on the next status poll (about 0.3-1.3 s), whether or not iDrive took our state 13. Check Control (context 681,
> `LT_ScrollLabel_CCM_Details`), collision warnings, climate, 360 camera, safety menus, driver profile, notices all count;
> no per-model list. While it is up nothing re-holds state 13. When iDrive has been back on the screen it showed under
> Android Auto (or on our state 13 / menu 10) for 2 s, Android Auto comes back once; a 681/20 flip-flop does not count.
> If it closes onto another screen, the driver went on in iDrive and the Android Auto entry brings it back.
> `NBT_AA_WARN_IGNORE=<ctx>,<ctx>` in nbt-aad.env lists contexts that never cause a step-aside (screens Android Auto
> already shows: messages, calls, now playing). Previously only widgets named `*popup*` counted, and only while state 13
> was visible, so a CCM waited ~25 s (F31 bench, 2026-11-05). With the box unticked, nothing changes.
> Log: `warnings: iDrive context N came up on its own ...` / `... closed (back on M for 2 s): Android Auto comes back`.
>
> **v1.9.19-safety + rhmiapp-37-safety (not car-verified): the safety button makes Android Auto step aside.** In the
> v1.9.18 test none of four presses did (Supra, 2026-11-05), each for its own reason, all fixed:
> - PDCStatus stays 1 for a while after reversing, and a screen during park assist was left to the park logic although
>   the driver had chosen Android Auto over it (the daemon keeps it up until park assist ends). Once Android Auto is
>   chosen during park assist, park assist no longer owns the screen for the app either, until PDCStatus changes.
> - iDrive's return to our blank state reaches hmi.graphicalContext only as `GFXIDENTIFIER_INVALID` context 50002 (our
>   menu is 50000), so the watch never saw it, and the same safety menu opened a second time looked like no change. Our
>   states now come from their focus notifications. This also makes "back on our state 13 for 2 s: Android Auto comes
>   back" work for the first time: before, a step-aside over the blank state usually ended only through the entry.
> - A knob push 1.4 s earlier counted as the driver opening the screen. The daemon now reports a knob turn or push alone
>   as overlay 5 (MENU / BACK / COM / MEDIA / NAV / MAP / tilt stay 3, other car controls 4), and the app ignores it
>   while iDrive's focus is on our blank state, where iDrive does nothing with either.
> - A screen that holds iDrive's focus over Android Auto for two polls with no driver input now makes it step aside even
>   when the watch let it through (opened while Android Auto was down for park assist, or within 2 s of our own event
>   52). Before, event 52 was re-fired instead; the safety menu refused it for 34 s while the knob drove it unseen.
> - A DSC/DTC step-aside no longer sends iDrive to its main menu (only driving-mode changes were recognised).
>
> Log: `warnings: iDrive context 745 came up on its own ...`, `warnings: iDrive context N holds the focus over Android
> Auto ...`, `park assist on: Android Auto chosen over it ...`.
>
> **v1.9.20-aa1282 + rhmiapp-38-aa1282 (car-verified 2026-11-05 on a GR Supra, Pixel 9 Pro over Wi-Fi): Android Auto
> on a LayerManager surface of its own.** On the car, surface 1282 appeared ~500 ms after the first post, the layer's
> render order read `1281(0x501), 1282(0x502)`, and the driving-mode, park-assist and Toyota Supra Safety screens each
> took the screen and handed it back. CarPlay itself was not used in that run.
> Until v1.9.19 the picture used surface 1280, the factory CarPlay window's (carplay.ini
> `WindowName=1280`): every hide handed CarPlay its regions back, every show re-showed and resized CarPlay's layer
> `0x800d0000`. Now our window and mm-renderer's output window are named **"1282"**, so LayerManager makes surface 1282
> on their first post (the same mechanism as the volume pill's 1281, car-verified 2026-11-05). Shown: layer
> `0x80000000` order `0x502` (`0x501,0x502` with the pill); hidden: `0x100` as before. Surface 1280 and layer
> `0x800d0000` are never written; 1280's visibility is still read to notice CarPlay taking the screen (on the own
> surface only a hidden -> visible change counts, since iDrive may leave it visible after a CarPlay session). The
> context retuned for CarPlay keeps CarPlay's window id `1280`. A show that runs before LayerManager has made 1282 is
> applied again once it exists. The iDrive app's cleanup after a killed daemon hides the daemon's surface (from
> `/dev/shmem/nbt-aad-surface`) and restores CarPlay's regions only for a daemon that shared 1280.
> `NBT_AA_SURFACE=1280` in nbt-aad.env = the shared path of v1.9.19 for a run. Log: `[VideoManager] Android Auto uses
> its own LayerManager surface 1282`, `LayerManager surface 1282 is there (native surface N, ~M ms after ...)`, then
> once, a few seconds into the picture, `LayerManager while Android Auto is shown: ...` with the surface's visibility,
> regions and the layer's render order.
>
> **v1.9.27-mmr118 (not car-verified; issue #118): CarPlay coded but not active.** A software update can remove the
> CarPlay activation and leave `carplay.ini` behind. The head unit then never starts its CarPlay processes, and with
> them the MM-Renderer, the hardware video decoder. Until now `carplay.ini` alone made nbt-aad wait for the head unit's
> MM-Renderer, so the picture stayed black. Now, if no MM-Renderer is running once the head unit has been up 60 s
> (`NBT_MMR_BOOT_S`), nbt-aad starts it itself, as it already did on cars without CarPlay coded. One that is running
> is never started twice, and one that nbt-aad started is stopped when nbt-aad exits. Log: `CarPlay coded, but no
> mm-renderer N s after boot, and CarPlay's own processes (acpd, mdnsd) are not running either ...: starting
> mm-renderer ourselves`, then `[MMR] Started ...` and `mm-renderer reachable after ...`.
>
> **v1.9.28-railhide (not car-verified; includes v1.9.27-mmr118 and PR #80): `NBT_RAIL_HIDE`, more room on the
> rail.** Android Auto alone decides which icons its rail shows (launcher, mic, navigation, media, phone and one slot
> for the last other app); the head unit cannot set how many. What it can do is ask the phone to leave out the status
> block at the top of the rail: `NBT_RAIL_HIDE=all` (or any of `clock,signal,battery`) sets those bits of the
> ServiceDiscoveryResponse `session_configuration`. That leaves the icons more height, for a bigger picture with a
> higher `NBT_VID_DPI`: the 480 rows are 480 x 160 / DPI dp tall, 549 dp at the default 140 but 480 dp at 160, where
> the mic slid under a 4th app icon (tester photo). Some phone versions are said to ignore signal and battery. Off by
> default. Log: `[SDR] NBT_RAIL_HIDE=all: session_configuration 7, ...`.
>
> **rhmiapp-39-settings (not car-verified): the six checkboxes moved to a Settings submenu.** The Android Auto menu is
> now Start Android Auto / Force Stop / Restart, a separator, **Settings** and **About**. The six checkboxes (Start
> automatically, Save logs to USB, MENU key opens iDrive, Show driving mode changes, Show navigation in HUD/gauge cluster, Show
> iDrive warnings) sit on the **Settings** page (`hmiState 14`, `hmiAction` 80, `parentId` 10 so BACK returns to the
> menu), in the same order as before. Nothing else changed: same raActions, same models, same flag files in
> `/var/opt/aa`. Checkboxes on a child page are the normal iDrive pattern (BMW's own `SecurityMenu.xml` has four in
> `hmiState 856` under 854), and the app refreshes the six models each time the page gets the focus, so the ticks are
> right whenever it is opened. While Android Auto is on screen the page counts as our menu, like the menu itself: if
> iDrive lands on it, iDrive is put back on the blank state, and it is never taken for an iDrive warning. Log:
> `settings state 14 focus -> 1`, `settings: six checkbox models refreshed`.
>
> **v1.9.32-pr66 (not car-verified on a Supra; PR #66 by @ryanriccio1, car-verified on his F22 M235i NBTevo_N18032I):
> video profiles and frame rate.** `NBT_VID_RES=1` (800x480) now works: the decoder, insets, DPI and touch all follow
> the canvas, so the phone keeps its UI in the top 800x300 and the panel shows it evenly at x1.6 (softer, but Google
> Maps' 3D buildings run more smoothly). `NBT_VID_RES=3` (1080p) is an experiment: it crashed a 2 GB head unit, and the
> phone only sends 1080p on 5 GHz. `NBT_VID_FPS=30` declares the decoder at 30 fps, the rate the phone actually sends
> over Wi-Fi (it is asked for 30 by default), which was smoother on the F22; `NBT_VID_FPS=60` asks the phone for 60.
> Unset, nothing changes. `NBT_RX_TIMEOUT_S` defaults to 5 s (was 2), so short wireless gaps no longer end the
> session. New log line every 5 s: `[VideoRate] phone frames=N in 5.0 s (30.2 fps), requested=30 fps, decoder 60 fps`.
>
> **v1.9.33-usbset + rhmiapp-40-usb (not car-verified): an Android Auto over USB checkbox.** The Settings page
> has a seventh checkbox that turns on Android Auto over USB (`NBT_USB`, still experimental) without editing
> `nbt-aad.env`. It writes `/var/opt/aa/usb-aa`, which the daemon reads when it starts, so press **Restart** after
> changing it. A set `NBT_USB` in `nbt-aad.env` wins either way (`NBT_USB=0` keeps it off). Daemon log at start:
> `[Main] Android Auto over USB: on (Settings checkbox)`; app log: `menu: Android Auto over USB off -> on ...`.
>
> **v1.9.34-usbdirect (not car-verified): USB direct is on by default.** With Android Auto over USB on (the checkbox
> or `NBT_USB=1`), the phone is now read through io-usb (`NBT_USB_DIRECT`) without setting anything else. The
> checkbox used to leave it on `/dev/oap*`, where TLS records go missing whenever another client reads the node and
> the phone drops the session (issue #132). `NBT_USB_DIRECT=0` goes back to `/dev/oap*`. Daemon log at start:
> `[Main] Android Auto over USB: on (Settings checkbox), through io-usb`.
> **v1.9.34-driverside (not car-verified): `NBT_DRIVER_SIDE` tells Android Auto which side the driver sits on.** It was
> always told left, and still is unless `NBT_DRIVER_SIDE=right` is in `nbt-aad.env`: nothing reads it from the car. Log,
> per connection: `[SDR] driver's side: right (NBT_DRIVER_SIDE)`.
>
> **v1.9.61-kombimedia (title and thumb-wheel press confirmed on the car, GR Supra, 2026-11-10;
> off unless `NBT_KOMBI_TRACKS=1` is in `nbt-aad.env`): the Android Auto
> track title in the instrument cluster's track list (GR Supra).** With the phone's music on the car's own audio source
> (Use Native Audio), the list the thumb wheel brings up - Previous title / the track / Next title - kept showing the
> last Bluetooth track. iDrive re-sends that list to the KOMBI on every thumb-wheel step (SOME/IP service `0xB00E`, the
> sibling of the route-guidance service, same host and port), so a title sent on our own schedule would be overwritten
> exactly when the driver looks. The daemon therefore listens to iDrive's own requests to the KOMBI on `vlan73` (a
> receive-only BPF tap, the way `tcpdump` sees them; nothing is hooked or patched) while Android Auto is playing, and
> answers each of iDrive's lists with the same list whose middle row names a text model of our own holding the
> phone's song title. iDrive's own text models are never written (it remembers which one holds which Bluetooth title),
> the handle and the list are taken from what iDrive just sent, and any other list is left alone. A new title while
> the list is up is sent at once. Not in Bluetooth audio mode, where the car shows the phone's track itself. Car
> findings behind it (2026-11-10): the capture decoded in `src/cluster/ric_list.hpp`, and `tools/ricprobe` changing
> each row from a second connection. Log: `[KombiMedia] track title in the cluster list: on ...`,
> `[KombiMedia] iDrive's track list seen: handle 0x64, ...`, `[KombiMedia] cluster list: '<title>' ...`,
> `[KombiMedia] the KOMBI did not take the title: ...`. v1.9.58 never saw a packet on the car: it checked each BPF
> record's header against `sizeof(struct bpf_hdr)` (20) where the kernel writes 18 bytes, so every record was dropped.
> v1.9.59 takes the length from the record (host-tested now) and says what the capture sees:
> `[KombiMedia] the capture works: first packet to the KOMBI seen`, or after 30 s without one
> `[KombiMedia] no packet to the KOMBI seen on vlan73 ...`. v1.9.59 on the car: the capture works, the KOMBI answers
> E_OK to our text, list and commit, and the display keeps iDrive's title - a list from a second client is not what
> the cluster draws. v1.9.60 therefore does the one thing `tools/ricprobe` showed on the display: the title is
> written into the text model iDrive's own list names for the middle row (mode `slot`, the default), when the title
> changes rather than when the driver looks. iDrive remembers that model as the text of its last Bluetooth track,
> so that one track shows the last Android Auto title if it comes back over Bluetooth before the head unit restarts.
> `NBT_KOMBI_TRACKS_MODE=list` is the v1.9.59 way, now with iDrive's three value frames replayed after the list.
> v1.9.60 on the car (2026-11-10): the list shows the Android Auto title and follows every skip.
> v1.9.61: pressing the thumb wheel on "Previous title" / "Next title" skips on the phone. iDrive's own skip from that
> list goes to its Bluetooth player, which is not what is playing. Each of iDrive's groups to the KOMBI carries the
> list's cursor (value model `0x71`: row 0 or row 2, the track's own row is not selectable), so a press of the wheel
> (MOST 15/02 fkt `C31`) is turned into Android's previous / next key for the row the cursor is on - only while the list
> was already on the display for 300 ms, so the press that brings the list up skips nothing. The wheel's rotation is not
> mapped to anything: it moves iDrive's cursor. Needs "Native Functionality Media Controls Restore" like the skip buttons.
> `NBT_KOMBI_TRACKS_PRESS=0` turns it off, `=<fkt[:value]>` names another function. Log:
> `[Media] thumb-wheel next track -> AA key 87`, or `[KombiMedia] thumb-wheel press: nothing sent (<why>)`.
> v1.9.61 on the car (2026-11-10): eight presses on "Next title" and four on "Previous title" each skipped on the
> phone, and the list showed the new title.
>
> **v1.9.57-cpcompat + rhmiapp-54-cpcompat (CarPlay fixes from v1.9.48-v1.9.50, good feedback from the #156 testers;
> the checkbox confirmed on the car on this build): Settings checkbox "CarPlay compatibility", off by default.** For cars that use
> the factory CarPlay as well as Android Auto. Ticked (applies at the next Start / Restart):
> - CarPlay taking the screen while an Android phone is still connected ends the Android Auto session and stops
>   nbt-aad (the Android Auto entry starts it again), instead of handing CarPlay our decoder context.
> - The factory CarPlay decoder context `cpvideoctx<pid>` is no longer destroyed when an Android phone connects: it is
>   stopped and its input / outputs detached (its PPS objects logged first), and rebuilt from that snapshot when
>   Android Auto is done. The factory creates it only once per boot, so destroying it left CarPlay without a picture
>   until the head unit restarted.
> - After a hand-over CarPlay's window is top-level instead of a child of nbt-aad's hidden window.
>
> Unticked, all three behave as before. `NBT_CP_COMPAT=1` / `0` in `nbt-aad.env` overrides the checkbox, and
> `NBT_CP_YIELD`, `NBT_CP_PURGE`, `NBT_CP_WINGRP` (`1` / `0`) still override it for one fix each. Log at start:
> `[CarPlay] CarPlay compatibility: ...`; then `CarPlay's decoder context cpvideoctx<pid> detached, not destroyed`,
> `... re-attached (...)` and `Android Auto yields to CarPlay completely`.
>
> **v1.9.56-fixes-panel + rhmiapp-53-edrive-fixes (connects on a GR Supra, NBTevo_T21424I; the individual fixes below
> are not car-verified):** v1.9.54-panel and v1.9.53-fixes (with rhmiapp-51-edrive) in one build, without the
> handshake-clock change that v1.9.53 / v1.9.55 carried. With it (v1.9.55) the phone took the Wi-Fi details and never
> connected on that car; the same build without it connects. Why is not known.
>
> **v1.9.54-panel (not car-verified; issue #169): a car without CarPlay takes its screen size from the display.**
> With no `carplay.ini` (CarPlay never coded) the screen was the 1280x480 default, so on a larger panel Android Auto
> filled only the top-left part of the screen. The display size from LayerManager (`get screen 0`), until now used only
> to enlarge a smaller coded CarPlay picture, is used in that case too. Log:
> `[Car] ... screen 1440x540 (display size (no carplay.ini))`; `(default)` there means LayerManager gave no size.
> `NBT_SCREEN=<w>x<h>` still overrides. The vehicle name has no second source and stays Toyota without `carplay.ini`:
> `NBT_VEHICLE=bmw`.
>
> **v1.9.53-fixes + rhmiapp-53-edrive-fixes (not car-verified; includes rhmiapp-51-edrive): fixes from a code review.**
> - **Use Native Audio instead of Bluetooth** did nothing on a car without `/opt/aa/nbt-aad.env`: the iDrive app added
>   `NBT_AUDIO_BT=1` to the daemon's environment in that case, and that setting outranks the checkbox (the log said
>   `audio mode: bt (... from nbt-aad.env)` with no such file). **Native Functionality Media Controls Restore** was dead with
>   it. The app no longer adds it; Bluetooth is still the default.
> - A session whose encrypted stream breaks ends: 16 frames in a row that do not decrypt
>   (`encrypted frames in a row could not be decrypted: the encrypted stream is broken`). Before, only a session that
>   had never decrypted a frame gave up; an established one stayed up and logged every frame.
> - The volume pill no longer comes back right after it hid when the car reported the same level twice.
> - A video frame that had to be dropped (queue full, or the decoder did not take it within 250 ms) is followed by a
>   keyframe request (video focus off, on again 500 ms later; at most once in 10 s, not in a session's first 5 s).
>   Log: `a video frame was dropped: asking the phone for a keyframe`. `NBT_DROP_IDR=0` turns it off.
> - `AP clients ...` looks at the subnet the phone was offered. With Wi-Fi Direct (172.16.222.x) or `NBT_AP_IP` it
>   always said `none in ARP table`.
> - The update guides name the checkbox **Start automatically**, as the menu does.
>
> **rhmiapp-51-edrive (not car-verified): Show iDrive warnings steps aside for Max eDRIVE.** iDrive's 'eDRIVE mode'
> screen (context 1534) reports no widget type for Max eDRIVE (`GFXIDENTIFIER_INVALID`), which the warnings watch took
> for iDrive moving between screens and ignored, so Android Auto was put back over it. A titled screen now counts even
> without a widget; untitled ones and Android Auto's own states are still skipped. Battery Control / Auto eDRIVE
> already reported a widget and worked.
>
> **v1.9.45-camctx + rhmiapp-48-camctx (confirmed by two testers on the v1.9.43-camctx build): Android Auto steps aside for the 360 / Top View camera
> opened with the camera button.** It had no signal for it (no reverse, no park-assist value), and the iDrive screen
> watch skipped it because the full-screen camera reports only `GFXIDENTIFIER_INVALID`: the screen hold took it for the
> OPTIONS panel and put Android Auto back over the camera within ~2 s (F-series NBTevo_Y24073J, context 1023, six times
> in one log). Camera contexts (`NBT_AA_CAMERA_CTX`, default `692,1023,835`) now make it step aside like park assist and
> come back when the camera closes. Log: `camera: iDrive camera view (context 1023) is up` in the app log,
> `[Camera] iDrive camera view up: overlay down for the camera` in the daemon log.
>
> **v1.9.44-pfaa + rhmiapp-47-pfaa (car-verified on a GR Supra, NBTevo_T21424I): pf_aa built into nbt-aad and in the iDrive menu.**
> `nbt-aad --pf-install | --pf-check | --pf-uninstall [--load]` is `pf_aa` (1.2) without the separate binary. The
> Settings page gets **Install PF Rules**, **Check PF Rules** and **Uninstall PF Rules** rows that show each step in
> their own text; install / uninstall apply to the running filter at once (`--load`), no restart. pf_aa's output goes
> to the app log. See [Troubleshooting](#troubleshooting).
>
> **v1.9.42-audio-lci + rhmiapp-45-audio-lci (not car-verified): two more Settings checkboxes.** **Use Native Audio
> instead of Bluetooth** (`/var/opt/aa/native-audio`) is browser audio mode from the menu: Android Auto sound comes over
> the Android Auto connection and plays through the car's own audio instead of Bluetooth A2DP. `NBT_AUDIO_MODE` /
> `NBT_AUDIO_BT` in `nbt-aad.env` still win. **Native Functionality Media Controls Restore** (`/var/opt/aa/lci-media`,
> `NBT_LCI_MEDIA=1|0` wins) gates the steering-wheel previous / next from v1.9.38-media: off by default, and still only
> in a non-Bluetooth audio mode. Both are read when the daemon starts, so press **Restart** after changing them. Log:
> `[Main] audio mode: browser (...; Use Native Audio instead of Bluetooth is on)`, `[Media] steering-wheel media keys: on`.
>
> **v1.9.37-gpswfd + rhmiapp-44-gpswfd (not car-verified): Use Phone GPS and Use WiFi Direct Network checkboxes.**
> Two more checkboxes on the Settings page, both off by default and read when the daemon starts, so press **Restart**
> after changing them. **Use Phone GPS** (`/var/opt/aa/phone-gps`, `NBT_PHONE_GPS=1|0` wins) is for cars without the
> navigation antenna: the car's GPS and heading are not read, and Android Auto is not offered the location, compass,
> GPS satellite or accelerometer sensors, so the phone uses its own GPS, compass and motion sensors. Logs:
> `[Main] Use Phone GPS on (Settings checkbox)`, `[SDR] sensors advertised: 3,5,6,7,8,10,13; ... (Use Phone GPS: ...)`.
> **Use WiFi Direct Network** (`/var/opt/aa/wifi-direct`) offers the phone only the car's Wi-Fi Direct group, with no
> CarPlay hotspot fallback: the same as `NBT_ALT_WIFI=DIRECT`. A set `NBT_ALT_WIFI` wins over the checkbox. Log:
> `[Wireless] Wi-Fi source: DIRECT (Use WiFi Direct Network checkbox; NBT_ALT_WIFI=(unset)) ...`.
> **`NBT_ALT_WIFI=BOTH` is gone**: the default is the CarPlay hotspot only again, with no Wi-Fi Direct fallback.
> Cars without the CarPlay hotspot (no CarPlay licence), which got the DIRECT group automatically through BOTH,
> now need **Use WiFi Direct Network** ticked (or `NBT_ALT_WIFI=DIRECT`); the daemon says so in the log.
>
> **v1.9.37-media (not car-verified; issue #51): now playing, and the car's media keys, for the non-Bluetooth audio modes.**
> In browser (and A2I) audio the phone no longer streams over A2DP, so the car gets neither track text nor "next": the
> phone's own media playback channel (12) carries it, and until now the daemon read one varint out of it. The daemon now
> merges 0x8001 (state, app name, position, shuffle/repeat) and 0x8003 (song, artist, album, playlist, duration, album
> art size) - `audio/media_state.hpp`, host-tested - and publishes the result as `state=playing / source= / song= /
> artist= / album= / pos= / dur= / ...` lines in **/dev/shmem/nbt-aad-media**, rewritten in place at most 5 times a
> second and cleared at every session start and end. The control port answers **`media`** (UDP 127.0.0.1:52790, the record
> as the reply) and takes **`media next|prev|playpause|play|pause`** (or `echo next > /dev/shmem/nbt-aad-media.cmd` from the unit's shell, the file is then removed), which send Android's media keys (87, 88, 85, 126,
> 127 - already in our input channel's key list) to the phone. Log: `[Media] <song> - <artist> [playing, Spotify, 57s/214s]`.
> The **steering wheel** buttons are decoded too (`car/mfl.hpp`, MOST 15/02): `NBT_MFL_NEXT`, `NBT_MFL_PREV`,
> `NBT_MFL_PLAYPAUSE` name the function ids (hex) and every function the block carries is logged when it is first seen
> and whenever its value changes (`[MFL] 15/02 fkt=C31 op=C len=1: 01 (changed, #6)`), so a press is never missed by
> sampling and the ids can be read off one drive with no rebuild - the wheel's roller is not documented anywhere, and
> the ids stay unmapped until they are set; the build's defaults (`511:2` next, `511:1` previous) come from J29 logs and are not
> confirmed yet. A value can be part of the mapping (`fkt:value`), because this car's track roller carries both
> directions on one function: it sends `00 -> 02 -> 00` while the button is held and `01` the other way. Without a value,
> any change away from 0 is the press (so `7f` works as well as `01`), back to 0 the release. Keys are only forwarded when the audio mode is
> not Bluetooth (there the car's own AVRCP handling owns them). `media browser probe (NBT_AA_BROWSE=1)`: advertises the
> media browser service (channel 17, descriptor field 11) with an empty config and logs whatever the phone sends there -
> Google's head unit integration guide documents only media playback status, and the 16.1 phone app has no handler for the
> browser service, so the play queue itself is drawn by the phone and is not on the wire. Cleanup after the run: `rm
> /dev/shmem/nbt-aad-media` when going back to an older build.
>
> **v1.9.39-carspeed (not car-verified): the car's wheel speed reaches the phone.** The phone starts this sensor and
> used to get nothing, so it probably read "parked" all the time. It now gets the speed from the car's own MOST traffic
> (nothing is sent on MOST), so parked-only features should close when moving and come back when stopped. `DRIVING_STATUS`
> still stays 0. `NBT_CAR_SPEED=0` turns it off. Daemon log: `[Vehicle] car speed: MOST 05/00 fkt 621 ...` at start,
> `[AASession] >>> Sensor CAR_SPEED event #N` while sending, and `[Vehicle] speed: moving again after ...` with the number
> of zero frames seen, which shows whether the car goes quiet while stopped.
>
> **v1.9.40-rxdeadline (not car-verified): a phone that drops off is noticed on time while the car is moving.** The
> `NBT_RX_TIMEOUT_S` limit is now timed from the last byte the phone sent. Before, anything that woke the session restarted
> the count: car GPS stretched 5 s to about 7-17 s, and car speed stopped it altogether while moving, leaving the last frame on
> screen and refusing reconnects. So a wireless gap that used to survive by accident now ends the session at 5-6 s; raise
> `NBT_RX_TIMEOUT_S` if that happens on a good link. GPS_SATELLITE also keeps its once-a-second timer through those wakes.
>
> **v1.9.41-sensortick (not car-verified): GPS_SATELLITE and a repeated CAR_SPEED of 0 keep to once a second while the phone
> is sending.** A phone frame just before one was due put it off by a whole select tick, so with frames about once a second
> the rate fell to 0.55-0.65 Hz in a host test. select now sleeps no longer than the next one is due.
>
> **v1.9.43-cargear (not car-verified): the car's gear and parking brake reach the phone.** The phone starts both sensors
> and used to get nothing. Both come from the car's own MOST traffic (nothing is sent on MOST), and go out when they change
> and whenever the phone starts the sensor. Gear is `NEUTRAL`, `DRIVE`, `PARK` or `REVERSE`; the iDrive app supplies it until
> the car first reports one. Nothing is assumed before that, so the parking brake is unknown until its first report. Expect
> the phone to stop counting as parked while stopped in D, and Google Maps may end guidance near a destination when you shift
> to P or pull the handbrake. `DRIVING_STATUS` still stays 0. `NBT_CAR_GEAR=0` and `NBT_CAR_PARKING_BRAKE=0` turn them off.
> Daemon log: `[Vehicle] gear: PARK (raw 3, from MOST)`, `[Vehicle] parking brake: on (raw 2)`, `[AASession] >>> Sensor GEAR
> event #N`, `[AASession] >>> Sensor PARKING_BRAKE event #N`.

> NBT-AAD is free of charge. Selling it, or bundling it with anything sold, is not permitted.
> If you paid for it, you were scammed. Official releases are published only at
> https://github.com/Sq00ky/Supra-iDrive6-Android-Auto.

---


> **Fork F (exclusivity), experimental:** daemon `v1.8.8x-exclusive`, iDrive app `rhmiapp-9x`. While Android Auto is on
> screen, the iDrive app holds iDrive on its own blank state (hmiState 13), like iDrive's own CarPlay screen, so knob
> turns, pushes, tilts and touches no longer operate the iDrive menu underneath. BACK stays with Android Auto (iDrive
> is put straight back on the blank state). MENU opens Android Auto's own menu (since v1.8.29 / rhmiapp-14; tick
> **MENU key opens iDrive** to make it leave Android Auto like native CarPlay). OPTION / MEDIA / COM / NAV / MAP are
> handled by iDrive itself and take you to iDrive: Android Auto steps aside; the Android Auto entry brings it back.
> Phone calls are the exception: the call is shown in Android Auto, so when iDrive switches to its own call screen
> Android Auto stays up, and the blank state is taken back once the call ends (CDS `communication.callStatus0/1`).
> `NBT_AA_HOLD=0` in `nbt-aad.env` restores the old behaviour. App log lines: `hold: ...`, `CDS communication...`.
> v1.8.8x / rhmiapp-9x add park assist (iDrive gets the screen for the parking view while `sensors.PDCStatus` is 1,
> `NBT_PDC_ACTIVE` / `NBT_PDC_ACTION=0` override), the MINI round-display defaults, and put iDrive back on the blank
> state when OPTIONS takes its focus. App log: `CDS sensors.PDCStatus ...`; daemon log: `[Park] ...`.
> v1.8.40-sppreg: no more Restart needed when the phone is connected over Bluetooth but never opens the Android Auto
> Bluetooth link (no `/dev/btspp0`; seen on a MINI F60 after a cold start and after the head unit slept). Restart
> worked because it registers the Android Auto Bluetooth service again while the phone is connected; the daemon now
> does that by itself (SppUuidDeregister + SppUuidRegister, no restart) every 5 s for the first 2 minutes without a
> link, then every 30 s; the 2 minutes start again after every link, session or access-point return.
> `NBT_SPP_REREG_S=<s>` sets the short interval, `0` turns it off. Log: `[BluetoothManager] ... re-registering the
> Android Auto Bluetooth service`. Not car-verified yet.
>
> v1.8.39-panel: Android Auto uses the whole display on cars whose CarPlay coding is not full screen. The screen size
> came from the CarPlay coding in `carplay.ini`, which is the factory CarPlay *picture*; on cars coded for the smaller
> CarPlay window (left ~2/3, iDrive split screen on the right) Android Auto filled only that part. The daemon now reads
> the display size from LayerManager (`get screen 0`) and uses it when it is larger than the coded picture (this also
> covers the MINI 1180_480 case). New log line: `[Car] display (LayerManager screen 0): ...`. `NBT_SCREEN=<w>x<h>`
> still overrides. Not car-verified yet.
>
> v1.8.38-btconn: the car's Bluetooth audio source is now requested through the ConnectionMaster (`audioconn -b 0xc7`,
> the one call iDrive makes when Bluetooth audio is picked) instead of the AudioManagement focus form `-b 0x3a 0x1`.
> Car-verified on a MINI F60 (3 of 3 sessions): granted at once and music starts by itself, even from FM radio, where
> the focus form was refused for every retry. `NBT_BT_CONN=0` goes back to the focus form. MINI round display
> (`1180_480` coding): touch x offset -20 by default (taps landed ~20-30 px right of the finger; tester-verified with
> `NBT_TOUCH_OX=-20`, which still overrides).
>
> v1.8.37-cpwindow / rhmiapp-19 (MINI tester feedback, not car-verified yet):
> - With the CarPlay hand-off the screen window "1280" is now created only when an Android Auto phone connects. Created
>   at start it took LayerManager surface 1280 away from the factory CarPlay window (same id), so "Start automatically"
>   + an iPhone first after boot gave a black CarPlay, and after a Force Stop the surface stayed without a window until
>   reboot. Until a phone connects, the daemon no longer touches surface 1280 at all (also not on exit).
> - CarPlay taking the screen while an Android Auto session is still open (both phones connected) now gets the
>   decoder's CarPlay settings at once instead of a zoomed picture: while Android Auto is minimized the daemon checks
>   every 2 s whether iDrive made surface 1280 visible. The Android Auto entry brings Android Auto back (decoder
>   rebuilt, phone asked to restart its stream). `NBT_CP_LIVE_RETUNE=0` disables. Log: `CarPlay took the screen...`,
>   `back to Android Auto after CarPlay`.
> - `audioconn` retries after a refused Bluetooth source are spaced out (5, 7, 9, 11, 12, 12 s instead of every 3 s):
>   a tester saw iDrive's watchdog warn about NBTMediaMainApp during the 3 s burst. `NBT_AUDIOCONN_RETRY_S` sets the
>   first pause, `NBT_AUDIOCONN_RETRIES` (now default 6) the count.
> - Menu checkbox renamed **Start automatically** (it starts the daemon when the head unit boots, not with the
>   ignition). Install the new `NbtAad.xml` and `NbtAad_ALL_Texts.zip`.
>
> v1.8.36-wakefix: ignition off/on within ~10 min (the head unit stays up, only its Wi-Fi access point goes off and on)
> left a running daemon that the phone could no longer reach: it took the Wi-Fi details over Bluetooth but never
> connected, until Force Stop + Start (F31 and Supra reports). The daemon now watches the access point and, when it
> comes back or a phone takes the Wi-Fi details without connecting, runs `pfctl -d` again and re-creates its listening
> socket. Log lines: `[Wireless] ... access point is off`, `[Wireless] ...: 'pfctl -d' returned N`,
> `[TcpServer] listener on port 5277 re-created`. Not car-verified yet.
>
> rhmiapp-18: during a burst of hard keys iDrive can refuse to go back to the blank state for a few seconds; the app
> now keeps retrying (up to 8 times, while keys keep coming and 6 s after) instead of giving up after 3.
>
> v1.8.35-keyhold / rhmiapp-17: every key that goes to the phone (also a short BACK) lets the iDrive app put iDrive
> back on the blank state, so a short BACK after MENU no longer minimizes Android Auto (iDrive's BACK went to its main
> menu, which the app took for a hard key). If iDrive returns to the Android Auto screen by itself while Android Auto is
> minimized (BACK in iDrive), Android Auto comes back instead of a blank screen. No re-hold during a call.
>
> v1.8.34-hardkeys / rhmiapp-16: COM / MEDIA / NAV / MAP behave like MENU: the key goes to Android Auto (dialer,
> media, maps) and iDrive is put back on the blank state, so Android Auto stays on screen (before, a quick burst of
> presses could still minimize it). `NBT_KEY_COM=0` (or `_MEDIA` / `_NAV` / `_MAP`) keeps a key for iDrive only. The
> app change only renames a log line; the daemon alone fixes it.
>
> v1.8.32-cphandoff: Android Auto ⇄ CarPlay switching, from the MINI F56 tester's car-verified scripts, now built in
> (NBT_CP_HANDOFF=0 turns it off). The decoder context is created when an Android Auto phone connects, not at start,
> so an iPhone connecting first after boot keeps the factory CarPlay picture. Once Android Auto took the decoder, the
> factory cannot recreate its own for the rest of the boot and CarPlay plays through ours: 2.5 s (v1.8.33) after an Android Auto
> session ends it gets CarPlay's factory settings (AVC1 at the carplay.ini size, no queue, prefetch 0: no zoomed or
> laggy CarPlay), and the next Android Auto connection rebuilds it and reopens mdev (no black screen after CarPlay).
> When Android Auto is shown, LayerManager layer 0x800d0000 (left hidden and offset by iDrive after CarPlay) is made
> visible and full screen. Force Stop still leaves CarPlay black until the next reboot once Android Auto has run.
>
> v1.8.31-ptt (experimental): the daemon logs the steering-wheel voice button (MOST 15/02 fkt 512, read-only copies,
> `[PTT] voice button released after N ms (short|long press)`). With `NBT_PTT_ASSISTANT=1` a long press (750 ms, the
> same as iDrive uses) also starts the Google Assistant (Android Auto key 84). iDrive still sees the button.
>
> v1.8.30-night / rhmiapp-15: Android Auto's night mode follows the car, like native CarPlay. The iDrive app reads the
> CDS property `vehicle.dayNightChangeOver` and the daemon maps it the way the factory CarPlay service does (2 night,
> 1 day, 0 no change, 3 invalid) and updates the phone whenever it changes. `NBT_NIGHT_MODE=0/1` still forces it.
> Update both (no XML change).
>
> v1.8.29-menukey / rhmiapp-14: MENU while Android Auto is on screen opens Android Auto's menu and iDrive is put back
> on the blank state (before, MENU did both: the phone went home and Android Auto minimized). New checkbox **MENU key
> opens iDrive** (`/var/opt/aa/menu-idrive`): MENU then minimizes Android Auto like native CarPlay and is not sent to the
> phone. Update both, plus `NbtAad.xml` and `NbtAad_ALL_Texts.zip`.
>
> v1.8.28-back2500: holding BACK minimizes Android Auto after 2.5 s (was 5 s). `NBT_BACK_HOLD_MS` still overrides it.
>
> rhmiapp-13: BACK and tilt-left reach iDrive too and pop it from the blank Android Auto state to the app's menu, where
> the knob then drove the menu rows under the picture until the next 1 s poll. The app now puts iDrive back on the
> blank state as soon as the menu gets focus.
>
> v1.8.27-touchport: iDrive touch works again while Android Auto is minimized. The daemon and the HMI share the touch
> UDP port 30567 and the network stack delivers each datagram to only one of them (ours), so iDrive got no touch while
> the daemon ran. The daemon now holds the port only while Android Auto is on screen.
>
> v1.8.26-backheld / rhmiapp-12: while BACK is held the daemon tells the iDrive app (state file overlay field 2), and the
> app stops pulling iDrive back to the blank Android Auto state, which fought the BACK-hold minimize. Update both.
>
> v1.8.25-apcfg: the hotspot password now comes from `iap2.cfg`, not `iap2_Wifi.cfg`. Reverse-engineered from
> `Connectivity`: on every AP config update it rewrites `iap2.cfg` when the SSID or password changed, but only
> rewrites `iap2_Wifi.cfg` when the name, channel or version changed. After the car makes a new hotspot password,
> `iap2_Wifi.cfg` keeps the old one (seen on a BMW). `iap2_Wifi.cfg` is still read as a fallback: if the phone takes
> the Wi-Fi details twice without connecting, the other password is offered. `NBT_AP_CFG` still pins one file.
>
> v1.8.24-reassert: coming back to Android Auto from the iDrive menu or after park assist, the picture is raised again
> 2 s and 5 s later (it could come back black).
>
> v1.8.23-usblog / rhmiapp-10: logs are no longer kept in RAM (`/dev/shmem`). New **Save logs to USB** checkbox in the
> Android Auto menu: when ticked, both logs go to the USB stick that is plugged in (found automatically).
> v1.8.22-btplay (Fork F is now the main tree): Bluetooth music start (issue #9). The Bluetooth source request is retried
> for 30 s instead of ~10 s (`NBT_AUDIOCONN_RETRIES`, default 10). Two opt-in experiments for cars where the request is
> granted but music stays silent until Bluetooth audio is picked in iDrive: `NBT_BT_PLAY=1` (send the Bluetooth
> source's SourceActivity PLAY once the car grants it) and `NBT_BT_CONN=0xc7` (request it through the
> ConnectionMaster like the iDrive HMI). Not car-verified yet.

## Contents

Fixes in this folder: [FIXES.md](FIXES.md).

1. [Features](#features)
2. [Requirements](#requirements)
3. [Install](#install)
4. [Using it](#using-it)
5. [Configuration (`nbt-aad.env`)](#configuration-nbt-aadenv)
6. [Logs](#logs)
7. [Troubleshooting](#troubleshooting)
8. [Other cars: controller setup wizard](#other-cars-controller-setup-wizard)
9. [How it works](#how-it-works)
10. [The iDrive app (rhmiapp/)](#the-idrive-app-rhmiapp)
11. [Building and tests](#building-and-tests)
12. [Source layout](#source-layout)
13. [Known issues and next steps](#known-issues-and-next-steps)
14. [License](#license)

---

## Features

All of these are on by default. Anything that has worked in a car becomes the default, so a working install needs
no settings file.

| Feature | Status |
|---|---|
| Wireless connection (Bluetooth -> the car's own Wi-Fi hotspot -> TCP), hosted by the head unit | Car-verified |
| Video: 1280x480 panel, hardware H.264 decode, crop mode, DPI 140 | Car-verified |
| Touch, including two-finger pinch | Car-verified (Supra); 1440x540 units that split touch messages over several datagrams: fixed in v1.8.4, not yet car-verified |
| iDrive controller: rotate, push, tilt and hard keys sent to the phone (Supra / CCS35up) | Car-verified |
| Media audio over the phone's Bluetooth A2DP link (the car switches to its Bluetooth source automatically) | Car-verified |
| Navigation prompts mixed into the Bluetooth audio | Car-verified |
| "Hey Google" / Assistant using the car's microphone (`Carplay_Siri_1mic` speech scenario) | Car-verified |
| Assistant replies audible (the car's Bluetooth source is requested again when the mic closes) | Car-verified |
| Driving status, night mode | Works; night mode follows the car's day/night (like CarPlay) since v1.8.30 / rhmiapp-15 |
| Car GPS position | Sent as the LOCATION sensor (latitude / longitude about once a second, from the car's GNSS fix on MOST, only while the receiver reports a 3D fix), with an accuracy estimated from the fix's HDOP, the GPS speed, the direction of travel above 2 m/s, and the altitude converted from sea level to the WGS84 ellipsoid. This speed is always positive and is not the wheel speed below |
| Car GPS satellites | Sent as the GPS_SATELLITE sensor (satellites used, about once a second, 0 with no fix) |
| Car wheel speed | Sent as the CAR_SPEED sensor from MOST 05/00 fkt 621 (about twice a second while moving, negative in reverse, 0 repeated once a second while stopped). Not car-verified |
| Car gear | Sent as the GEAR sensor from MOST 05/00 fkt 228, or from the iDrive app until the car first reports it: `NEUTRAL`, `DRIVE`, `PARK` or `REVERSE`, on change and when the phone starts the sensor. Not car-verified. A manual gearbox's values are not known |
| Car parking brake | Sent as the PARKING_BRAKE sensor from MOST 05/00 fkt CB5, on change and when the phone starts the sensor, unknown until the car first reports it. Not car-verified, and not sent on a car that does not report this function |
| iDrive menu entry with its own icon and a "Connecting..." text | Car-verified |
| Menu: **Start** | Car-verified |
| Menu: **Force Stop**, **Restart** | Fixed in v1.8.3 (state file), not yet car-verified |
| Reverse gear: Android Auto steps aside for the camera and comes back afterwards | Car-verified |
| Phone's "exit" (car) icon returns to iDrive; the menu entry brings Android Auto back | Car-verified |
| BACK key; hold BACK for 2.5 s to minimize Android Auto | Car-verified (short press and hold) |
| Bluetooth link recovery: SPP register retry; skips a `btspp` link that belongs to the BMW/Toyota companion app | Retry car-verified |
| Bluetooth service registered again when no Android Auto link appears (every 5 s for 2 min, then 30 s; replaces pressing Restart) | v1.8.40, not yet car-verified |
| Single instance: starting again brings the running daemon to the front | Works |
| Older CCS controller (E5 fkt C10/C20, instance 01) | Keys and push seen working in G30 / 1180x480 logs; knob rotation fixed in v1.8.4 (message counter), not yet car-confirmed |
| Other panel sizes / car make (read from the car's `carplay.ini`) | Works on 1280x480; others untested |
| Car make on Android Auto's exit icon: Toyota, BMW, MINI, Rolls-Royce (from the car's CarPlay logo, then `Manufacturer`) | v1.8.5, MINI / Rolls-Royce not yet car-verified |
| No black screen over iDrive while the daemon starts (overlay stays hidden until a phone session) | v1.8.5, not yet car-verified |
| Native CarPlay keeps its own picture size after Android Auto (surface 1280 regions handed back on hide) | v1.8.6, not yet car-verified |
| Menu: **Start automatically** checkbox (called "Start with the car" before rhmiapp-19), **About** page | rhmiapp-7, not yet car-verified |

Off by default (opt-in):

| Feature | Status |
|---|---|
| Android Auto turn-by-turn in the **instrument cluster and windscreen HUD** (J29 Supra), with no iDrive route: menu checkbox **Show navigation in HUD/gauge cluster** ([details](#turn-arrows-in-the-cluster-and-hud-j29)), with the **lane row** | Car-verified from the daemon on a J29 (cluster + HUD, 2026-11-01): arrows, distance, reroutes, the clears, the iDrive-route step-aside and the menu checkbox; the lane row car-verified from a test client with the same frames (2026-11-01) |

Not done yet:
- iDrive still reacts to touches while Android Auto is on screen.
- Media over the head unit's own audio path (A2I) instead of Bluetooth is experimental: PCM flows, but nothing is
  audible yet.

## Requirements

- An NBT Evo ID6 head unit, running firmware like the Supra's (built and tested on `NBTevo_T21424I`; a friend's
  `NBTevo_Y24073J` has identical Bluetooth / SPP configuration).
- Root shell access to the head unit, plus a USB stick for copying files and collecting logs.
- One of these coded on the head unit, otherwise HmiMain3D doesn't load PluginApps: **A4A**, **A4A_REMOTE_APPS**,
  **REMOTE_HMI** or **TOUCH_COMMAND**.
- The car's CarPlay Wi-Fi hotspot config (`iap2.cfg` / `iap2_Wifi.cfg`). This is stock on cars that have CarPlay.
- An Android phone with Android Auto and wireless Android Auto enabled, paired with the car over Bluetooth
  **for calls** (Android Auto needs the hands-free link).

## Install

The USB stick mounts as `/mnt/umass<something>`. On the Supra it is `/mnt/umass01200t7`, and another car used
`/mnt/umass01200t12`. Check with `ls /mnt`; with only one stick inserted, `/mnt/umass*` also works. The examples
below use `/mnt/umass01200t7`.

The car shell takes plain one-line commands, so run them one at a time. If a copy fails with "read-only file system",
remount the target writable first, the same way you got the shell.

### 1. Daemon

```
mkdir -p /opt/aa
cp /mnt/umass01200t7/nbt-aad /opt/aa/nbt-aad
chmod 755 /opt/aa/nbt-aad
cp /mnt/umass01200t7/kombi-player /opt/aa/kombi-player
chmod 755 /opt/aa/kombi-player
```

`kombi-player` draws the Android Auto map in the instrument cluster and HUD (v1.9.131 and later). It must sit next to
`nbt-aad`; without it everything else works, but there is no cluster map.

### 2. iDrive app (menu entry)

The `Plugins` folder doesn't exist on a stock head unit, so create it:

```
mkdir -p /opt/hmi/ID5/data/ro/Plugins/NbtAad
cp /mnt/umass01200t7/libNbtAad.so /opt/hmi/ID5/data/ro/Plugins/NbtAad/
cp /mnt/umass01200t7/NbtAad.manifest /opt/hmi/ID5/data/ro/Plugins/NbtAad/
cp /mnt/umass01200t7/NbtAad.xml /opt/hmi/ID5/data/ro/Plugins/NbtAad/
cp /mnt/umass01200t7/NbtAad_ALL_Texts.zip /opt/hmi/ID5/data/ro/Plugins/NbtAad/
cp /mnt/umass01200t7/NbtAad_ALL_Images.zip /opt/hmi/ID5/data/ro/Plugins/NbtAad/
```

### 3. Reboot

Hold the power button for about 30 s. After the restart, **Media/Radio** has an **Android Auto** row after the
Bluetooth audio row.

### 4. Optional: settings file

`/opt/aa/nbt-aad.env` is optional. The only line most people want is a persistent log:

```
NBT_LOG_FILE=/mnt/umass01200t7/nbt-aad.log
```

See [Configuration](#configuration-nbt-aadenv).

### Updating

Never `cp` over a file that is in use; the running daemon or HmiMain3D can crash. Move the old file aside, copy the
new one, then reboot:

```
mv /opt/aa/nbt-aad /opt/aa/nbt-aad.old
cp /mnt/umass01200t7/nbt-aad /opt/aa/nbt-aad
mv /opt/aa/kombi-player /opt/aa/kombi-player.old
cp /mnt/umass01200t7/kombi-player /opt/aa/kombi-player
chmod 755 /opt/aa/kombi-player
```

(Updating from before v1.9.131, there is no `kombi-player` to move yet; skip that `mv`.) Do the same for `libNbtAad.so` (`mv` it to `libNbtAad.so.old` in the plugin folder). Then hold power for 30 s.

### Turning things off / uninstalling

| File / action | Effect |
|---|---|
| `touch /opt/aa/app.disable` | iDrive app does nothing (no entry) |
| `touch /opt/aa/status.disable` | Entry text stays "Android Auto" (no Connecting... text) |
| `touch /opt/aa/spinner.disable` | No connecting animation |
| `touch /opt/aa/gear.disable` | App does not watch the gear (no reverse handling) |
| `touch /opt/aa/mic.disable` | Car microphone stays closed |
| Delete `/opt/hmi/ID5/data/ro/Plugins/NbtAad/` and reboot | Removes the menu entry completely |

## Using it

### First connection

1. Install, reboot, and make sure the phone is paired with the car and connected (calls + audio).
2. Open **Media/Radio -> Android Auto -> Start Android Auto**.
3. The row reads **Android Auto: Connecting...** while the phone gets the Wi-Fi details over Bluetooth and joins the
   car's hotspot. When the session is up, Android Auto fills the screen and iDrive goes back to its main menu
   underneath.

If it stays on Connecting... and nothing happens, see [Troubleshooting](#troubleshooting). Usually the phone needs a
Bluetooth reconnect.

### Menu

| Row | Action |
|---|---|
| Start Android Auto | Starts `/opt/aa/nbt-aad`, or brings a running one to the front. Reads "Connecting..." during setup, then "Open Android Auto" |
| Force Stop | Asks the daemon to quit; SIGTERM after 3 s, SIGKILL after 6 s |
| Restart | Force Stop, then Start |
| Settings | Opens the Settings page (`hmiState 14`): five rows - Connection, Audio, Screen & controls, Cluster & HUD, Diagnostics - each opening a page of its own; BACK returns to this menu from any of them |
| About | One wrapping text block (a Richtext list, like BMW's own ActiveSeating intro text, English only): "NBT-AAD: native wireless Android Auto", "Developed by nanaisu", the GitHub address, and the free-of-charge notice |

**Settings menu** (`hmiState` 14, reached with `hmiAction` 80). The page has five rows; each opens a page of
its own, so BACK returns to Settings. Every row that used to sit on the one flat page is still there, unchanged,
one page deeper:

| Settings row | Page | Rows on that page |
|---|---|---|
| Connection | `hmiState` 22 | Start automatically · Android Auto over USB · Use WiFi Direct Network (own password) · Use Phone GPS · CarPlay compatibility · Car manufacturer > |
| Audio | `hmiState` 23 | Use Native Audio instead of Bluetooth · Native Functionality Media Controls Restore · Nav prompts mixed into Music · Prompts on car radio (BT, beta) · Disable Entertainment audio source · Entertainment audio at 48 kHz · Show iDrive radio in Android Auto |
| Screen & controls | `hmiState` 24 | MENU key opens iDrive · Switch 2 Finger Gesture to Mute · Disable Favorites Bar · Show driving mode changes · Show iDrive warnings · Display density (DPI) · Controller buttons |
| Cluster & HUD | `hmiState` 25 | Show navigation in HUD/gauge cluster · Show directions > · Extended character set in HUD · Cluster map profile > · HUD profiles > · Cluster panel > |
| Diagnostics | `hmiState` 26 | Save logs to USB · Disable logging (performance test) · Install / Check / Uninstall PF Rules · Restart iDrive |

The pages behind the four buttons of Cluster & HUD: **Show directions** (`hmiState` 27: Like iDrive navigation
(default) / Shortly before the turn / In the last mile / At any distance), **Cluster map profile** (`hmiState` 19, Off / Automatic /
Toyota Supra (J29) / BMW G30 / Rolls-Royce IC High HUD / BMW F-series 6WB HUD / BMW F-series 6WB HUD (NBT layout)),
**HUD profiles** (`hmiState` 54, the cluster types: Toyota Supra (J29) / BMW G-series / F-series (6WA) / F-Series
(6WA-F15) / F-Series (6WA-F30) / 6WB (no driver yet), the values of `NBT_CLUSTER`) and **Cluster panel** (`hmiState` 20: Song title in gauge
cluster, Day and time when no song plays, Media card instead of map (needs Cluster map profile), **Media card
style** (`hmiState` 21: Minimal / Square art), Media card before navigation, Temperatures instead of map and
Temperatures in Fahrenheit; see [The cluster picture](#the-cluster-picture-map-media-card-temperatures-j29-g30)). **Car manufacturer** (`hmiState` 18: Auto / BMW / Toyota / MINI /
Rolls-Royce) is the last row of Connection.

A change made anywhere under Settings still restarts nbt-aad once, when you leave Settings for the Android Auto
menu - the app snapshots the settings when Settings opens and compares them when the menu comes back.

Rows in detail:

**Connection** (`hmiState` 22):

| Row | Action |
|---|---|
| Start automatically (checkbox; "Start with the car" before rhmiapp-19) | When ticked, the iDrive app starts the daemon 15 s after the head unit boots (not on every ignition-on: the head unit stays up ~10 min after ignition off, and the daemon keeps running), so a phone that connects on its own gets Android Auto without opening this menu. Stored as `/var/opt/aa/autostart` on the car's persistence partition, which is writable at runtime (`/opt/aa` usually isn't); a hand-made `/opt/aa/autostart` also counts (needs the status polling, i.e. no `status.disable`) |
| Android Auto over USB (checkbox) | Off by default. When ticked, an Android phone plugged into the car's USB port gets Android Auto over the cable, next to wireless. Experimental, not car-verified: see `NBT_USB` (the same switch; a set `NBT_USB` in `nbt-aad.env` wins either way). The phone stays in accessory mode, so iDrive's own USB media doesn't see it until it is replugged. Stored as `/var/opt/aa/usb-aa` (a hand-made `/opt/aa/usb-aa` also counts); the daemon reads it when it starts, so use **Restart** after changing it | While it is ticked the wireless path is **not offered at all** - no Bluetooth Android Auto advert, no Wi-Fi credentials, and the session starter refuses a TCP connection (`refusing the wireless connection ... Android Auto over USB is selected`) - so a phone that was paired for wireless cannot take the session instead of the cable.
| Use WiFi Direct Network (checkbox) | Off by default. When ticked, the phone is offered only the car's Wi-Fi Direct group, never the CarPlay hotspot (the same as `NBT_ALT_WIFI=DIRECT`). Stored as `/var/opt/aa/wifi-direct` (a hand-made `/opt/aa/wifi-direct` also counts); a set `NBT_ALT_WIFI` in `nbt-aad.env` wins either way. Read when the daemon starts, so use **Restart** after changing it |
| Use Phone GPS (checkbox) | Off by default. For cars without the navigation antenna (no GPS fix or heading from the car). When ticked, the daemon does not read the car's GPS and Android Auto is not offered the location, compass, GPS satellite or accelerometer sensors, so the phone uses its own GPS, compass and motion sensors. Stored as `/var/opt/aa/phone-gps` (a hand-made `/opt/aa/phone-gps` also counts); `NBT_PHONE_GPS=1` / `0` in `nbt-aad.env` wins either way. Read when the daemon starts, so use **Restart** after changing it |

**Audio** (`hmiState` 23):

| Row | Action |
|---|---|
| Entertainment audio at 48 kHz (checkbox) | Native audio only, off by default. Unticked, the Entertainment input (`/input_stereo_0`) opens at 44100 Hz and the phone's 48 kHz media is resampled to it, as before. Ticked, the input opens at 48000 Hz and the media plays without resampling: drift correction is then off and a growing backlog is played off by the catch-up instead (see `NBT_BROWSER_ENT_RATE`). Run on an F30 NBT Evo, where the input plays at 48000 Hz within 0.01 %. If the car refuses 48000 Hz the input opens at 44100 Hz; if it accepts 48000 Hz but plays slower, the log warns about it after 30 s (`[Browser] WARNING: the A2I input takes ..`), and you should untick it. No effect with "Disable Entertainment audio source" ticked. Stored as `/var/opt/aa/ent-48k` (a hand-made `/opt/aa/ent-48k` also counts); `NBT_BROWSER_ENT_RATE=44100` / `48000` in `nbt-aad.env` wins either way. Read when the daemon starts, so leaving the Settings page restarts nbt-aad |
| Show iDrive radio in Android Auto (checkbox) | Off by default: the media tile shows the phone's own media only. When ticked, the iDrive radio (DAB and FM) shows in the Android Auto media tile instead - station, title/artist and the DAB slide or station logo - as car local media on channel 18. Stored as `/var/opt/aa/radio-tile` (a hand-made `/opt/aa/radio-tile` also counts); `NBT_RADIO_TILE=1` / `0` in `nbt-aad.env` wins either way. Off by default because it has only been run on an F30 NBT Evo with DAB so far (see `NBT_RADIO_TILE`). Read when the daemon starts, so leaving the Settings page restarts nbt-aad |
| Prompts on car radio (BT, beta) (checkbox) | Bluetooth audio mode only. Plays AA nav prompts on the car's own nav prompter (`/input_mono_0`) under the navigation focus (`eSRC_NAV_AUTO`, `0x1a`), so the radio **ducks** instead of the phone mixing the prompt into A2DP. It also keeps the guidance sink on channel 8 (what `NBT_GUIDANCE_BT=0` does) - without that the phone plays prompts itself over Bluetooth and the daemon never sees them. Off by default: the author's BT row is not car-tested. Browser / native audio needs no checkbox. Stored as `/var/opt/aa/speech-bt`; `NBT_SPEECH_BT=0` wins either way. Applies at the next Start / Restart. |

**Screen & controls** (`hmiState` 24):

| Row | Action |
|---|---|
| MENU key opens iDrive (checkbox) | Off by default: MENU opens Android Auto's menu (phone home screen) and iDrive stays on the blank state. When ticked, MENU minimizes Android Auto and opens the iDrive main menu, like native CarPlay, and is not sent to the phone. Stored as `/var/opt/aa/menu-idrive` (a hand-made `/opt/aa/menu-idrive` also counts); read on every MENU press |
| Show driving mode changes (checkbox) | Off by default. When ticked, changing the driving mode (Sport, Comfort, ECO PRO, ...) makes Android Auto step aside like in reverse so iDrive's own driving-mode display is visible, then Android Auto comes back by itself after `NBT_DRIVEMODE_SHOW_MS` (default 3500 ms). The iDrive app reads CDS `driving.mode` / `driving.mode35up` and logs every value (`CDS driving.mode = '{"mode":n}'`). Stored as `/var/opt/aa/show-drivemode`, read on every change. Car-tested on a Supra (`driving.mode35up` 3 / 4). v1.8.45 / rhmiapp-22 (car-verified, Supra): the app also sends the previous mode, so the first change after the daemon starts is no longer taken as its baseline; the daemon reacts at once instead of on its next 250 ms tick; the LayerManager switch runs in one shell. iDrive is visible 0.3-0.5 s after the CDS value (`... HIDDEN (Z-Order: -1000, N ms)`: 262-468 ms). That was quick enough to show iDrive's blank Android Auto page before its popup, so v1.8.46 waits `NBT_DRIVEMODE_DELAY_MS` (default 400 ms; `0` = at once) after the change; a further change while iDrive has the screen only extends it |
| Show iDrive warnings (checkbox) | Off by default. When ticked, any iDrive screen that comes up on its own over Android Auto (Check Control, a collision warning, the 360 camera, a safety menu, ...) makes Android Auto step aside until it closes. Stored as `/var/opt/aa/show-warnings`; the contexts are logged either way. See the rhmiapp-36 entry above |
| Display density (DPI) (page, `hmiState` 28) | The DPI the phone draws Android Auto at: higher = bigger icons and text, less on screen. The top line shows the value (`DPI 150 (default 140)`); +1 / +5 / +10 and -1 / -5 / -10 DPI step it (80..320), Type a value opens iDrive's speller, Reset to default removes it. Stored as `/var/opt/aa/vid-dpi`; nbt-aad writes the default it would use (canvas width, MINI round panel) to `vid-dpi-default` for the page. `NBT_VID_DPI` in `nbt-aad.env` wins (the page then says so). Applies when Settings is left (nbt-aad restarts). From about 150 up Android Auto's side rail can run out of height (the mic slides under the 4th icon): `NBT_RAIL_HIDE=all` gives it back (#122) |
| Controller buttons (page, `hmiState` 30) | Which Android Auto function each controller hard key has (#474). Pick a function (Call, Media, Navigation, Play / Pause, Next track, Previous track, Voice assistant, iDrive only, not Android Auto), then press the button that should do it: its page says which buttons do it now, and warns that **iDrive first opens that button's own screen** (it gets the same press), after which the page comes back saying Saved. MENU and BACK keep Home and Back (on the page they cancel). Standard layout / ID4 layout set all buttons at once (ID4: MAP = Call, COM = Media). Stored as `/var/opt/aa/keys` (`SLOT=keycode`); a pressed button works at once, the layout rows when Settings is left (nbt-aad restarts). `NBT_KEY_<SLOT>` in `nbt-aad.env` wins for its button (the page says so). Inside Android Auto only: iDrive's own screens keep BMW's keys |

**Cluster & HUD** (`hmiState` 25):

| Row | Action |
|---|---|
| Show navigation in HUD/gauge cluster (checkbox) | Off by default. When ticked, Google Maps' (or another Android Auto nav app's) next turn, its distance and the road name show in the J29's instrument cluster and windscreen HUD, as with an iDrive route. See [Turn arrows in the cluster and HUD](#turn-arrows-in-the-cluster-and-hud-j29). Stored as `/var/opt/aa/kombi-nav` (a hand-made `/opt/aa/kombi-nav` also counts); the daemon checks it once a second, so unticking clears the arrow at once |
| Show directions > (page, `hmiState` 27) | When the next maneuver shows in the cluster and the HUD: the four values of `NBT_KOMBI_NAV_APPROACH` as radio buttons. **Like iDrive navigation (default)** = `idrive` (on a 6WA with the guidance in the HUD the far view the whole way and the junction view at the last prompt; elsewhere the same as the next one), **Shortly before the turn** = `time` (once the phone says the maneuver is 50 s away, again at 20 s; the HUD shows nothing before that), **In the last mile** = `distance` (`NBT_KOMBI_NAV_APPROACH_MI`, default 1 mile), **At any distance** = `off` (as soon as the phone reports it; in the HUD the maneuver's own arrow, no far view). Stored as one word in `/var/opt/aa/kombi-nav-approach` (a hand-made `/opt/aa/kombi-nav-approach` also counts). It replaces the checkbox **Show directions at any distance**: that one's flag `kombi-nav-anydist` still means At any distance until a choice is made here, and each choice removes it. `NBT_KOMBI_NAV_APPROACH` or `NBT_KOMBI_NAV_APPROACH_MI` in `nbt-aad.env` win over the page. Leaving Settings restarts nbt-aad so the choice applies at once |

**Cluster panel** (`hmiState` 20, under Cluster & HUD; what the cluster shows besides turn arrows):

| Row | Action |
|---|---|
| Song title in gauge cluster (checkbox) | Off by default. The song the phone plays as the cluster's idle text while no turn is up (`NBT_KOMBI_MEDIA`) |
| Day and time when no song plays (checkbox) | Off by default. The car's local day and time as the idle text when nothing plays (`NBT_KOMBI_CLOCK`) |
| Media card instead of map (needs Cluster map profile) (checkbox) | Off by default. The track (title, artist, album, progress, optional album art) instead of the phone's map while music plays (`NBT_KOMBI_CARD`). Priority tier 5 |
| Media card style > (page, `hmiState` 21) | Minimal / Square art (`NBT_KOMBI_CARD_STYLE`) |
| Media card before navigation (checkbox) | Off by default. The card stays up during an Android Auto route (tier 5 above tier 4). The cluster then shows no directions (`NBT_KOMBI_CARD_FIRST`) |
| Temperatures instead of map (checkbox) | Off by default. Engine oil, coolant and outside temperature instead of the map, above navigation and media (tier 3; `NBT_KOMBI_TEMPS`) |
| Temperatures in Fahrenheit (checkbox) | Off by default (Celsius). The unit of the temperatures page (`NBT_KOMBI_TEMPS_UNIT`) |

Who gets the cluster picture, and how each tier is used: [The cluster picture](#the-cluster-picture-map-media-card-temperatures-j29-g30).

**Diagnostics** (`hmiState` 26):

| Row | Action |
|---|---|
| Save logs to USB (checkbox) | Off by default: no log files, nothing kept in RAM. When ticked, the daemon and the iDrive app append to `nbt-aad.log` / `nbt-aad-app.log` on the first writable USB stick (`/mnt/umass*`). A stick plugged in later is picked up within 5 s; a file over 64 MB is renamed to `*.old.log` (how many old ones stay: `NBT_USB_LOG_KEEP`). Stored as `/var/opt/aa/usblog` (a hand-made `/opt/aa/usblog` also counts). `NBT_LOG_FILE` still forces a daemon log file |
| Disable logging (performance test) (checkbox) | Off by default. Silences every log sink while it is ticked: the daemon stops writing its RAM log and the USB log and sends stdout/stderr to `/dev/null`, the iDrive app returns from `alog()` before formatting, so nothing reaches `/dev/shmem/nbt-aad-app.log` or slog. Stored as `/var/opt/aa/no-log` (a hand-made `/opt/aa/no-log` also counts); `NBT_NO_LOG=1` in `nbt-aad.env` wins over the checkbox. Applies at the next Start / Restart. For a performance A/B only - a run with it on leaves no log to read |

**Android Auto page** (`hmiState` 10):

| Row | Action |
|---|---|
| Version (row, on the Android Auto page) | Opens a page with two labels: the daemon build, read from the `NBT-AAD-VERSION=` tag inside `/opt/aa/nbt-aad` (no daemon needed), and the iDrive app's compile-time version. Both are filled when the page opens |

### Favourite key

The second Media/Radio entry, **Open Android Auto**, can be stored on a favourite button (the numbered keys on the centre console): highlight it and hold
the key. One press then does what fits the moment:

| Android Auto | Press |
|---|---|
| Not running | Starts it and opens the Android Auto menu, so "Connecting..." shows (and Force Stop / Restart are at hand if the phone never connects). Once connected, Android Auto comes to the front if that menu is still on screen |
| Starting, or waiting for the phone | Opens the menu only (no second start) |
| Connected, iDrive on screen | Brings Android Auto to the front |
| On screen | Nothing |
| Force Stop / Restart in progress | Opens the menu only |

The entry carries a fixed UUID (RHMI property 55): iDrive only stores plugin entries that have one, and the
Start row inside the menu can't be stored at all (even with a UUID: "unable to save"), hence the separate entry.
Keep the UUID as it is: a new one orphans keys people already stored. Car-tested on a Supra (storing, start + menu
jump, show on connect, connected, on screen, during a stop).

While Android Auto is on screen, Force Stop and Restart are ignored. Knob presses can leak to the iDrive menu
underneath the overlay, so this stops a stray press from killing the session.

### Getting in and out

| Action | Result |
|---|---|
| Phone's car / "exit" icon | iDrive gets the screen; the session keeps running in the background |
| Media/Radio -> Android Auto -> Start (while running) | Android Auto comes back |
| Reverse gear | Camera shows; Android Auto returns when you leave reverse (unless you had exited it) |
| Manual gearbox: reverse, then neutral + handbrake | Android Auto returns after 5 s in neutral (`NBT_NEUTRAL_RESUME_S`, `0` = off) (park assist would otherwise keep iDrive's parking view up) |
| BACK (short press) | Back in Android Auto |
| BACK held 2.5 s | Minimizes Android Auto like the exit icon (`NBT_BACK_HOLD_MS`) |
| Phone out of range / Wi-Fi drops | After 2 s without data iDrive gets the screen back |

### Controller (Supra defaults)

| Control | Android Auto |
|---|---|
| Rotate | Scroll / move focus |
| Push | Select |
| Tilt up/down/left/right | D-pad |
| MENU | Home (Android Auto's menu); with **MENU key opens iDrive** ticked: minimizes Android Auto |
| BACK | Back |
| COM | Call |
| MEDIA | Media |
| NAV, MAP | Navigation |
| OPTION | Nothing (`NBT_KEY_OPTIONS`) |

Change them in the car: Settings > Screen & controls > **Controller buttons** (pick a function, press the button).

### Turn arrows in the cluster and HUD (J29)

With **Show navigation in HUD/gauge cluster** ticked, the daemon turns Android Auto's navigation status (channel 10: next
maneuver, distance, road) into the KOMBI's own route-guidance graph and sends it from the head unit straight to the
cluster, so the arrow, distance and street show in the cluster and the windscreen HUD without an iDrive route.

| | |
|---|---|
| Cars | J29 Supra (the KOMBI's guidance service, SOME/IP `0xB006` at `160.48.199.96:30502`). On any other car the KOMBI refuses the first frame or isn't there, and the feature turns itself off for the session (log: `[KombiNav] the KOMBI rejected a frame ...` / `no KOMBI at ...`) |
| When the arrow shows | Like the factory navigation, which shows a turn at its first announcement and again at the main one: once the phone says the next maneuver is 50 s away, shown again 20 s before it, and kept until the next maneuver. Off-ramps and forks are also shown 2 km before them (again at 1 km), so a motorway exit in a queue is still warned early. A phone that sends no time to the turn gets the old rule: within 1 mile. See `NBT_KOMBI_NAV_APPROACH`. Distance in the phone's units: `0.5 mi` / `450 ft`, `1.4 km` / `250 m`, or yd. On the 6WA cluster and HUD the route's own departure is drawn too (a straight arrow at 0 m, as soon as a route starts): the factory navigation shows its first turn at route start, so without it a route started while parked left the cluster dark until the first real turn |
| When it clears | Guidance off for 8 s (rerouting keeps it), the phone disconnects, the box is unticked, the daemon stops (Force Stop, Restart), or the daemon crashes (cleared from the crash handler). A daemon killed with SIGKILL leaves `/dev/shmem/nbt-aad-kombi-nav.shown`; the next start sends the clear first |
| iDrive navigation | Wins: when an iDrive route starts (seen in the system log, `sloginfo -w`), the daemon stops writing without clearing, and takes over again at the next Android Auto route. Without `sloginfo` the log says so; then don't start an iDrive route while Android Auto guides |
| Safety | Only route-guidance model updates are sent (never create / dispose), one connection, our own SOME/IP client id; a frame the KOMBI rejects stops the feature until the next session |
| Lane guidance | When the phone sends lanes for the next turn (Google Maps does, near the junction), the cluster and the HUD show the lane row with the lanes to take marked. Car-verified on a J29 (cluster + HUD) with left, right, straight and slight-left lanes, from a test client sending the same frames byte for byte, and from the daemon itself on a drive with Google Maps. Lanes the daemon can't map (an unknown shape, more than 8 lanes) show no lane row rather than a wrong one. `NBT_KOMBI_NAV_LANES=0` turns lanes off (arrows as without lanes) |
| Updates | A new maneuver or a lane change on the same route is updated in place (a few frames); the full guidance graph is sent only for the first maneuver, after a reroute or a clear, and as a fallback if the KOMBI rejects an update |
| Turning it off | Untick the box (the arrow clears within a second) or `NBT_KOMBI_NAV=0` in `nbt-aad.env` |

Not covered: the "then" preview, the cluster's small map, road shields / route-number icons.

### Now playing list on the cluster (J29, `NBT_KOMBI_LIST`)

On by default on a J29 Supra (Toyota head unit and cluster profile `j29`, since v1.9.128; #431) and on a BMW
**G-series with an Ethernet KOMBI** (G30/G31/...) once Settings > Cluster & HUD > HUD profiles is set to **BMW
G-series** (`NBT_CLUSTER=g30`, #472), where the list works the same way (steering-wheel prev/next and the list in the
HUD). Without that choice a G-series car has it off: an unset profile reads `j29` on every car, and an F-series car's
KOMBI is on MOST (#431). `NBT_KOMBI_LIST=1` / `0` in `nbt-aad.env` turns it on / off on any car. The thumb wheel belongs to the list only
after the KOMBI accepted its instance, and goes back to iDrive's list if the KOMBI refuses it three times. The daemon creates **its own** instance of the
KOMBI's list service (SOME/IP `0xB00E` at `160.48.199.96:30502`) instead of writing into iDrive's list, and draws the
phone's now playing in the cluster's media pop-up: the header is the app name (or `App - Artist` when it fits), the
rows are **Previous** / the track title / **Next**.

- **The title row is display-only.** The cursor only ever sits on Previous or Next (a turn skips the title), so the
  cluster never highlights the song name, and nothing on this list sends play/pause. A press on Previous is Android
  Auto previous, a press on Next is next.
- **The thumb wheel** (MOST 15/02 fkt `C30` roll, `C31` press) is read on the head unit side: the cluster has no
  wheel input of its own, and iDrive receives the same frames and still acts on them. One step per excursion away
  from the rest position `7f`.
- **It fades.** `NBT_KOMBI_LIST_SHOW_MS` (default 5000) after the last paint or wheel step the pop-up closes and the
  instance stays, so the next track change or wheel turn repaints it with no create. Only a wheel turn opens it:
  `NBT_KOMBI_LIST_SHOW_ON_TRACK=1` also opens it on a track change (the default is silent because the car's HUD
  mirrors this pop-up, which put the song list on the HUD).
- **Long right-to-left titles** (Hebrew, Arabic) are cut by the daemon at their end with `...` (`NBT_KOMBI_LIST_RTL_CHARS`,
  default 24 characters): the cluster cuts off the right of a line, which would drop their first words.
- **Fail closed.** On the car iDrive already owns handle 0x64: every frame carries only the handle and model ids our
  own create reply returned, and a reply that hands us iDrive's models is never written to. After three refusals the
  feature disposes and stays off for the run. Watch the `[KombiList]` lines in the log.
- **Tested** on the emulated Supra cluster (create accepted, pop-up drawn and closed byte-identically) and on a J29
  (create accepted, rows drawn; kl3 works well). Address overrides: `NBT_KOMBI_LIST_HOST`, `NBT_KOMBI_LIST_PORT`.

### The cluster picture: map, media card, temperatures (J29, G30)

The map area in the middle of the cluster (with a Screen-based **Cluster map profile**: Automatic, Toyota Supra (J29),
BMW G30, Rolls-Royce IC High HUD; Android Auto connected) shows one thing at a time. The highest tier that applies wins:

| # | Tier | When | Shown |
|---|---|---|---|
| 1 | OEM | an iDrive route is up | the car's own navigation: nbt-aad steps back |
| 2 | Third party | another program has a window on the cluster display | that program: nbt-aad steps back |
| 3 | Diagnostics | **Temperatures instead of map** ticked | oil, coolant, outside temperature (C, or F with **Temperatures in Fahrenheit**) |
| 4 | Navigation | an Android Auto route is up | the phone's map |
| 5 | Media | **Media card instead of map** ticked and music plays | the media card |

None of them: the phone's map. **Media card before navigation** swaps 4 and 5. A step back starts within 2 s and ends
3 s after the other party is gone. All boxes are on **Settings > Cluster & HUD > Cluster panel**. With a Cluster map
profile the turn arrows are off, so tiers 3 and 5 above a route mean no directions in the cluster.

How each tier is detected, what another program must do to get the cluster, the log lines and the limits:
[docs/cluster-picture.md](docs/cluster-picture.md).

### Tips

- **Assistant replies are quiet next to music.** During a reply, Android switches to a call-like Assistant mode and
  scales the reply by the phone's **Call volume** for the car, not its Media volume. With the phone connected to the
  car, raise Call volume (Settings -> Sound & vibration -> Volume, or the volume panel's settings). It is stored per
  Bluetooth device, so you only need to do it once.

## Configuration (`nbt-aad.env`)

`/opt/aa/nbt-aad.env` holds one `NAME=value` per line. Lines starting with `#` and blank lines are skipped.

Limits and behaviour:
- **Only the first 63 settings are used, and each line is limited to 159 characters.**
- The file is read when the iDrive menu starts the daemon. A daemon started from a shell doesn't read it; put the
  settings in front of the command instead, e.g. `NBT_LOG_FILE=/mnt/umass01200t7/a.log /opt/aa/nbt-aad`.
- Changes take effect at the next **Start** (or Restart). No reboot is needed.

On/off settings accept `1`/`0`; most also accept `on`/`off`, `yes`/`no` and `true`/`false`.

### Common settings

| Setting | Default | Effect |
|---|---|---|
| `NBT_LOG_FILE` | (none) | Append the daemon log to this file; it survives a head-unit reset. Same name = appended |
| (every log) | - | Right under the banner nbt-aad prints `[Settings]` lines: every `NBT_` variable it started with (passwords shown as `(set, N characters, not shown)`, the VIN as `WBA...2345`), every file in the settings folder (`/var/opt/aa`: an empty file is a ticked box, a short one the menu choice, e.g. `vehicle=bmw`, `vid-dpi=150`, `keys=COM=65537;MAP=5`) and hand-made flag files in `/opt/aa`. A log attached to an issue therefore says how that car was set up |
| `NBT_USB_LOG_KEEP` | 1 | With **Save logs to USB**: how many old logs to keep per log file (`1`-`99`). A log over 64 MB when it is opened becomes `*.old.log`, the one before moves on to `*.old2.log` and so on; the oldest beyond this number is deleted, as is any `*.old2.log` … `*.old99.log` above it (save a log you want to keep under another name). Each old log is about 64 MB |
| `NBT_MENU_RETURN` | home | Where iDrive goes once connected: `media` = Media/Radio list, `off` = stay in our menu |
| `NBT_RX_TIMEOUT_S` | 5 | Seconds without data from the phone before iDrive gets the screen back; `0` = off (2 before v1.9.32) |
| `NBT_VIDEO_QUEUE` | 15 | Maximum queued video frames (`1`-`60`). Lower it to reduce memory use and backlog on slower head units |
| `NBT_VID_FPS` | (unset) | `30` or `60`: the frame rate asked of the phone and the decoder's rate. Unset: the phone is asked for 30 fps (what it delivers over Wi-Fi anyway) and the decoder is declared at 60, as before. `30` declares the decoder at 30 too (smoother on a slower head unit, car-verified on an F22); `60` asks the phone for 60 |
| `NBT_BACK_HOLD_MS` | 2500 | BACK hold time to minimize; `0` = off (BACK forwarded at once) |
| `NBT_KNOB_INVERT` | off | `1` reverses the rotary direction |
| `NBT_KEY_<SLOT>` | see above | Android keycode for a hard key, `0` = ignore. SLOT = `MENU BACK OPTIONS COM MEDIA NAV MAP`. Defaults 3 HOME, 4 BACK, 0, 5 CALL, 65537 MEDIA, 65538 NAV, 65538 NAV. The Controller buttons page (Settings > Screen & controls) sets the same slots from the car, in `/var/opt/aa/keys`; this variable wins over it |
| `NBT_KNOB_INST` | 03 | CCS35up controller instance (hex) |
| `NBT_KNOB_CCS_INST` | 01 | Older CCS controller instance (hex) |
| `NBT_VEHICLE` | from `carplay.ini` (CarPlay logo, then Manufacturer) | `toyota`, `bmw`, `mini` or `rollsroyce`: the car make Android Auto shows (exit icon) |
| `NBT_SCREEN` | from `carplay.ini` (a `1180_480` coding counts as a 1280x480 panel); without one, the display size LayerManager reports (v1.9.54), else 1280x480 | Panel size, e.g. `1440x540` (BMW 10.25") |

### Features you can turn off (all on by default)

| Setting | Turn off with | What it does |
|---|---|---|
| `NBT_WIRELESS` | `0` | HU-hosted wireless. Off = old mode where the daemon scans for a phone running "Start head unit server" |
| `NBT_AUDIO_BT` | `0` | Only read when `NBT_AUDIO_MODE` is unset. Media over Bluetooth A2DP (the default again since v1.8.66); `0` = experimental A2I pipeline (see below). Browser audio: `NBT_AUDIO_MODE=browser` |
| `NBT_DROP_IDR` | `0` | v1.9.53: after a dropped video frame the daemon asks the phone for a keyframe (video focus off, on again 500 ms later, at most once in 10 s). `0` = never ask: the picture then stays damaged until the phone's next keyframe |
| `NBT_GUIDANCE_BT` | `0` | Bluetooth mode only: nav prompts mixed into the Bluetooth audio (sink declared as system audio) |
| `NBT_VOICE_SCENARIO` | `0` | Car mic routed to the Assistant via the `Carplay_Siri_1mic` speech scenario. Without it the Assistant hears silence |
| `NBT_BT_REFOCUS` | `0` | Request the car's Bluetooth source again after the Assistant closes the mic, so the reply is heard |
| `NBT_MIC` | `0` | Car microphone (also `/opt/aa/mic.disable`) |
| `NBT_KNOB` | `0` | iDrive controller to the phone |
| `NBT_CAR_GPS` | `0` | The car's GPS position to the phone (LOCATION sensor). See also `NBT_PHONE_GPS` / **Use Phone GPS** |
| `NBT_AA_CAMERA_CTX` | `692,1023,835` | iDrive contexts (`hmi.graphicalContext` visibleContext, logged in `nbt-aad-app.log`) that are camera views: Android Auto steps aside while one is up and comes back when iDrive leaves it, whatever the checkboxes. For the button-opened 360 / Top View, which neither reverse nor park assist reports. 1023 = an F-series NBTevo_Y24073J, 692 = the Supra's Top View. A widgetless untitled screen over Android Auto that is not listed is logged as `camera: context N ... add it to NBT_AA_CAMERA_CTX` |
| `NBT_AA_CAR_KEEP` | `1013,2026` | iDrive contexts that come up by themselves and go again, so Android Auto keeps the screen over them when nothing was pressed: iDrive goes straight back to Android Auto (at most 4 times in 10 s), instead of Android Auto stepping aside as for a camera or warning screen. 1013 is the `Bluetooth: <phone>` notice NBTevo_K shows each time the phone's Bluetooth SPP request completes (#426); 2026 is the same page, untitled, on an i3 I01 with NBTevo_Y21432J (#418). A list replaces the default, `none` empties it. The radio pages an FM frequency switch raises (523, 1325, `LT_Button_Ent_*`, #234) are always kept. |
| `NBT_AA_OWN_SOURCE` | on | IDrive's own screen right after nbt-aad asks for its audio source is not a car screen: when iDrive opens a screen (Media/Radio, context 20, or `Note`) within 2 s of the daemon's `audioconn -b` (state record field 6), Android Auto puts state 13 back once instead of stepping aside. Still up after that = a car screen, and it steps aside as usual. `0` = old behaviour (#466) |
| `NBT_LCI_MEDIA` | native audio | Only matters when set: `1` = **Native Functionality Media Controls Restore** on, `0` = off, whatever the Settings checkbox says (and even in native audio, where it is otherwise always on). On = the steering wheel's previous / next (`NBT_MFL_*`) become Android media keys in a non-Bluetooth audio mode. Default: **on whenever native audio is active** (browser mode - the Settings row is hidden then, because in browser mode iDrive's own keys command the Bluetooth source and are lost), otherwise on only with the Settings checkbox or the flag file |
| `NBT_PHONE_GPS` | `0` | Only matters when set: `1` = Use Phone GPS on, `0` = off, whatever the Settings checkbox says. On = no car GPS read, and no location / compass / GPS satellite / accelerometer sensors offered |
| `NBT_CAR_SPEED` | `0` | The car's wheel speed to the phone (CAR_SPEED sensor) |
| `NBT_CAR_GEAR` | `0` | The car's gear to the phone (GEAR sensor). Reverse-gear handling is `NBT_GEAR_ACTION` |
| `NBT_CAR_PARKING_BRAKE` | `0` | The car's parking brake to the phone (PARKING_BRAKE sensor) |
| `NBT_TOUCH_FWD` | `0` | Touch to the phone |
| `NBT_HIDE_IDLE` | `0` | iDrive gets the screen while no phone is connected. Off = overlay stays up for the whole run |
| `NBT_GEAR_ACTION` | `0` | Reverse-gear handling |
| `NBT_CTL` | `0` | Single-instance control port (UDP 127.0.0.1:52790) |
| `NBT_KEEP_PF` | set to `1` | Don't run `pfctl -d` at start. Only with the Android Auto rules in `pf.conf`: `pf_aa --install` adds both (see [Troubleshooting](#troubleshooting)) |
| `NBT_PF_AUTO=0` | Do not install the Android Auto packet-filter rules automatically. By default nbt-aad adds them once (pf_aa: four pass rules for TCP 5277 in /etc/pf.conf, backup in pf.bak, `NBT_KEEP_PF=1`) at the first start without `NBT_KEEP_PF=1`, instead of switching the whole filter off with `pfctl -d` at every start (#329). Settings -> Diagnostics -> Install / Check / Uninstall PF Rules still work; Uninstall also stops the automatic install (`pf-auto.off`), and a failed automatic install falls back to `pfctl -d` and is not retried until Install PF Rules is pressed (`pf-auto.failed`) |

### Advanced / experimental

Leave these unset unless you are testing.

| Setting | Effect |
|---|---|
| `NBT_AA_PORT` | TCP port the phone is told to use (default 5277). Port 52770 has been tried and failed on one car; under investigation |
| `NBT_AA_SURFACE` | LayerManager surface for the Android Auto picture (default `1282`, its own; `1280` = shared with the factory CarPlay as before v1.9.20) |
| `NBT_USB` | **Experiment, off.** Also the Settings checkbox **Android Auto over USB** (`/var/opt/aa/usb-aa`; a set `NBT_USB` wins either way, `0` forces it off; read at daemon start, so it applies at the next Start / Restart). `1` = Android Auto over USB through the head unit's own Android Open Accessory drivers, next to wireless. Not car-verified. With it on, an Android phone plugged in while the daemon runs is switched to accessory mode (`aoap-switch`, `/dev/android<bus><dev>`) as `Android` / `Android Auto`, and the session runs through io-usb (`NBT_USB_DIRECT`, on by default), or over `/dev/oap<bus><dev>` (`devc-serusb-aoap`) with `NBT_USB_DIRECT=0`. The phone then stays in accessory mode, so iDrive's USB media (MTP) doesn't see it until it is replugged. When the daemon stops it asks the phone to end a USB session (ByeByeRequest, waits up to 500 ms for the answer). After 3 sessions on one plug-in, replug it (a node that can't be opened or switched yet is retried every second and doesn't count as a session). USB and wireless share the one session: while a phone is on the cable the wireless thread leaves the Bluetooth links alone (`[Wireless] phone on the USB cable ...`, the same idle state as a car without a hotspot config); once USB gives up on the phone (out of tries or sessions, or switched by another client such as BMW's A4A) wireless is available again without unplugging it (`[Wireless] no phone for USB any more ...`) and a wireless connection that arrives anyway is refused (`USB Android Auto session running: refusing the wireless connection`); a phone plugged in during a wireless session waits until that session ends. Log: `[UsbAccessory] ...`. If the phone never answers, `NBT_USB_MANUFACTURER` / `NBT_USB_MODEL` change the identity sent |
| `NBT_RADIO_TILE` | **Opt-in, off.** The iDrive radio (DAB and FM) in the Android Auto media tile via Car Local Media (channel 18), off by default. Turn it on with the Settings checkbox **Show iDrive radio in Android Auto** (`/var/opt/aa/radio-tile`; a hand-made `/opt/aa/radio-tile` also counts) or `NBT_RADIO_TILE=1` / `on` / `yes` / `true`; `NBT_RADIO_TILE=0` / `off` forces it off whatever the checkbox says. Read when the daemon starts, and leaving the Settings page restarts nbt-aad, so the change applies at once. With a title (DAB DL+, FM RT+) the title is bold and the artist below it (the station name if there is no artist); without a title the station name is bold and the scrolling text below it. Picture: DAB slideshow, else station logo, else a neutral radio picture; on FM the DAB picture is shown only when FM plays the same programme (PI = DAB service id), else the neutral picture. After a new text the tile waits up to 3 s for its DL+/RT+, so the title does not follow the text. After a start (head unit, nbt-aad restart) the iDrive app passes on iDrive's own radio data (CDS `entertainment.tuner.statusCurrentSource` and `statusMetaInfo`) until the tuners report themselves: the audible source until the car's first source message, and for DAB the station, title and artist until the DAB tuner reports a station. Read-only, nothing is sent to the car. Known limits: songs without DL+ show as scrolling text alternating with the station's other texts; after a start on FM the station name follows with the FM tuner's next station report, which comes with its radio text (up to about 1–2 min); after a start on another source (Bluetooth, USB) a paused DAB tile shows "DAB" until DAB plays again. Tested on an F30 NBT Evo with SA 654, Android Auto 18.2.664604-release, Pixel 11 Pro. Log lines `[RadioTile] ...`, `[RadioTap] ...`, `[RadioText] ...` (every text and DL+ change), `[RadioCds] ...` (every iDrive radio record)  |
| `NBT_USB_DIRECT` | **On** whenever Android Auto over USB is on (the checkbox or `NBT_USB=1`); `0` / `off` / `no` / `false` = read the phone through `/dev/oap*` instead of libusbdi (io-usb). `devc-serusb-aoap` lets any client read the node (the media app's A4A handler opens it too) and a transfer that arrives while our read is not waiting can go to the other reader or be lost in the driver's queue: TLS records went missing in bursts and the phone dropped the session (car logs 2026-10-31). With it on, once the phone is in accessory mode the daemon stops `devc-serusb-aoap` (`[UsbDirect] stopped devc-serusb-aoap`), attaches to the accessory itself and keeps 8 reads queued. It also switches phones itself: the head unit asks a new USB device whether it speaks Android accessory only once, at plug-in, so a phone still set to "charging only" got no `/dev/android*` node and nothing happened until a replug. A device that has no node half a second after it appears is asked again through io-usb every second for up to 2 minutes (`[UsbDirect] usb0.N.0: AOA protocol 2: switch to accessory mode sent`); a device that leaves the request unanswered for a second is not a phone and is not asked again, and the head unit's own Microchip/SMSC devices (vendor 0424) are never asked. And it keeps `devc-serusb-aoap` from starting in the first place: it claims `/opt/mm/bin/devc-serusb-aoap` in the QNX path space and refuses every open of it, so the head unit's start of the driver fails (it logs that and leaves the phone alone, no retry) and the phone is opened as soon as it appears (`[UsbDirect] claimed /opt/mm/bin/devc-serusb-aoap`). QNX drops the claim when nbt-aad exits; `NBT_USB_CLAIM_DRIVER=0` goes back to stopping the driver after it has started. It also resets a phone that can't start a session (`[UsbAccessory] ...: resetting it`): one left in accessory mode keeps streaming its earlier session and ignores a new one, which used to need a replug. An accessory already plugged in when the daemon starts is reset before its first session, a session whose first frames can't be decrypted ends after 16 of them and resets the phone, and a phone that stays silent gets one more try and then a reset. At most 2 resets, then 2 minutes without one. Falls back to `/dev/oap*` if io-usb can't be reached; a phone can't be reset through that. Log: `[UsbDirect] ...` |
| `NBT_USB_OFFER` | **Test, off.** `1` = Wi-Fi stays the default and USB is offered, not forced. The USB watcher of `NBT_USB` runs next to wireless (Bluetooth advert and Wi-Fi as usual). A phone plugged in while no session runs gets Android Auto over USB at once. A phone plugged in during a Wi-Fi session is left alone (not switched to accessory mode) and a popup appears for 10 s: the volume pill's box, place and colours, with a Wi-Fi symbol, `>>>`, a light button holding the USB symbol and the iDrive controller (black disc, silver ring, four tilt chevrons), and a countdown bar that steps down once a second. No text. A knob push or a tap on the popup (neither reaches the phone) lets USB take over: the Wi-Fi session is ended with a ByeByeRequest first (reason 2, device switch: with reason 1, quit, a Galaxy A53 left the car's Bluetooth and did not come back on Wi-Fi after the unplug; up to 1 s for the phone's answer, so it knows the session ended on purpose and does not try to get back on Wi-Fi), then the phone is switched to accessory mode and the USB session starts; a Wi-Fi connection that arrives meanwhile is refused. A phone that does not answer the goodbye is switched anyway and its Wi-Fi session ends when the USB session starts. Doing nothing keeps Wi-Fi; the popup comes back only after an unplug (2 s without the phone) and replug. Time while iDrive has the screen does not count: a phone plugged in then gets its popup once Android Auto is back. If the phone has not come over USB 30 s after the press, Wi-Fi stays. When the Wi-Fi session ends with the phone still plugged in, USB takes it (the no-session rule). Ignored with **Android Auto over USB** ticked or `NBT_USB=1` (cable only) and with `NBT_WIRELESS=0`. The popup is its own Screen window on LayerManager surface 1284, in the Android Auto layer right under the volume pill (`usb_offer*.cpp`; the volume pill's code is unchanged). Through io-usb any USB device that is not a hub, stick, audio, HID, printer, camera, Apple or Microchip device counts as a phone while it waits, so an odd gadget on the port can bring up the popup. While the flag is on, the daemon also claims `/opt/mm/bin/devc-serusb-aoap` for its whole run (`NBT_USB_CLAIM_DRIVER`, default on), which is what keeps iDrive's own USB handler from switching the phone: iDrive's Android Auto over USB cannot start while nbt-aad runs, even with nothing plugged in. Read at daemon start. Log: `[UsbOffer] ...` |
| `NBT_BTSPP_DEV` | Use only this SPP node (default: scan `/dev/btspp0..7`) |
| `NBT_WPP_MODE=0\|1\|2` | Pin the Bluetooth handshake mode (default rotates 2, 0, 1 on failures) |
| `NBT_AP_CFG`, `NBT_AP_IF`, `NBT_AP_IP`, `NBT_AP_BSSID` | Hotspot config path / interface / address / BSSID (default: `iap2.cfg`, `iap2_Wifi.cfg` as fallback; `uap0`, 172.16.224.1) |
| `NBT_ALT_WIFI=DIRECT\|CARPLAY`, `NBT_WFD_IF`, `NBT_WFD_SSID` | **Default `CARPLAY`**; also the Settings checkbox **Use WiFi Direct Network** (= `DIRECT`; a set `NBT_ALT_WIFI` wins). `BOTH` was removed in v1.9.37 and now means `CARPLAY`. Which Wi-Fi the phone is offered, one per run with no fallback. `CARPLAY` (unset) = the CarPlay hotspot. `DIRECT` = the car's Wi-Fi Direct group only, no fallback (for cars without the CarPlay licence, where `iap2.cfg` is missing but `wfd0` runs because Miracast is coded): passphrase decoded from `/var/opt/conn/WFDPass.conf` (hex, XOR `NBTEvo0715`), SSID from `NBT_WFD_SSID`, `ifconfig <if>`, `mwud` 127.0.0.1:9096, or derived as `DIRECT-03-` + the WLAN device name from the WLAN persistency (the J29: `DIRECT-03-Toyota51807`). `NBT_WFD_IF` (default `wfd0`) and `NBT_WFD_SSID` pin the interface and the group name. The passphrase is logged once per value so it can be typed into a phone by hand. Not car-verified yet |
| `NBT_VIN` | The car's VIN (or its last 5 characters). Only used to derive the Wi-Fi Direct group name `DIRECT-03-<brand><last5>` when no file, mwud or the car's connection manager names it; normally read from the head unit's software-update records. The brand is the **Car manufacturer** setting (BMWi counts as BMW), so a wrong setting gives a name the car does not run |
| `NBT_SPP_UUID_CON` | Connect UUID registered with the car's SPP service (default = AA UUID) |
| `NBT_SPP_REREG_S` | While no Android Auto Bluetooth link is open, register the service again every this many seconds for 2 minutes, then every 30 s (default 5; `0` = off) |
| `NBT_WIFI_JOIN_WAIT_S` | Seconds to wait for the phone's TCP connect after it took the Wi-Fi details and closed Bluetooth (default 20, 5..90; was 8). iDrive suggests pairing again only after 3 such tries in a row |
| `NBT_BT_TRACE` | `1` = read-only Bluetooth diagnostics: log, with uptime, when the phone connects to / drops from the car over Bluetooth and which services it has (`DeviceListChanged: phone ... is connected`), to see why the phone does not open the Android Auto link after the car sleeps and wakes. Off by default, not car-verified |
| `NBT_VOICE_SCENARIO_NAME` | Speech scenario name, e.g. `Carplay_Siri_1mic_RefCh` |
| `NBT_BT_SRC`, `NBT_BT_SINK`, `NBT_BT_RELEASE=1` | Audio source/sink for Bluetooth mode (default `0x3a` / `0x1`); release the source when the phone leaves |
| `NBT_AUDIOCONN`, `NBT_AUDIOCONN_SUFFIX`, `NBT_AUDIOCONN_RETRIES` | `audioconn` path (default `/fs/sda0/opt/mm/bin/audioconn`), extra args, retries while the car refuses the source (default 6, max 20), pauses `NBT_AUDIOCONN_RETRY_S` (default 5) s growing by 2 s up to 12 s |
| `NBT_BT_ROUTE_DELAY_MS` | wait before the Bluetooth-source `audioconn` after a session starts (default 1500 ms, 0 = at once). Since v1.8.41 the request is single-flight, at most one `audioconn` runs at a time, and a session that ends cancels its pending request and retries (a phone reconnecting every few seconds used to stack `audioconn` processes until the head unit ran out of memory and rebooted) |
| `NBT_CHILD_NO_PRELOAD` | **On by default since v1.9.69.** `LD_PRELOAD` is removed for every child process the daemon starts (`audioconn`, `LayerManagerControl`, `pfctl`, `arp`, `ifconfig`), so they stop loading the graphics libraries they never use (`ldd:FATAL: Could not preload library libEGL_X.gpp.so`, `unknown symbol: kdMain`). `NBT_CHILD_NO_PRELOAD=0` keeps it, which is only useful when debugging a child. The start-up line `[Main] LD_PRELOAD=...` says which way it went |
| `NBT_TOUCH_CONNECT`, `NBT_TOUCH_PEER` | On by default since v1.8.47 (`NBT_TOUCH_CONNECT=0` turns it off; car-verified on a G11: gestures work under Android Auto): while Android Auto is on screen the touch socket is connected to the touch controller (the first touch PDU's sender, or `NBT_TOUCH_PEER=ip:port`), so BMW Gesture Control PDUs on the same UDP 30567 port go to iDrive instead of being swallowed: circle clockwise / anticlockwise = volume up / down, two fingers = next track or mute (as set in iDrive). Swipe right and point only close / confirm iDrive popups, so over Android Auto they normally do nothing (iDrive does not even enable them in the camera unless a popup is up); swipe left is ignored by iDrive. The learned address is kept in `touch-peer` in the data dir (`/var/opt/aa` on a hand install, `/var/opt/nbtapp/data/com.github.sq00ky.android-auto` with NBTApps, which falls back to the hand install's copy), so after the first touch every later start connects at once. Car-confirmed (G11, v1.8.43): the camera sends from `160.48.199.16:30501`, ~30 PDUs/s of `0xB5308006` hand coordinates plus `0xB5308005` gestures. Gestures that still reach the daemon are logged decoded (`[TouchFwd] gesture camera: rotate clockwise (volume up) (id 3)`). If Android Auto touch stops working, set `NBT_TOUCH_CONNECT=0` and delete `/var/opt/aa/touch-peer` |
| `NBT_BT_PLAY` | **Experiment, off.** `1` = once the car grants the Bluetooth source, wait `NBT_BT_PLAY_DELAY` ms (1500) and send SourceActivity PLAY to it (`AuxInBTAudio.DMMAudioSource` request 2), like picking Bluetooth audio in iDrive; `2` = also AVRCP START (`BlueMedia.SGMedia`). Log: `[BtPlay] ...`. Not car-verified |
| `NBT_BT_CONN` | ConnId of the car's Bluetooth source, requested through the ConnectionMaster (`audioconn -b <id>`, the iDrive HMI's call). Default `0xc7` (`audioconn -l`: `eSRC_A2DP ... AuxInBTAudio srcNr: 0x1`), car-verified on a MINI F60 since v1.8.38; `0` = the old focus form `-b 0x3a 0x1` (`NBT_BT_SRC` / `NBT_BT_SINK`) |
| `NBT_SDR_DROP` | AA channels left out of service discovery (default `9` in Bluetooth mode) |
| `NBT_RAM_LOG` | `1` | v1.8.67: the iDrive app logs to RAM (`/dev/shmem/nbt-aad-app.log`), fresh per run, capped at 5 MB; `0` = off. The daemon logs to RAM first (`/dev/shmem/nbt-aad.log`, 5 MB, then `nbt-aad.old.log`; at most two files; a restart appends, only the size limit rotates) and copies that to the USB stick / `NBT_LOG_FILE` every 2 s. Logging never makes the daemon wait; if lines come faster than they can be written, the newest are dropped and a `[Log] queue full` line says how many. `0`: the daemon still queues its lines but throws them away, except while a USB / `NBT_LOG_FILE` copy is open (then the RAM file is its staging file, from that moment on). `NBT_NO_LOG` / Disable logging turns every log off, queue included |
| `NBT_AUDIO_MODE` | `bt` (default again since v1.8.66), `browser` (car-verified; the default in v1.8.61..v1.8.65) or `a2i`. `browser`: Android Auto sound comes over the Android Auto connection instead of Bluetooth and plays through the car's browser audio source (see [Browser audio mode](#browser-audio-mode)). `bt`: media, prompts and Assistant stay on Bluetooth A2DP. Unset follows `NBT_AUDIO_BT` if that is set (`1` = `bt`, `0` = `a2i`) |
| `NBT_BROWSER_CONN`, `NBT_BROWSER_IDLE_S`, `NBT_BROWSER_PROMPT_IDLE_MS`, `NBT_BROWSER_REFOCUS`, `NBT_BROWSER_PCM`, `NBT_BROWSER_RATE`, `NBT_BROWSER_FRAG`, `NBT_BROWSER_FRAGS`, `NBT_BROWSER_ASOUND` | Browser mode: connection id (default `0xb8`, `0` = don't route), release the source after N s without sound once AA media has played (default `10`, `0` = keep it until the session ends), release it N ms after a prompt or system sound when no AA media is playing (default `1000`, `0` = use the 10 s rule), ask for it again when the mic closes (default on), `card:device` instead of the preferred device, device rate (default `48000`; this car's browser device takes 22050..44100, so 44100 is used), fragment size in bytes (default `4096`, rounded down to a power of two: A2I refuses any other size), fragment count (default `5`; if the device refuses, the daemon tries twice the count, then 8 fragments of twice the size), shim path (default `/opt/mm/lib/libasound/libasound.so`) |
| `NBT_DUCK_DB`, `NBT_DUCK_ATTACK_MS`, `NBT_DUCK_HOLD_MS`, `NBT_DUCK_RELEASE_MS`, `NBT_MEDIA_GAIN_DB`, `NBT_GUIDANCE_GAIN_DB`, `NBT_SYSTEM_GAIN_DB` | Browser mode ducking: media level under a prompt or system sound (default `-12` dB), ramp down / hold / ramp up (default `80` / `600` / `500` ms), fixed per-stream gains (default `0` dB) |
| `NBT_SYSTEM_SINK` | `1` / `0` forces the SYSTEM_AUDIO sink (ch 16) in / out of service discovery (default: in browser mode only) |
| `NBT_BROWSER_WAIT_MS` | Browser mode: wait up to this long for a block of a playing stream that arrives a little late instead of padding it with silence (default `30`, max `60`, `0` = pad at once). Only when the device holds enough to cover the wait: the last write blocked, or the mixer is at least the wait + a block + 20 ms ahead of real time (on the car the shim never blocks and the mixer runs ~150 ms ahead). The 10 s stats show `[Browser] wait room: writes that blocked .. of .., lead over real time ..-.. ms`; real gaps fade instead of clicking |
| `NBT_BROWSER_PREROLL_MS` | Browser mode: hold each AA stream at its start until this much audio is queued, or its first audio has waited this long (default `60`, max `200`, `0` = play at once; a media START still holds for `NBT_BROWSER_MEDIA_PREROLL_MS`). The phone sends in real time with no burst at the start, so without it a stream has no cushion and every frame that arrives a little late becomes a ~4 ms hole (`ran dry: a block got 857 of 1024 frames`), heard as crackle in prompts and Assistant replies. A stream that runs empty while playing is held again. Adds about one frame period (~43 ms) to the start of a prompt. The 10 s stats show `[Browser] pre-roll holds media/guidance/system: ..`, the session summary `[Feature] preroll=..` |
| `NBT_BROWSER_MEDIA_PREROLL_MS` | Browser mode: after each AA media START, hold until this much media is queued (default `350`, `0`..`600`; `0` = only `NBT_BROWSER_PREROLL_MS`). The phone sends in real time, so the queue it keeps for the rest of the stream is what was queued when playback began; after an Assistant session it restarts media with only ~190 ms, and every 300+ ms gap in its sending then runs dry. The hold ends at most 250 ms past the target, or, with deferred acks, when the queue holds the whole ack window (`NBT_AA_MAX_UNACKED`, less one frame) and has not grown for 150 ms: the phone is blocked on acks. With the default window (683 ms) that exit only matters for a target above ~640 ms; a stop below the window is a gap in the phone's sending, and the hold goes on. A dry-out mid-stream still holds only `NBT_BROWSER_PREROLL_MS`. Costs that much extra delay when music starts. Log: `[Browser] media start cushion: .. ms queued after holding .. ms (target reached / timed out / the phone stopped at its ack window; window .. frames; longest gap in the phone's sending .. ms)` |
| `NBT_BROWSER_DRIFT` | Browser mode: `0` turns off clock-drift correction for AA media. On by default: for the first 10 s of a stream it learns how much audio the phone keeps queued, then trims the media resampler by up to ±500 ppm (under 1 cent of pitch) to hold that level, so a phone whose clock runs slow doesn't drain it and crackle after half an hour, and a fast one doesn't make the delay creep up. The 10 s stats show `[Browser] media drift (PI): trim .. ppm, queue .. ms, target .. ms, off by .. ms, phone clock .. ppm`. With the Entertainment input at 48 kHz (`NBT_BROWSER_ENT_RATE` / the "Entertainment audio at 48 kHz" checkbox) it is off by default, so the media is copied without resampling, and the catch-up (`NBT_BROWSER_CATCHUP_PPM`) handles a backlog instead; `1` keeps it on there too. If that input opens at another rate after all, it comes back on by itself |
| `NBT_BROWSER_CATCHUP_PPM`, `NBT_BROWSER_CATCHUP_FLOOR_MS` | Browser mode, only while drift correction is off (by default with the Entertainment input at 48 kHz, or `NBT_BROWSER_DRIFT=0`). For the first 10 s of a media stream the catch-up learns how much the phone keeps queued, never less than `NBT_BROWSER_CATCHUP_FLOOR_MS` (default `400`, `100`..`900`). When the queue grows well above that (after a dry-out the phone sends extra, or clock drift), it plays `NBT_BROWSER_CATCHUP_PPM` faster (default `5000` = 0.5 %, about 9 cents; `0`..`20000`, `0` = drop only) until the queue is back, then copies again; a queue far above it is dropped in one go. Off with `NBT_BROWSER_BACKLOG_TRIM=0`. Log: `[Browser] media catch-up #..: queue .. ms` / `media catch-up done` |
| `NBT_BROWSER_DRIFT_LOOP` | Browser mode: which loop sets the drift trim. Default `pi`: proportional-integral, holds the queue on its target (within ~1 ms in the one-hour simulation) and its integral settles on the phone's clock error, logged as `phone clock .. ppm` and in the session summary `[Feature] drift_loop=pi .. phone_clock=..`. `p` = the proportional trim alone, which sits ~0.1 ms off target per ppm of drift (10 ms at 100 ppm, 30 ms at 300 ppm) and gives no clock estimate |
| `NBT_AA_DEFER_ACKS`, `NBT_AA_MAX_UNACKED`, `NBT_AA_ACK_FORCE_MS` | Browser mode: `0` acks AA audio frames on arrival again. On by default: a frame is acked once the mixer has taken it, as Google's head unit does, so the phone can run at most `NBT_AA_MAX_UNACKED` frames ahead (default `16`, was `10`; `4`..`64`; audio sinks only; below 4 every frame would end in a gap) and is paced by the car's clock. A frame unacked for `NBT_AA_ACK_FORCE_MS` (default `1000`, `0` = never) is acked anyway, so no device or a late grant slows the phone but never stalls it. Log: `[AASession] deferred audio acks, last 30 s: ..` and the session summary `[Feature] deferred_acks=on .. window_full=..` (how often the phone was held back). A phone held to the window keeps about window x frame length of media queued (~683 ms for 16 frames, ~427 ms for the old 10), so the media drift loop's target cap is raised to cover it (`[Browser] media drift: target cap raised to .. ms`); without that the loop would pin its trim at +500 ppm |
| `NBT_BROWSER_PRIO` | Browser mode: priority of the mixer thread, default `15` (above the default 10 the HMI and video threads run at, below the USB reader's 21), `0` = leave it alone. The mixer must write every ~23 ms, and with deferred acks it also paces the phone. The 10 s stats show `[Browser] mixer timing: block 23 ms, longest gap between writes .. ms, late gaps (> 46 ms) .., session .., thread priority ..`: late gaps eat the device's ~92 ms of headroom. The car's own audio threads (`pidin` on `io-audio`, `dev-libasound`) should stay above this value |
| `NBT_AA_MINOR` | Experiment: the Android Auto protocol minor version the daemon asks for, default `6` (1.6). Google's own head unit asks for `7`; the phone has answered 1.7 with status 0 in every car log either way. Only the number changes. Log: `[AASession] >>> VersionResponse: Major=1, Minor=7, Status=0 (SUCCESS; we asked for 1.6)` (a non-zero status now shows as `REFUSED` with a warning) and `[Feature] aa_version: asked 1.6, phone 1.7, status 0` |
| `NBT_AA_ACK_TIMES` | `0` leaves the arrival time out of AA audio acks. On by default: each audio ack carries the time its frame arrived (wall clock, ns), as Google's head unit sends it (Ack field 3); the phone may use it to measure latency. Video acks carry none, as on Google's head unit. Any mode |
| `NBT_GUIDANCE_RATE` | Browser mode: the only rate the guidance sink (ch 8) offers, default `48000`. The template offers 16 and 48 kHz and the phone picks one without asking (it took 48 kHz on the car), so a single offer leaves no doubt. `16000` offers only that; `0` keeps both offers. Log: `[SDR] channel 8 guidance sink: offering 48000 Hz only ..` |
| `NBT_AA_UNDERFLOW_REPORT` | Browser mode: `0` stops telling the phone when a stream ran dry. On by default: when a playing stream that has already sent audio leaves a mixer block short (padded with silence), the phone gets an AudioUnderflowNotification (`0x800b`), once per dry spell, as Google's head unit does. What the phone does with it isn't known yet. Log: `[Browser] media ran dry ..`, `[AASession] media ran dry: AudioUnderflowNotification (0x800b) #N ..`, 5 s later `[Browser] 5 s after media underflow #N: the phone sent X ms of audio in 5000 ms, queue now Y ms` (X above 5000 = it sent extra), and the session summary `[Feature] underflow_reports=on ..` |
| `NBT_BROWSER_RESAMPLER`, `NBT_BROWSER_SPEEX_Q`, `NBT_BROWSER_RESAMPLER_FILE` | Browser mode: how the AA streams are converted to the device rate. Default `speex`: the speexdsp resampler (see [Third-party code](#third-party-code)), quality `5` (0..10; 80-tap filter, ~100 dB stopband), flat to ~19.5 kHz with no aliasing and no treble wobble under the drift trim. `linear` = the old linear interpolation (about -2.9 dB at 15 kHz, 22-24 kHz folding back as an audible alias). To compare by ear while music plays: `echo linear > /tmp/nbt_resampler` (or `speex`), `rm /tmp/nbt_resampler` to go back; the file is read once a second (`NBT_BROWSER_RESAMPLER_FILE` moves it, empty = off). The 10 s stats show `[Browser] resampler speexdsp: X ms CPU per s (Y %), output/input vs rates media/guidance/system ..`; speex that takes over 25 % CPU or produces the wrong number of frames (over 2 % off) falls back to linear for the session, with a warning |
| `NBT_BROWSER_FORCE_RATE` | Browser mode experiment, off by default: ask the browser device for this rate (e.g. `48000`) even though it reports 22050..44100, so the 48 kHz AA streams play without resampling. The log says whether the device took it; if the car refuses, the device doesn't open and there is no AA audio that session (reason in `sloginfo`) |
| `NBT_SPEECH` | Play AA guidance (ch 8) on an A2I endpoint. In browser mode each prompt gets its own audio focus on the car's nav prompter, so the radio is ducked, not muted. While AA media plays, prompts stay in the browser mix (media ducked). On by default in browser mode (`0` = off, guidance in the browser mix), off in Bluetooth mode (`1` = on). See [Navigation prompts over the radio](#navigation-prompts-over-the-radio) |
| `NBT_SPEECH_EP` | Endpoint for the prompts. Default in browser mode `/input_mono_0`, the car's nav prompter; in Bluetooth mode `/input_stereo_AirPlayAlt`. `/input_mono_*` endpoints are opened mono, all others stereo |
| `NBT_SPEECH_SRC`, `NBT_SPEECH_SINK` | Focus requested for each prompt, `audioconn -b <src> <sink>`. `SRC` default in browser mode `0x1a` (`eSRC_NAV_AUTO`), in Bluetooth mode `0`. `0` = no focus request (Bluetooth mode: audio plays at once; browser mode: guidance stays in the browser mix). `SINK` default `0x1` (speakers) |
| `NBT_SPEECH_BT` | `1` = the **Prompts on car radio (BT, beta)** checkbox (`/var/opt/aa/speech-bt`; a set `NBT_SPEECH_BT` wins either way). Bluetooth audio mode only: turns the speech path on with the browser defaults (`/input_mono_0`, `0x1a`, sink `0x1`) and keeps channel 8 as GUIDANCE. Unset = off, the BT default (prompts over A2DP as before). |
| `NBT_SPEECH_HOLD_MS` | The focus is released this long after the queued audio has played, then the endpoint is closed (default `500`, `0`..`5000`) |
| `NBT_AUDIO_STAGE`, `NBT_MEDIA_RATE`, `NBT_ROUTE_MODE`, `NBT_ROUTE_MEDIA`, `NBT_ROUTE_NAV`, `NBT_ROUTE_SINK` | A2I pipeline (`NBT_AUDIO_BT=0` only). Stages 0-2 are car-stable but not audible yet. Test parked only |
| `NBT_VERBOSE=1` | Full logging for debugging: every Android Auto frame and its first bytes, TLS records, pings, video frames, the raw Bluetooth Wi-Fi handshake bytes, the car's GPS position, the phone's full Bluetooth address and raw DSI payloads. Off by default, so a log posted on GitHub does not show where the car is (#324); turn it off again afterwards |
| `NBT_MIC_DUMP=1` | Dump captured mic PCM |
| `NBT_VID_INSETS=top,bottom,left,right\|off` | Phone UI insets, calculated from the video canvas and panel size: on 1280x480 `0,240,0,0` at 720p and `0,180,0,0` at 480p. MINI round display (`1180_480` coding) side insets: 40 px at 720p (car-verified on a MINI F60), 25 px at 480p. `off` keeps the manifest's insets |
| `NBT_TOUCH_OX` / `NBT_TOUCH_OY` | Touch offset in canvas pixels (default 0; MINI `1180_480` round display: x -20 at 720p, tester-verified on a MINI F60; -12.5 at 480p) |
| `NBT_VID_DPI` | Video DPI; wins over Settings > Screen & controls > Display density (default 140 at 720p, scaled with the canvas: 88 at 480p, 210 at 1080p; MINI `1180_480` round display 152 / 95 / 228; `0` = phone default). Higher = bigger picture but less room: Android Auto gets 480 x 160 / DPI dp of height (549 dp at 140, 480 dp at 160). From about 150 up the rail can run out of height and the mic slides under the 4th app icon; `NBT_RAIL_HIDE=all` gives it back some room |
| `NBT_RAIL_HIDE` | Ask the phone not to draw its clock, phone signal and/or battery level at the top of the rail, so the rail icons get more height: `all`, or any of `clock,signal,battery` (default: unset, all shown). The number of rail icons itself is the phone's choice; the head unit cannot set it |
| `NBT_VID_RES` | Video profile: `1` = 800x480, `2` = 1280x720 (default), `3` = 1920x1080. Unset or invalid values use `2`. Sets what the phone renders, the decoder size and the touch coordinates together. `1` is car-verified on an F22 (softer, but Google Maps' 3D buildings run more smoothly); `3` crashed a 2 GB head unit and the phone only sends 1080p on 5 GHz Wi-Fi, so it is an experiment |
| `NBT_VID_MW`, `NBT_VID_MH` | Manual video margin width / height overrides (0 by default at 480p / 1080p) |
| `NBT_VID_SRC_H`, `NBT_VID_DST_H` | Manual decoder / renderer height overrides. Defaults follow the video profile and panel size |
| `NBT_VIDEO_DUMP=1` | Raw H.264 to `/tmp/aa_video.h264` (4 MB cap) |
| `NBT_MMR_WAIT_S` | Wait for the MM-Renderer at start (default 90) |
| `NBT_MMR_SPAWN` | Start the MM-Renderer ourselves when none is running (default 1, 0 = never): at once on a car without CarPlay coded (no `/var/opt/conn/carplay/carplay.ini`), where the head unit never starts it; with CarPlay coded, only if none is running `NBT_MMR_BOOT_S` after boot (CarPlay coded but not active, e.g. its activation removed by a software update). A running one is never started twice. One we start is stopped when nbt-aad exits; its pid is kept in `/dev/shmem/nbt-aad-mmr.pid` so a restarted nbt-aad can stop it too |
| `NBT_MMR_BOOT_S` | With CarPlay coded: how long after boot the head unit's own MM-Renderer is waited for before nbt-aad starts one (default 60; the Supra's is up ~23 s after boot) |
| `NBT_PURGE_ALL=1` | Destroy every MM-Renderer context, not only `aadvideoctx*`/`cpvideoctx*` |
| `NBT_TOUCH_SX/SY/OX/OY`, `NBT_TOUCH_W/H`, `NBT_TOUCH_IDLE_MS`, `NBT_TOUCH_CFG_H`, `NBT_TOUCH_PORT` | Touch scale/offset, clamp (1280x720), stuck-finger release (400 ms), declared height (720), UDP port (30567) |
| `NBT_TOUCH_PROBE=1`, `NBT_TOUCH_PROBE_SECS` | Log raw touch frames only |
| `NBT_KNOB_RAW=1` | Log every raw controller message |
| `NBT_MOST_LOG=1` | Log what the MOST client sees, tagged `[MOSTLOG]`: the registry, then for each message type the first 3 and then payload changes, at most 200 lines per type. For working out the car's signals from a drive. With `NBT_KNOB=0` too, the client still starts, for the log alone. The old `NBT_CCS_DEBUG=1` / `NBT_CCS_ALL=1` switch this on |
| `NBT_FAVOURITE_PROBE=1` | Log every status frame from function block 0x15, tagged `[FavProbe]`, to find out whether and under which function a car sends the favourite keys. Off by default. It takes the MOST client's message tap, so `NBT_MOST_LOG` cannot attach while it is on |
| `NBT_GEAR_REVERSE` | Gear value for R (default 2; car codes 3 P, 1 N, 2 R, 5 D) |
| `NBT_NEUTRAL_RESUME_S`, `NBT_GEAR_NEUTRAL` | Manual gearbox: seconds in neutral straight after reverse before Android Auto comes back over the park-assist view (default `5`; `0` = off). Leaving neutral or going back into reverse cancels it; not after you exited Android Auto. Gear value for N (default 1). Log: `[Gear] ... reverse -> neutral`. Not car-verified |
| `NBT_REVERSE_FOCUS=1`, `NBT_BACK_HOLD_FOCUS=1` | Also tell the phone it lost the screen in reverse / on BACK hold |
| `NBT_CP_HANDOFF=0` | Turns off the CarPlay hand-off (screen window and decoder created at start and never retuned for CarPlay, as before v1.8.32) |
| `NBT_CP_COMPAT` | `1` / `0` overrides the **CarPlay compatibility** Settings checkbox (`/var/opt/aa/carplay-compat`), read at start (v1.9.57) |
| `NBT_CP_YIELD`, `NBT_CP_PURGE`, `NBT_CP_WINGRP` | `1` / `0` override CarPlay compatibility for one fix: yield to CarPlay completely, destroy (1) or detach (0) the factory CarPlay decoder context, CarPlay's window in our window group (1) or top-level (0) |
| `NBT_CP_LIVE_RETUNE=0` | Do not give the decoder CarPlay's settings when CarPlay takes the screen during a live Android Auto session (v1.8.37) |
| `NBT_SPEECH_OWN_CHANNEL=1/0` | Native audio: navigation prompts on the car's nav prompt channel (navigation volume) also while Android Auto music plays; the car mutes the music for the prompt. The default; the iDrive checkbox "Nav prompts mixed into Music" (off by default) turns it off; `0` keeps prompts in the music mix with the music ducked, as in v1.9.78-v1.9.116 |
| `NBT_BROWSER_ENT=1/0` | Native audio: music on the car's Entertainment source (BON_BROWSER_ENT, connection `0x1d0`) through A2I `/input_stereo_0`: the default since v1.9.124. `0` (or the iDrive checkbox "Disable Entertainment audio source") goes back to the browser source `0xb8`; if `/input_stereo_0` does not open, nbt-aad falls back to the browser source by itself. `NBT_BROWSER_ENT_EP` picks another A2I input, `NBT_BROWSER_CONN` another connection |
| `NBT_BROWSER_ENT_RATE=44100/48000` | Native audio, Entertainment source: the rate the A2I input opens at. Default `44100` (the phone's 48 kHz media is resampled), or `48000` when the iDrive checkbox "Entertainment audio at 48 kHz" is ticked; a value here wins over the checkbox, any other value is ignored. At `48000` the media plays without resampling and `NBT_BROWSER_DRIFT` defaults to off. An input that refuses 48000 opens at 44100. Start-up line: `[Browser] Entertainment input rate: ..` |
| `NBT_PTT_ASSISTANT=0` | Turns off the long press of the steering-wheel voice button starting the Google Assistant (on by default since v1.9.117; a short press stays iDrive's own voice) |
| `NBT_MFL_NEXT`, `NBT_MFL_PREV`, `NBT_MFL_PLAYPAUSE` | Steering-wheel buttons (MOST 15/02) that become Android's next / previous / play-pause media keys: `fkt` or `fkt:value`, hex as the recon log prints them (`511:2`), several separated by commas (`511:2,C31`). A `:value` maps one direction of a roller that carries both on one function; without it any change away from 0 is a press. Defaults: `511:2,C07:2` next, `511:1,C07:1` previous (511 = the steering-wheel skip buttons, J29; C07 = the head unit's own previous / next buttons, `01` previous / `02` next, car log) - setting one replaces that key's defaults, and `NBT_MFL_*= ` (empty) unmaps a key. Only forwarded with **Native Functionality Media Controls Restore** (`NBT_LCI_MEDIA`) on and `NBT_AUDIO_MODE` not `bt`. `NBT_MFL_LOG=0` stops the per-change log line. See `car/mfl.hpp` |
| `NBT_AA_BROWSE=1` | Experiment, off: advertises the Android Auto media browser service (channel 17, descriptor field 11) with an empty config and logs every message the phone sends there. Nothing else uses it. See the v1.9.37 entry |
| `NBT_GPS_ACCURACY_M` | A fixed accuracy for every car GPS fix, in metres, 2 to 499 (default: HDOP x 5 m, at least 2 m; 10 m when a fix has no usable HDOP) |
| `NBT_NIGHT_MODE=0/1`, `NBT_DRIVING_STATUS=0` | Sensor values. Night mode follows the car by default (`vehicle.dayNightChangeOver` via the iDrive app); `NBT_NIGHT_MODE` forces day (0) or night (1) |
| `NBT_BT_ADDR` | The car's own Bluetooth adapter address (`AA:BB:CC:DD:EE:FF`), advertised to the phone in service discovery. Calls are Bluetooth HFP, never an Android Auto channel, so in native audio and over USB this is what makes the phone connect hands-free to the car; without it calls stay on the handset (issue #385). Also read from `/var/opt/aa/bt-addr`. Normally not needed: the daemon reads the car's own address from the head unit (`/var/opt/conn/bdaddr.txt`, the file its Bluetooth stack declares in `pss_config.cfg`) |
| `NBT_CAR_MAKE/MODEL/YEAR`, `NBT_VEHICLE_ID`, `NBT_HU_MAKE/MODEL`, `NBT_SW_VERSION` | Single identity fields |
| `NBT_DRIVER_SIDE` | `left` or `right`: the driver's side Android Auto is told (default: left; nothing reads it from the car) |
| `NBT_CARPLAY_INI` | Read a different `carplay.ini` (never the factory template in `/opt/conn/data/carplay/`) |
| `NBT_CTL_PORT` | Control port (default 52790) |
| `NBT_KOMBI_NAV` | `1` / `0` forces the cluster/HUD arrows on / off, whatever the menu checkbox says (default: the checkbox) |
| `NBT_KOMBI_NAV_APPROACH` | When a maneuver shows: `idrive` (default): on a 6WA with the guidance in the HUD (its picture field measured at 126x77), a far view the whole way - a straight arrow, the next maneuver's symbol small beside the distance, no street, no lanes; with lanes to show (`NBT_HUD_LANES`) the far view with lanes instead, as the factory navigation's approach: that arrow with the symbol on its tip, the street and the lanes - and the near view (the junction view, or the arrow, with the street and the lanes, `NBT_HUD_LANES`) at <= 10 s or <= 100 m (roundabouts: the main prompt `NBT_KOMBI_NAV_MAIN_S` or `NBT_HUD_NEAR_M`); the song title (`NBT_KOMBI_MEDIA`) then shows only without guidance. In the cluster, on the J29 and until the field is measured, the same as `time`. `time`: by the phone's seconds to it; `distance`: within `NBT_KOMBI_NAV_APPROACH_MI`, hidden again a little further out; `off`: at once. Set, it wins over Settings > Cluster & HUD > **Show directions** (unset: that page's choice, default `idrive`) |
| `NBT_KOMBI_NAV_WARN_S`, `NBT_KOMBI_NAV_MAIN_S` | `time`: seconds before the maneuver it shows (default `50`, `10`..`120`) and is shown again (default `20`, `0`..`60`, below the first; `0` = never again). Shown again turns the 6WA's nav panel back on, if it was dismissed with the stalk button |
| `NBT_KOMBI_NAV_MWAY_WARN_M`, `NBT_KOMBI_NAV_MWAY_MAIN_M` | `time`: off-ramps and forks also show this many metres before them (default `2000`) and again at (default `1000`), `200`..`5000` |
| `NBT_KOMBI_NAV_APPROACH_MI` | `distance`, and `time` when the phone sends no seconds: show a maneuver only within this many miles (default `1`, `0.1`..`9.9`; `0` = at once). On its own (without `NBT_KOMBI_NAV_APPROACH`) it means `time`, and `0` means `off`. Set, it wins over Settings > Cluster & HUD > **Show directions** |
| `NBT_NO_LOG` | `1` turns every log sink off (daemon RAM + USB log, stdout/stderr, app log and slog), the same as ticking **Disable logging (performance test)**; it wins over the checkbox. Useful to measure whether logging costs anything; the one-shot `--pf-*` / `--license` / `--screenshot` commands keep their output |
| `NBT_KOMBI_MEDIA_DIR` | J29 song title: the arrow, as the KOMBI direction enum (default `0` = none; `1` straight on) |
| `NBT_KOMBI_MEDIA_DIST`, `NBT_KOMBI_MEDIA_UNIT` | J29 song title: the distance text (default empty) and its unit byte (default: the template's). With direction `0` the cluster shows neither |
| `NBT_KOMBI_MEDIA_CHARS` | J29 song title: longest title shown (default `40`, `1`..`60`; longer ones end in `...`) |
| `NBT_KOMBI_BIDI` | J29 cluster and HUD: Hebrew, Arabic and other right-to-left street names, song and podcast titles are put in drawing order (Unicode bidirectional algorithm) before they are sent, as the cluster draws text left to right as it gets it. `0` sends them in typing order. Arabic letters are not joined |
| `NBT_KOMBI_MEDIA_CYCLE` | J29 song title, search mode: `dir` or `unit` steps that value (`NBT_KOMBI_MEDIA_CYCLE_FROM` / `_TO`, every `NBT_KOMBI_MEDIA_CYCLE_S` s, default 8) with `[d N]` / `[u N]` in front of the title; a value the KOMBI refuses is skipped |
| `NBT_KOMBI_TRACKS` | Android Auto track title in the instrument cluster's track list and the thumb-wheel press on Previous / Next title (J29, native audio only). Default: follows **Native Functionality Media Controls Restore**; `1` / `0` wins either way |
| `NBT_KOMBI_TRACKS_MODE` | `slot` (default): the title is written into iDrive's own title text model. `list`: iDrive's list is answered with a list naming a text model of our own (not shown by the cluster so far) |
| `NBT_KOMBI_TRACKS_PRESS` | With `NBT_KOMBI_TRACKS=1`: the steering-wheel function whose press picks the row under the cluster list's cursor (default `C31`, the thumb-wheel press; `0` = off; `fkt[:value]` hex as the `[MFL]` log prints it) |
| `NBT_KOMBI_TRACKS_IF`, `NBT_KOMBI_TRACKS_INDEX` | Override the capture interface. By default the daemon uses the interface for an on-link route to the KOMBI, or `vlan73` if it cannot find one. The default text model index is `0x7E01`. |
| `NBT_KOMBI_LIST` | Our **own** list instance on the KOMBI (0xB00E): rows **Previous / the track title / Next**, header = the app name (or `App - Artist` when it fits the text model), drawn in the cluster's media pop-up. The **title row is display-only** (kl3): the cursor only ever sits on Previous or Next, the thumb wheel moves it (MOST 15/02 fkt `C30`, one step per excursion from `7f`) and a press (`C31`) is Previous -> AA previous or Next -> AA next - there is **no play/pause**. Only a wheel turn opens the pop-up (`NBT_KOMBI_LIST_SHOW_ON_TRACK` opts back in to opening on a track change; the car's HUD mirrors this pop-up, which is why the default is silent), and it **fades** (`NBT_KOMBI_LIST_SHOW_MS`) on the same instance. On by default on a J29 Supra and with the HUD profile **BMW G-series** (`g30`; #431, #472); `1` / `0` turns it on / off on any car. Needs iDrive to let a second client create an instance - if the cluster refuses, the feature disposes what it made and gives up after 3 refusals (`[KombiList]` lines in the log) |
| `NBT_KOMBI_LIST_SHOW_MS` | With the cluster list on (J29 / BMW G-series default, `NBT_KOMBI_LIST`): how long the pop-up stays up after the last wheel step / track change while it is open, default `5000`; `0` = never fade. The instance and the TCP socket stay alive either way - only an AA disconnect or the daemon's stop disposes |
| `NBT_KOMBI_LIST_SHOW_ON_TRACK` | With the cluster list on (J29 / BMW G-series default, `NBT_KOMBI_LIST`): `1` opens the pop-up on every track change and on pause/resume (the kl2 behaviour). Default `0`: a track change only refreshes the texts and the list on our instance - no `0x2E` open - so nothing pops up unless the thumb wheel rolls. On the car the HUD mirrors the cluster's list pop-up, so the default avoids the song list appearing on the HUD |
| `NBT_KOMBI_LIST_RTL_CHARS` | With the cluster list on (J29 / BMW G-series default, `NBT_KOMBI_LIST`): the longest header or title line with right-to-left letters (Hebrew, Arabic, ...), in characters, default `24` (`0` = off, else `4`..`60`). The cluster cuts off what does not fit on the right of a line, which is the beginning of a right-to-left one, so a longer title is cut at its end and ends in `...`, and the header keeps the app name without the artist. Lower it if the first letters are still cut off, raise it if there is room left. Off with `NBT_KOMBI_BIDI=0` |
| `NBT_KOMBI_LIST_HOST`, `NBT_KOMBI_LIST_PORT` | With the cluster list on (J29 / BMW G-series default, `NBT_KOMBI_LIST`): the KOMBI address (default `160.48.199.96:30502`). For the emulated cluster / a port forward |
| `NBT_F_KOMBI_LIST` | **EXPERIMENTAL, F-series (6WA / 6WB cluster on MOST), issue #434.** The Android Auto track in the cluster's thumb-wheel pop-up (in the HUD instead when the HUD is on). iDrive sends no list for the Android Auto source; this sends the same list iDrive sends for Bluetooth (MOST `CA/00` fkt C02 rows Previous / the title / Next, C03 cursor, C01 header, Status to the KOMBI) from nbt-aad's own MOST address, while Android Auto is the car's audio source: nbt-aad reads the ConnectionMaster table (MOST `03/00` fkt C03) and shows the list while its own connection is in it (playing, paused or muted), and leaves the wheel to iDrive once another source (FM, DAB, Bluetooth, USB) has the speakers. Until the car has sent that table, it goes by the phone's play-state (`NBT_F_KOMBI_LIST_PAUSED_MS`). A wheel turn opens it with the cursor on Previous (up) or Next (down), a press on it is Android Auto previous / next (not when Native Functionality Media Controls Restore is off), and it closes `NBT_F_KOMBI_LIST_SHOW_MS` after the last wheel event. **Unset = automatic:** on when the MOST registry shows a KOMBI on the ring (the HUDTerminal `82/00` host the HUD arrows use) and iDrive's `CA/00`, so a J29 or G30 (cluster on Ethernet) never sends; not with the J29 list on, not in Bluetooth audio mode. `1` = on whatever the registry says, `0` = off. `[FKombiList]` lines in the log say which and why |
| `NBT_F_KOMBI_LIST_PAUSED_MS` | With the F-series list, only until the car has sent its ConnectionMaster table (`03/00` C03; normally right after start-up): how long a pause of Android Auto still counts as Android Auto being the audio source, default `30000` (`0` = only while playing). Once the table has arrived, the real source decides and this is not used |
| `NBT_F_KOMBI_LIST_TITLE_SETTLE_MS` | With the F-series list: the title settle window, default `400` (max `5000`, `0` = off). A new title goes up at once; a return to the title shown just before it within this window (during a skip some phones send the old title again for a moment) and an empty title (a gap between tracks) must hold this long first, so the pop-up never flashes the old title or closes between tracks |
| `NBT_F_KOMBI_LIST_STOPPED_MS` | With the F-series list: how long a stop straight after playing still counts as playing, default `1500` (max `10000`, `0` = a stop closes the pop-up at once). Spotify reports stopped between tracks (a skip or a track end) before the next one plays; without this a press on Next closes the pop-up instead of showing the next title |
| `NBT_F_KOMBI_LIST_SHOW_MS` | With `NBT_F_KOMBI_LIST=1`: how long the pop-up stays up after the last wheel event or press, default `4000` (iDrive's own is ~4 s), `500`..`30000` |
| `NBT_F_KOMBI_LIST_TITLE_UNITS` | With `NBT_F_KOMBI_LIST=1`: the title's length limit in UTF-16 characters, default `25`, as iDrive cuts its own Bluetooth titles (no `...`). The KOMBI silently drops a list with a longer title (6WA: 31 did not show; 6WB: 26 did not show, 20 did). Lower it if titles still go missing, `1`..`60` |
| `NBT_F_KOMBI_LIST_ID`, `NBT_F_KOMBI_LIST_ID_STEP` | With `NBT_F_KOMBI_LIST=1`, for testing: the first list id (hex, default `01`) and how much it goes up per list (default `1`; `0` = every list uses the same id). iDrive numbers its lists the same way |
| `NBT_MFL_WHEEL_FALLBACK=1` | Enable the Native Audio thumb-wheel fallback on other cars that report MOST `C30` rotation around `7F` and a `C31` press. With media controls restored, turn then press within two seconds. Once an Ethernet track list or mapped Next/Previous key is seen, the fallback stops for that daemon run. The `6wa-f15` BMW profile enables this policy by default. Other profiles use the upstream wheel policy unless explicitly configured. Set to `0` to disable it. |
| `NBT_MFL_WHEEL_INVERT=1` | Reverse the thumb-wheel fallback direction. |
| `NBT_KOMBI_NAV_SHOW_BAR` | With `6wa-f15`, the factory HUD distance bar is enabled by default and counts down from the first reported distance to each turn. Set `0` to hide it. On J29, `1` keeps the factory distance bar visible. |
| `NBT_KOMBI_NAV_YIELD=0` | Don't watch the system log for iDrive routes: the cluster/HUD arrows and the cluster picture (tier 1) no longer give way to an iDrive route |
| `NBT_KOMBI_CARD` | `1` / `0`: the media card instead of the map while music plays, whatever **Media card instead of map** says (cluster picture tier 5) |
| `NBT_KOMBI_CARD_STYLE` | `minimal` / `square`: the media card's style, whatever **Media card style** says |
| `NBT_KOMBI_CARD_FIRST` | `1` / `0`: the media card stays up during an Android Auto route (tier 5 above tier 4), whatever **Media card before navigation** says |
| `NBT_KOMBI_TEMPS` | `1` / `0`: the temperatures page instead of the map (tier 3), whatever **Temperatures instead of map** says |
| `NBT_KOMBI_TEMPS_UNIT` | `C` / `F`: the temperatures page's unit, whatever **Temperatures in Fahrenheit** says |
| `NBT_KOMBI_IGNORE_WINDOWS` | Window id strings (comma separated) that never count as another program on the cluster (tier 2). For a window the car keeps there itself: the log names it (`another program draws on the cluster: window <id>`) |
| `NBT_KOMBI_NAV_LANES=0` | No lane row in the cluster / HUD (the arrows stay) |
| `NBT_CLUSTER=g30` | A BMW G-series with an Ethernet KOMBI (G30/G31/...): select **BMW G-series** under Android Auto → Settings → Cluster & HUD → HUD profiles (leaving Settings restarts nbt-aad). The turn arrows are the same as with `j29` (same KOMBI endpoint and handle); the now playing list on the cluster is on by default with it (#472), which `j29` cannot do: an unset profile reads `j29` on F-series cars too. The choice **Toyota Supra (J29)** was called **G Series/Supra** before |
| `NBT_CLUSTER=6wa-f30` | Select **F-Series (6WA-F30)** under Android Auto → Settings → Cluster & HUD → HUD profiles, then restart Android Auto. Uses the measured F30 text and arrow handles and fits the arrow to the reported cluster or windshield buffer at startup. |
| `NBT_CLUSTER=6wa-f15` | Opt in to the BMW F15 layout on MOST HUDTerminal 82/00. In iDrive, open Android Auto → Settings → Cluster & HUD → HUD profiles, choose **F-Series (6WA-F15)**, then restart Android Auto. The iDrive guidance display setting selects the windshield or the instrument cluster. |
| Cluster map profile (who draws the guidance) | Turn arrows, **Song title in gauge cluster** and **Day and time** remain available until the daemon starts sending video or a card to the player. A manual installation needs both `nbt-aad` and `kombi-player`. If the player is missing or lacks execute permission, check the path in the log. After fixing it, switch the profile off and back on or start a new Android Auto session (#448, #452). |
| `NBT_HUD_JUNCTION=0` | 6WA cluster (`NBT_CLUSTER=6wa`): keep the arrow all the way to the turn (after the far view of `idrive` in the HUD: the maneuver's arrow with its street). By default the arrow, or the far view, gives way to a junction view at the main prompt (see `NBT_KOMBI_NAV_MAIN_S`) or within `NBT_HUD_NEAR_M`; with `idrive` in the HUD it comes at 10 s or 100 m before the maneuver instead (roundabouts: the main prompt or `NBT_HUD_NEAR_M`), like the factory navigation's near view: the maneuver's roads (in and out, both branches of a fork or an exit, a roundabout's ring and exit number) with the route drawn over them, its tail shorter in four steps on the way in (not with `idrive` in the HUD: BMW's route has no stages there). Android Auto sends no map, so other side roads are not drawn |
| `NBT_HUD_NEAR_M` | 6WA: the junction view (after the far view: the near view) comes in this close to the maneuver whatever the time (with `idrive` in the HUD: for roundabouts only; default `300`, `50`..`2000`) |
| `NBT_HUD_LANES=0/1` | 6WA: the phone's lanes in the cluster's lane layer. In the HUD's own picture field (measured at 126x77, the F30's) on by default, in every approach mode, as the factory navigation draws them there, under the picture: a flat road in perspective with its lane lines and a triangle in each recommended lane (two to six lanes; none without a recommended lane). Elsewhere (in the cluster, or until the field is measured) off by default; `1` shows them there too, as small arrows left of the picture. `0` turns them off everywhere |
| `NBT_HUD_UNICODE=0` | 6WA: street names and the idle text in ASCII only (Cyrillic too with `NBT_HUD_CYRILLIC=1`), the same as unticking Settings -> Cluster & HUD -> **Extended character set in HUD**; `=1` keeps the extended set even with the box unticked. By default (box ticked) the letters of every script with no ASCII form are kept (Hangul, CJK, Cyrillic, Greek, Thai, ...); Latin letters with accents still become their plain letters, and right-to-left scripts are left out. A text the cluster refuses (its font lacks a letter: `[HudTerm] ... text refused`) switches the HUD to ASCII for the rest of the run and draws the maneuver again. The old "Cyrillic street names in HUD" setting (file `hud-cyrillic`) is no longer read |
| `NBT_HUD_STREET_MAX` | 6WA: the longest street text in characters (`1`..`32`, default the profile's `32`). Hangul and CJK letters are about twice as wide as Latin ones |
| `NBT_KOMBI_NAV_INPLACE` | How the next maneuver (or a lane change) is sent on a route already shown: `1` (default) = an in-place update of the shown maneuver, the cluster's own update block, so it doesn't rebuild the route; `2` = the same without the guiding model; `0` = the whole route graph again. A guidance gap (rerouting) always sends the whole graph |
| `NBT_KOMBI_NAV_HANDLE`, `NBT_KOMBI_NAV_HOST`, `NBT_KOMBI_NAV_PORT` | KOMBI guidance instance handle (default `0xC8`, the same on every boot seen), address (`160.48.199.96`) and port (`30502`) |
| `NBT_DIAG=1`, `NBT_VERBOSE` | Window/LayerManager dump 8 s into a session; verbose protocol log |

Old "squashed" picture mode: `NBT_VID_INSETS=off`, `NBT_VID_SRC_H=480`, `NBT_VID_DST_H=480`, `NBT_TOUCH_SY=1.5`.

### Browser audio mode

Car-verified; the default in v1.8.61..v1.8.65. Since v1.8.66 Bluetooth is the default again: put
`NBT_AUDIO_MODE=browser` in `nbt-aad.env` to use browser audio.

- The phone gets three audio sinks: media (ch 9, 48 kHz stereo), guidance (ch 8, 48 kHz mono only, see
  `NBT_GUIDANCE_RATE`: nav prompts, Assistant speech, message read-outs) and a new system-audio sink (ch 16, 16 kHz mono: notification chimes, UI
  sounds). Media then no longer goes to Bluetooth A2DP.
- Each stream start names the format the phone picked from the offers (`configuration_index`); the daemon converts
  from that rate from the first frame. Only a start without a usable index falls back to measuring the rate from the
  timestamps, and then only among the rates offered for that stream.
- The daemon mixes the three streams and ducks the media under prompts and system sounds (`NBT_DUCK_*`).
- It plays the mix as one more client of the car's browser audio (`/opt/mm/lib/libasound/libasound.so` ->
  `dev-libasound` -> A2I `input_stereo_3`) and asks for the browser audio source with `audioconn -b 0xb8`. The
  CarPlay sources can't be used: they refuse to allocate unless an iPhone is connected.
- `0xb8` is an *interrupting* source (like the Owner's Manual audio): while it is built the radio or Bluetooth source is
  paused and iDrive's Media menu still shows it. The daemon builds it when Android Auto first makes a sound. Once AA
  media has played it is kept through pauses and released after `NBT_BROWSER_IDLE_S` (10) s of silence; when only a
  prompt or a system sound played (you are listening to the radio) it is released `NBT_BROWSER_PROMPT_IDLE_MS` (1000)
  ms after it, so the radio is cut only for the prompt. Audio that arrives before the car grants the source waits, so
  the start of a prompt is not cut off.
- Calls are unchanged (Bluetooth hands-free). Whether `0xb8` comes back by itself after a call is not known yet.

What to look for in the log: `[Main] audio mode: browser`, `[SDR] added channel 16`, `[AASession] ch N audio sink
offers: ..`, `[AASession] ch N audio start: config K = .. Hz`, `[Browser] PCM open: card ..`,
`[Browser] device setup: ..`, `[Browser] connection 0xb8 granted`, `[Browser] media ducked under a prompt ..`, and the
10 s `[Browser] blocks ..` statistics line (queued / dropped bytes per stream, route state, write errors) with its
`[Browser] gaps ..` line: mixer blocks of a playing stream that got only part of their audio (short) or none (empty)
and were padded with silence, the lowest buffer fill in the interval, and the session's total gaps.
Handy checks from the shell: `audioconn -l` (is `0xb8` listed as `BrowserFront`?) and `sloginfo | grep -i preAllocate`.

#### Navigation prompts over the radio

In browser mode the guidance channel (nav prompts, Assistant replies) no longer goes through the browser mix, which
mutes the radio. Nothing to set: `NBT_SPEECH` is on by default there. `NBT_SPEECH=0` goes back to the browser mix.

The defaults are the nav prompter of the F30 (NBTevo_S19322I): `NBT_SPEECH_EP=/input_mono_0`, `NBT_SPEECH_SRC=0x1a`,
`NBT_SPEECH_SINK=0x1`. Set them only for a car that differs. `NBT_SPEECH_SRC=0` keeps the prompts in the browser mix.

Finding the values on another car, over SSH:

- Endpoint: `grep -i announcement /opt/speech/bin/natp.cfg`, the line with NAVI. On the F30
  `input_mono_0 … Prompter Announcement NAVI`, set with a leading slash: `/input_mono_0`.
- Source and sink: `audioconn -l | grep NAV_AUTO`. On the F30
  `ConnId=0x58:  [0x1a] eSRC_NAV_AUTO - [0x1] eSNK_SPEAKERS`: the source is `0x1a`, the sink `0x1` (not the
  `ConnId`, the car refuses that one).
- Check by ear with the radio on: `audioconn -b <src> <sink>` should lower the radio, `audioconn -r <src> <sink>`
  bring it back. If it doesn't come back, a head unit restart does.

- Prompts play on the endpoint, the car's nav prompter. For each prompt the daemon asks for the nav focus
  (`audioconn -b 0x1a 0x1`), which ducks the radio like the car's own navigation. Audio waits for the grant.
- Car-tested on the F30 (test builds v1.9.77-pr209 and v1.9.79-pr209, including a 30-minute drive): prompts and
  Assistant replies duck DAB and FM, AA media is ducked, not muted, and the car's own navigation speaks between AA
  prompts.
- The endpoint is opened at each prompt start and closed once the focus is given back, so the car's own navigation
  can speak between AA prompts. When the car's prompter takes the endpoint during an AA prompt (both navigations at
  once, or the sample in the iDrive volume menu), ours stops taking audio: after 1 s (3 s while it is still opening)
  the rest of the prompt is dropped and the focus given back. After 3 failed opens in a row prompts use the browser
  mix until the session ends.
- The focus is released after the queued audio plus `NBT_SPEECH_HOLD_MS`. The focus request is one `audioconn` run,
  not retried (`NBT_AUDIOCONN_RETRIES` does not apply). No grant within 2 s: the prompt is dropped and the next prompts
  use the browser mix for 30 s; after two in a row, until the session ends. The rate the phone declared is used.
- While AA media plays (Tidal, Spotify, ..: the browser source is built for it, or media played within
  `NBT_BROWSER_IDLE_S`), prompts stay in the browser mix with the media ducked by the daemon's mixer (`NBT_DUCK_DB`):
  under the nav focus the car would mute the browser source, media included.
- If the speech path can't take a prompt (`NBT_SPEECH_SRC=0`, endpoint missing or not open, no `audioconn`, no
  declared rate, backing off) the prompt plays through the browser mix (`0xb8`) as before, radio muted for it. AA
  media and system sounds always stay on `0xb8`. The volume pill is not shown for volume changes while the nav focus
  is being taken or released and for 1.5 s after. While the focus is held the knob sets the nav volume, and the pill
  says "Navigation".
- Log: `[Browser] guidance: nav prompt channel /input_mono_0 focus 0x1a -> 0x1 (NBT_SPEECH=1)` (else `guidance: browser mix ..`),
  `[Speech] ready: .. opened for each prompt, route audioconn 0x1a -> 0x1`, per prompt `[Speech] prompt #N started: ..`
  and `focus granted after .. ms, released .. ms after the last audio`, then `[Speech] endpoint closed`; on a refused
  focus `focus not granted after .. ms: dropped, no focus requests for .. s` (the second in a row adds `browser mode
  keeps prompts in its mix until the session ends`); on a taken endpoint `the endpoint took
  no buffer for .. ms`; with AA media `[Browser] AA media is on the browser source: nav prompt stays in the mix`.
- Bluetooth mode: `NBT_SPEECH` works there too, with the declared rate (16 kHz mono if none given), on
  `/input_stereo_AirPlayAlt` unless `NBT_SPEECH_EP` is set. Without `NBT_SPEECH_SRC` (default `0` there) prompts play at
  once, without a focus. During a backoff prompts are dropped (no mix to fall back to). The car's Bluetooth source is
  requested again when the mic closes (`NBT_BT_REFOCUS`), which switches away from the radio.
- Only car-tested on the F30. Testers with other cars (Supra, MINI, G-series) are welcome: the endpoint name and the
  source id may differ there (see above). Without the endpoint the start-up open fails (`[Speech] could not open ..`)
  and prompts stay in the browser mix.

## Logs

| Log | Where |
|---|---|
| Daemon | `<stick>/nbt-aad.log` with **Save logs to USB** ticked in the Android Auto menu (since v1.8.23 nothing is logged otherwise, and nothing goes to RAM); older ones in `nbt-aad.old.log`, `nbt-aad.old2.log` ... (`NBT_USB_LOG_KEEP`) |
| Daemon, fixed file | `NBT_LOG_FILE=/mnt/umass01200t7/nbt-aad-NN.log` in the env file (overrides the checkbox) |
| iDrive app | `<stick>/nbt-aad-app.log` with **Save logs to USB** ticked; always in slog (`slog2info \| grep NbtAadApp`) |
| Daemon state for the app | `/dev/shmem/nbt-aad-state`: `idle\|connecting\|connected <pid> <overlay>` |
| Gear seen by the app | `/dev/shmem/nbt-aad-gear` |
| System log | `slog2info > /mnt/umass01200t7/slog.txt` (no Bluetooth stack messages; those aren't in slog) |

Logs are synced to the stick every 2 s, so they survive a head-unit reset. Pull the stick only with the car off or
after unticking the checkbox.

Useful daemon log lines:
- `Build: v1.8.5-...`: which binary is running.
- `[Voice] car mic scenario: ...`: shows whether the voice scenario was applied.
- `SppUuidRegister` / `GapErrorCode`: Bluetooth registration (0 = OK; 5 then a re-register is the handled retry).
- `[Wireless] opened /dev/btsppN`: the phone opened the Android Auto Bluetooth link.
- `[Wireless] ... companion app (BCL), not Android Auto` / `releasing /dev/btspp0`: a MyBMW / Supra app link was
  skipped.
- `'pfctl -d' ... returned N`: the firewall step (0 = OK).

## Troubleshooting

### Stuck on "Connecting...", no `/dev/btspp` node

The phone isn't opening the Android Auto Bluetooth link. Usually it remembers the car's Bluetooth services from
before nbt-aad was running, so it doesn't know the car offers Android Auto. Work down this list:

1. With nbt-aad running (Start pressed), **disconnect and reconnect the phone over Bluetooth**. This fixed a live
   case in another car.
2. Make sure the phone is connected for **calls**, not only audio.
3. Force-stop MyBMW / Toyota Supra Connect / BMW Connected / AAIdrive. These apps can hold the car's serial link.
4. On the phone, check that wireless Android Auto is on, and that the car isn't under Android Auto -> Connected cars
   -> rejected cars.
5. Forget the car on the phone and pair again, with nbt-aad already running.

Since v1.8.40 the daemon registers its Bluetooth service again by itself when no link appears (what Restart used to
fix): look for `re-registering the Android Auto Bluetooth service` and whether `opened /dev/btspp0` follows within a
few seconds. If it never does, send the log with the time the phone was connected.

While it's waiting, check whether a node appeared: `ls /dev | grep -i spp > /mnt/umass01200t7/spp.txt`. Nodes only
exist while the phone has the link open, so a listing taken after Force Stop proves nothing.

### "out of sync ... dropping byte" floods, or a link that is not Android Auto

`/dev/btspp0` is the BMW/Toyota companion app (BCL/Etch traffic). Since v1.7.8 the daemon recognises it, releases
it, and keeps scanning `btspp1..7`. If the companion link is the only one, the phone hasn't opened Android Auto;
follow the list above.

### Phone joins the Wi-Fi but no picture

The phone connects to TCP 5277 on `uap0` (172.16.224.1), or on `wfd0` (172.16.222.1) over Wi-Fi Direct. The car's
packet filter blocks that port, so the daemon runs `pfctl -d` at start. The log shows `'pfctl -d' ... returned 0` when
it worked. If the return value isn't 0 (one car returned 256), post the log.

**Keeping the packet filter on (`pf_aa`, one time):** instead of switching the whole filter off, let the port through
it. Easiest (rhmiapp-47 + v1.9.44): **Install PF Rules** at the bottom of the Android Auto Settings page. The row shows
`Writing rules...` -> `Rules successfully written` -> `Rules active`: pf_aa is built into nbt-aad (`nbt-aad --pf-install
--load`; from a shell `--pf-check` / `--pf-uninstall` too) and `--load` applies the rules at once (`pfctl -f`, `-e`), no
restart needed. **Check PF Rules** shows `Rules in place` (active), `Rules in place, not active` or `Rules not in place`;
**Uninstall PF Rules** restores the stock file and switches the filter off as nbt-aad did before (`Rules successfully
removed` -> `Packet filter off, as before`). The app writes pf_aa's output to the app log (`pf_aa: ...` lines, then `pf_aa exit N`). By hand, copy `pf_aa` from the release next to
the daemon and install the rules once:

```
cp /mnt/umass01200t7/pf_aa /opt/aa/pf_aa
chmod 755 /opt/aa/pf_aa
/opt/aa/pf_aa --install
```

`--install` works on `/fs/sda0/etc/pf.conf` (the car's `/etc/pf.conf`; `/fs/sda0` is remounted read-write only for
the edit). If the Android Auto rules are not there yet it backs the stock file up to `/opt/aa/pf.bak`, appends four
lines (TCP 5277 both ways on `uap0` and `wfd0`) and adds `NBT_KEEP_PF=1` to `/opt/aa/nbt-aad.env`. The new file is
checked with `pfctl -n` before and after writing; if it does not parse, `pf.conf` is put back as it was. Restart the
head unit afterwards. `pf_aa --check` reports (`rules look good`); `pf_aa --uninstall` checks that `pf.bak` is the
stock file, restores `pf.conf` from it and removes `NBT_KEEP_PF`. A software update brings the stock `pf.conf` back;
install again then. Car-verified on the Supra (the same four lines added by hand). pf_aa 1.0 stopped before changing
anything with `cannot write /dev/shmem/pf_aa-check.conf: Function not implemented` (QNX's RAM disk has no `fsync`);
1.1 (first line `pf_aa 1.1: ...`) fixes that; `--install` and `--check` car-verified on the Supra 2026-11-06.

### Assistant doesn't hear you / reply is silent or quiet

- Silent mic: the log must show `[Voice] car mic scenario:` with the scenario accepted, and `[Mic] ... on`. Check
  that you haven't set `NBT_VOICE_SCENARIO=0`, `NBT_MIC=0` or `/opt/aa/mic.disable`.
- Quiet reply: raise the phone's **Call volume** while connected (see [Tips](#tips)).

### No music

The car should switch to its Bluetooth audio source on connect (`audioconn` in the log). If it doesn't, selecting
Bluetooth audio in Media/Radio by hand is a workaround.

- Since v1.8.38 the daemon asks the car's ConnectionMaster for connection 0xc7 (`audioconn -b 0xc7`, like picking
  Bluetooth audio in iDrive); the log shows `CMCommand successfully executed`. `CMCommand error in execution` = the
  car refused; the daemon retries for about a minute. Post the log if it ends with `request still failing`.
- If `audioconn -l` on your car lists eSRC_A2DP under another ConnId, set `NBT_BT_CONN=<that id>`. `NBT_BT_CONN=0`
  goes back to the older focus form (`AMCommand ...` lines); with that form a granted source can stay silent until
  Bluetooth audio is picked in iDrive (`NBT_BT_PLAY=1` / `2` are experiments for that case).

### Calls stay on the phone (native audio, USB)

Android Auto never carries call audio: a call is Bluetooth **HFP** between the phone and the car, while Android Auto
only shows the call screen. With **Bluetooth audio** the phone's Bluetooth link to the car is up for A2DP anyway, so
calls work. With **native audio** (the "Use Native Audio instead of Bluetooth" checkbox, browser/A2I mode) or over
USB nothing else brings that link up, and the phone needs to be told the car's Bluetooth address in service discovery
to connect it (Android Auto's Bluetooth channel): without it, the call stays on the handset and the in-call audio
picker offers only handset and loudspeaker.

- Daemon log: `[AASession] ServiceDiscovery identity: ... (BT channel: none)` means the address is missing, and
  `[AASession] no Bluetooth channel: call audio is Bluetooth HFP ...` says so in native audio mode.
- Normally nothing to do: the daemon reads the car's own address from the head unit itself,
  `/var/opt/conn/bdaddr.txt` (`/fs/sda1/opt/conn/bdaddr.txt`), the file its Bluetooth stack names in
  `Bluetooth.BT_ADDR_FILE` in `/var/opt/conn/pss_config.cfg` and rewrites at every start from the Bluetooth chip.
  The log names the file: `[SDR] car Bluetooth address from /var/opt/conn/bdaddr.txt: AA:BB:CC:DD:EE:FF`. With the
  address the phone connects HFP to the car by itself and calls come through the car's speakers and microphone; the
  log then shows `BT channel: <address>` and `BluetoothPairingRequest on Channel 15 ... answering already_paired=1`.
- If a car has no such file (`BT channel: none` stays, and the daemon log says the address file could not be read),
  set the address the phone shows for the car (Bluetooth settings, the car's entry) in
  `NBT_BT_ADDR=AA:BB:CC:DD:EE:FF` in `nbt-aad.env`, or in a one-line file `/var/opt/aa/bt-addr`.
- No address at hand: keeping the phone connected over Bluetooth in iDrive (Mobile devices → the phone → Connect)
  while Android Auto runs over USB does the same, it just has to be reconnected by hand.

### Menu entry missing

- Check that one of A4A / A4A_REMOTE_APPS / REMOTE_HMI / TOUCH_COMMAND is coded.
- Check that the plugin folder is `/opt/hmi/ID5/data/ro/Plugins/NbtAad/` with all five files, and that
  `/opt/aa/app.disable` doesn't exist.
- The app log shows whether the app loaded: `slog2info | grep NbtAadApp`, or `<stick>/nbt-aad-app.log` with Save
  logs to USB ticked (or `touch /var/opt/aa/usblog` from a shell if the menu isn't there).

### Knob turns the wrong way / keys don't work on another car

Run the [controller setup wizard](#other-cars-controller-setup-wizard).

### Native CarPlay zoomed in after using Android Auto

Native CarPlay and the daemon share the LayerManager surface `1280` (carplay.ini `WindowName=1280`). Up to v1.8.5 the
daemon left that surface at its own size (e.g. `NBT_SCREEN=1280x480`) when Android Auto closed, so on a car coded
`1180_480` CarPlay came back zoomed in until a reboot. Since v1.8.6 the daemon reads the factory geometry at start
(log: `Factory CarPlay geometry of surface 1280 (...)`) and puts it back every time Android Auto hides. If CarPlay is
Force Stop, `slay nbt-aad` and other SIGTERM/SIGINT stops go through the same clean shutdown. If the daemon is
killed with SIGKILL (Force Stop's last resort, `slay -9`) or crashes, the iDrive app notices the dead pid in
`/dev/shmem/nbt-aad-state` within a second and restores the screen itself (log: `gone without a clean exit`); the next
daemon start also puts the factory geometry back. If CarPlay is
still zoomed, post the log and the output of `/opt/sys/bin/LayerManagerControl get surface 1280` taken while CarPlay is
on screen.

### Text and icons too small, or the map looks zoomed out, or a wide panel looks soft

Android Auto lays its UI out in dp. The phone renders the 720p canvas (1280x720) at `NBT_VID_DPI` and the panel then
scales that picture; one number explains all three complaints:

- **Text and icons too small or too big.** `NBT_VID_DPI` (default 140 at 720p, 152 on the MINI round panel, 88 at 480p,
  210 at 1080p; `0` = the phone's own dpi). 160 is a stock Android density and close to the real dpi of the 8.8"
  1280x480 panel (~155), which is why many testers settle there. Higher = bigger elements and less room: Android Auto
  gets `480 x 160 / DPI` dp of height, 549 dp at 140 but 480 dp at 160, so from about 150 the rail runs out of height
  and the microphone slides under the 4th app icon. `NBT_RAIL_HIDE=all` (or `clock,signal,battery`) gives the rail its
  height back. How many rail icons Android Auto draws is the phone's choice: below 140 (tested at 130) it draws four.
- **The map shows too much area / looks zoomed out.** The same setting: at 140 dp on a 1280x480 panel the map has more
  dp to fill than on a phone, so it covers more ground. Raising the DPI makes everything, the map included, bigger.
  The zoom inside Waze or Google Maps is the app's own setting and is nothing the head unit can set.
- **A wide panel (1920x720 MGU and similar) looks soft.** That is resolution, not DPI: the phone renders 1280x720 and
  the panel scales it up (1.5x on a 1920-wide panel), so it is soft by construction, and a higher DPI makes the UI
  bigger rather than sharper. The sharper 1080p canvas (`NBT_VID_RES=3`) is an experiment: the phone only sends 1080p
  over 5 GHz (the car's CarPlay hotspot is 2.4 GHz), and on a 2.67:1 panel (1920x720) a 1080p canvas shows its top 720
  of 1080 rows - the bottom third is cut - because the phone ignores the video insets for its own layout.
  `NBT_SCREEN=<w>x<h>` (else the size LayerManager reports) is how the daemon learns a non-standard panel.

The log line at every start is `[SDR] main VideoConfig override: ... dpi=140 insets=(0,240,0,0)`; a build with the
Display density page also prints `[SDR] DPI 160 from Settings (vid-dpi) (default 140)`.

### Cluster map, media card or temperatures page goes away

nbt-aad stepped back (an iDrive route, or another program on the cluster) or a higher tier took over. The log says
which, one line per change:

```sh
grep -E 'cluster picture|stepping back|cluster is free|another program|\[Temps\]' /fs/usb0/nbt-aad.log
```

`another program draws on the cluster: window <id>` for a window that is not a program you installed: add the id to
`NBT_KOMBI_IGNORE_WINDOWS` in `nbt-aad.env` and report it. Temperatures stuck at `--` with `0 answers` in the
`[Temps]` line: the car does not answer those requests; send that line. Details: [docs/cluster-picture.md](docs/cluster-picture.md).

### Reporting a problem

Send:
- `nbt-aad.log` and `nbt-aad-app.log` from the USB stick (tick **Save logs to USB** first);
- `/opt/sys/etc/nbt_version.txt`;
- a screenshot if it shows the problem (see below);
- what you did and what you saw, with times.

### Screenshot of the display

`nbt-aad --screenshot` writes a PNG of the whole centre display (iDrive, Android Auto and what NBT-AAD draws on top) to
stdout. Run it from the laptop:

```
ssh <options> root@<hu-ip> "on -f /net/hu-omap/ /opt/aa/nbt-aad --screenshot" > shot.png
```

- `<options>` are the `ssh` options that worked for the install ([install.md](../install.md)). With NBTApps the daemon is
  `/var/opt/nbtapp/apps/com.github.sq00ky.android-auto/nbt-aad`.
- Windows: `>` keeps the picture intact in `cmd.exe` and PowerShell 7.4+. Windows PowerShell 5.1 (`powershell.exe`)
  corrupts it; there use `cmd /c "ssh ... > shot.png"`.
- No `ssh -t`, and not from the head unit's own shell: with a terminal as output the command refuses (exit 3).
- One line goes to stderr, e.g. `screenshot ok 1280x480 ...`. Exit code 0 is success; otherwise the line names the step
  that failed, and the exit code says which one - handy for a script:

  | Code | Step | Meaning |
  |---|---|---|
  | `0` | - | the PNG is on stdout |
  | `2` | usage | arguments after `--screenshot` |
  | `3` | terminal | stdout is a terminal (`ssh -t`, or the head unit's own shell) |
  | `10` | context | no screen context (permissions, `/dev/screen`) |
  | `11` | displays | the context reports no display |
  | `12` | size | the display's size is missing or over 4096x4096 |
  | `13` | pixmap | the readback pixmap (format, usage, size) |
  | `14` | buffer | the pixmap's buffer |
  | `15` | read | reading the display (the errno is in the line) |
  | `16` | layout | the buffer's stride, format or size does not match the display |
  | `17` | write | writing the PNG to stdout (receiver gone, disk full) |
  | `18` | memory | out of memory for the PNG rows |
  | `19` | timeout | a libscreen call hung (10 s guard) |
- **Privacy:** the map shows places and street names. Crop or black them out before you post a screenshot.
- Not the HUD or the cluster. The picture is black while the favourite preview is up over Android Auto.
- Older daemons don't know the option: they start normally instead and bring a running Android Auto to the front.

## Probe the cluster and HUD layout

Build the standalone QNX ARM tool with `make -C milestone-7 hudprobe`. Copy it to
the head unit and run it over SSH while parked, with NBT-AAD and any other HUD
add-on stopped. It uses the head unit's MOST service directly.

```sh
chmod +x /tmp/hudprobe
/tmp/hudprobe
```

The probe checks TCP reachability at the configured Ethernet KOMBI address
(`NBT_KOMBI_NAV_HOST` and `NBT_KOMBI_NAV_PORT` in the probe's environment) and lists
the MOST HUDTerminal instances in the registry. It queries `82/00` and `82/02`
separately, enumerates picture surfaces and dimensions for handles `0x01`–`0x40`,
and reports a layout family when there is enough evidence. The same terminal
can feed different physical displays on different cars, and an Ethernet TCP
reply alone identifies a candidate endpoint.

If the surfaces are empty, or you need the text and frame handles, run
`/tmp/hudprobe --observe 30` and start a factory
BMW navigation route during the listen window. It reports any setup replies it
observes, including the street, distance, unit, picture and bar item handles.
It also records handles referenced by factory guidance drawing calls. Text
contents are omitted. If the setup happened before the probe attached, only
the handles used while it is listening may appear. The probe sends
only picture-size queries on MOST in this mode.

### Visual HUD layout test

Copy `tools/hudprobe-layouts.txt` to `/tmp/hudprobe-layouts.txt` on the head unit.
Exit all navigation routes and stop NBT-AAD or other HUD add-ons before using
visual mode. Open an SSH terminal with a TTY (`ssh -t` if needed), then run

```sh
/tmp/hudprobe --visual /tmp/hudprobe-layouts.txt
```

The probe shows a temporary rectangle with a centre cross and top-left dot on
one terminal at a time. For each screen, enter `full`, `none`, `?`, or the clipped
edges (`l` left, `r` right, `t` top, `b` bottom, e.g. `rt`). The report records
both answers, the geometry and whether the terminal acknowledged draw and clear.
It attempts to hide the panel and clear the picture before moving on, including
on quit, disconnect, interruption or an answer timeout. The default timeout is
45 seconds for both answers together. Add `--answer-seconds 90` after the layout
file if the operator needs longer to relay observations. If cleanup is
unconfirmed, the run stops and the report identifies the affected layout.

Edit the text file to change the order, handles, pixel bounds or colour, or add
up to 16 tests. Each row contains `name terminal panel buffer left top right bottom colour [swap-from]`.
Terminal is `0` or `2`. Use decimal or `0x`-prefixed hex for numbers. The optional
`swap-from` handle tests the terminal's buffer swap instead of setting the
target buffer visible directly. Save the SSH terminal output to retain the
report.

### HUD text test

With the vehicle parked, factory guidance ended and other HUD apps stopped,
run `/tmp/hudprobe --text --answer-seconds 90` from an interactive SSH terminal.
It sends short ASCII markers to `0x0C`, `0x0D`, and `0x10` on `82/00` using
UTF-16BE, ISO-8859-15, and UTF-8, records which writes the terminal accepted,
and asks what actually appeared. Use `--markers A B C` after the timeout
option to change the three markers, in handle order. The probe clears test
text between encodings. In read-only `--observe` mode, it can also report
the encoding and likely role of factory text it observes, without saving the
text itself.

## Other cars: controller setup wizard

`test_controls` is a stand-alone, observe-only controller monitor (built by `make all`). It reads controller messages
as a MOST client and never sends anything to the car.

Run it on a terminal you can read (don't redirect the output), with nbt-aad stopped:

```
./test_controls -w -o /mnt/umass01200t7/controls.env -l /mnt/umass01200t7/controls-raw.log
```

It prompts for each control in turn, 15 s each; wait to skip a key the car doesn't have:
1. knob clockwise 3 clicks;
2. centre push;
3. tilt up, then tilt right;
4. then MENU, BACK, OPTION, COM, MEDIA, NAV and MAP.

iDrive reacts to the presses as usual. At the end it prints:
- the knob instance and direction;
- which slot each key reported;
- notes, e.g. tilt orientation or a key pressed twice;
- the lines to add to `/opt/aa/nbt-aad.env`. Only `NBT_KNOB_INST`, `NBT_KNOB_CCS_INST`, `NBT_KNOB_INVERT` and
  `NBT_KEY_<slot>` values that differ from the defaults are listed; the Supra layout prints "nothing".

`-l` writes a labelled raw log in which every E5 message is tagged with its prompt. Other modes:
`./test_controls -t 120 -r > /tmp/c.log` (`-t N` seconds, `-k HEX,HEX` own FBlock key list, `-r` raw DSI events).

Supported controller protocols (both are decoded at the same time, as the stock HMI does):

| Protocol | Messages | Default instance | Status |
|---|---|---|---|
| CCS35up | E5 fkt 0xC46 knob/push/tilt, 0xC47/0xC4F hard keys | 03 (`NBT_KNOB_INST`) | Car-verified (Supra) |
| CCS (older) | E5 fkt 0xC10 knob, 0xC20 one key event per message | 01 (`NBT_KNOB_CCS_INST`) | v1.8.2, layout from HmiMain3D, not car-confirmed |

CCS hard keys use the same slots as CCS35up (sensor bit n = slot n), so `NBT_KEY_<slot>` overrides apply to both.
nbt-aad logs the first 40 C10/C20 messages raw (`[Knob] ... (CCS protocol)`).

---

## How it works

1. **Bluetooth (`bluetooth_manager`, `dsi_client`).** Over the colibry DSI client, the daemon registers an SPP
   service named `AndroidAuto` with the Android Auto UUID `4de17a00-52cb-11e6-bdf4-0800200c9a66` at the car's
   Bluetooth service (`BSS_GAP.SGBluetoothGap` 35.0). If registration fails, it deregisters and registers once more.
   While no phone opens the link, it deregisters and registers again every 5 s for 2 minutes, then every 30 s
   (`spp_rereg.hpp`, `NBT_SPP_REREG_S`), because a phone that is already connected only opens it after that.
   Held for 30 s after any phone ServiceRequest: a phone that asks already sees the service.
2. **Wireless setup (`wireless_setup`).** When the phone opens the link, Connectivity creates `/dev/btsppN`. The
   daemon scans `btspp0..7`. Links that turn out to be BMW BCL/Etch (the BCL startup magic `12 34 56 78`, `0xDEADBEEF`, `0x13371337`,
   or self-consistent BCL frames) are skipped. A link that closes without a single Android Auto reply (a working
   phone answers WifiStartRequest with `00 02 00 07 ...`) is logged as `never sent an Android Auto reply`: it was
   most likely another app's link (v1.8.48).
   - **MyBMW / BMW Connected / AAIdrive (BMW/MINI with BMW Apps).** AAIdrive has no Bluetooth link of its own: its
     apps reach the car through the MyBMW / BMW Connected BCL tunnel, which the car serves in NBTMediaMainApp's
     A4AHandler on the hard-coded `/dev/btspp0` (it waits for the BCL startup magic `12 34 56 78`). Android Auto setup
     messages written into that link break it (the BMW app drops, AAIdrive loses the car). Since v1.8.48, on BMW/MINI:
     - each new link is listened to for 300 ms before anything is written; a link that speaks BCL first is left alone
       (`NBT_SPP_PEEK_MS`, 0 = off);
     - a node whose links end twice in a row without a single Android Auto reply is left alone for 60 s, or until it
       disappears (`NBT_SPP_SILENT_STRIKES`, 0 = off; hold time `NBT_SPP_SILENT_HOLD_S`).
     Toyota defaults: both off. Not car-verified.
   - **Direction check (v1.8.49, the proper fix).** An Android Auto link is always opened *by the phone* (the AA app
     connects to our UUID from the car's SDP records), and the Bluetooth stack announces it with a ServiceRequest
     first. The BMW Apps link is opened *by the car* (Connectivity's own ServiceConnect to the phone's Serial Port
     service, where MyBMW / BMW Connected listens), with no ServiceRequest. nbt-aad now watches those ServiceRequests
     (read-only) and logs for every new `/dev/btsppN` whether the phone or the car opened it. As soon as Android Auto
     has answered on a phone-opened link once, car-opened links are never read or written again: the car's own BMW
     Apps handler keeps them, so MyBMW and AAIdrive are not disturbed at all. The learned result is kept in
     `/var/opt/aa/spp-model` (`phone-opens-aa`); if Android Auto ever answers on a car-opened link the check switches
     itself off (`mixed`). Until it has learned, the 300 ms listen and the silent-link hold above apply.
     `NBT_SPP_DIRECTION`: 0 off, 1 always on (no learning), 2 learn first (BMW/MINI default; Toyota 0).
     Not car-verified. On the Android Auto link it sends WifiStartRequest plus the hotspot details from the CarPlay
   config `iap2_Wifi.cfg` (e.g. SSID `Toyota51807 CarPlay`, `uap0` 172.16.224.1). The phone joins the hotspot and
   connects to TCP 5277.
   - The btspp device is message-oriented: a short `read()` discards the rest of a message. The reader therefore
     always reads into a large buffer and frames messages itself.
   - The link stays open and serviced for the whole session.
   - Handshake modes rotate on failure: 2 proactive, 0 legacy, 1 version-first.
3. **Session (`aa_session`, `aa_cryptor`, `tcp_server`).** The head unit is the TLS 1.2 client. Service discovery
   comes from `sdr_builder` (Toyota or BMW identity). Channels:
   - 0 control;
   - 1 sensors;
   - 3/5/7 input;
   - 6 video;
   - 8 speech/guidance;
   - 9 media (left out in Bluetooth mode, so the phone uses A2DP);
   - 12 media metadata;
   - 14 mic.

   Speech (8) and mic (14) must stay advertised; without them the phone ends the session.
4. **Audio.** In Bluetooth mode the daemon selects the car's Bluetooth source (`audioconn -b 0x3a 0x1`). Nav
   prompts arrive in the A2DP stream because ch 8 is declared as system audio. For the mic, while the phone has it
   open, the daemon asks `Nuance_ATP_Audio_Service.DSCPSpeechHandsfreeAudio` 1.0 to run `Carplay_Siri_1mic`. That
   routes the processed car mic into the A2I uplink `/output_mono_AirPlayUL`, which the daemon captures and sends on
   ch 14.
5. **Video (`video_manager`).**
   - Screen window `1280` (panel-sized, z-order 2000) plus an MM-Renderer context fed by the hardware decoder
     `/dev/name/local/mdev`.
   - The factory CarPlay context `cpvideoctx*` must be purged at start, or frames are accepted but nothing is drawn.
   - By default the phone renders a 1280x720 canvas. On a 1280x480 panel it keeps its UI in the top 480 rows
     (bottom inset 240), and the panel shows those rows 1:1. With `NBT_VID_RES=1` it renders 800x480 and keeps the
     UI in the top 300 rows, which scale evenly (x1.6) to fill that panel. Other panels get matching insets and
     uniform scaling. `NBT_VID_FPS` sets the frame rate.
6. **Touch (`touch_probe`).** The car sends touch as UDP to port 30567 (from 160.48.199.115:30501), where the HMI also listens;
   the daemon binds the port only while Android Auto is on screen (one socket gets each datagram). One 112-byte
   datagram per touch on the Supra, 2-4 shorter datagrams (24..64 bytes) on 1440x540 BMW units.
   They are forwarded to the phone as input events on channel 7. The touchscreen is declared at the video canvas
   size: 1280x720, or 800x480 with `NBT_VID_RES=1`.
7. **Controller (`most/client`, `car/ccs_input`, `car/ccs_decoder.hpp`).** `most::Client` is the one observe-only MOST
   client on `DSYSMOSTServer` 4.5. `CcsInput` is its consumer here: it receives copies of the controller's FBlock 0xE5
   status messages. Handlers get whole messages: the client joins segments and leaves out transmit status, and counts
   both. It logs one `[MOST]` line a minute with its message counts by class and its link state, so
   a silent client still shows. When the link stops being up, keys still held are released on the phone and the knob
   position re-bases. Messages are routed whatever the link state says. A second consumer, `VolumeInput`
   (`car/volume_input`, `car/volume_level.hpp`), follows the car's master volume on AudioMaster FBlock 0x20 fkt 0x0C08
   (`01 00 LEVEL MIN MAX`) for the volume overlay; it adds no device-controller keys and runs with `NBT_KNOB=0` too.
   MIN is the lowest level of the volume being set (0 for the radio, 25 for navigation, the browser source and a phone
   call), so the message does not say which volume the knob sets.
   The pill is drawn by `volume_pill.cpp`; its speaker and labels are bitmaps from `tools/gen_volume_glyphs.py`
   (Inter 4.1 Regular, SIL OFL 1.1). Its label: "Phone call" while Android Auto reports a call (ringing or in a call,
   phone status channel 11), "Navigation" while the nav prompt focus is held, else "Entertainment".
8. **Car GPS (`car/gps`).** `CarGps` is another consumer of the MOST client: it receives copies of the navigation's GNSS fix
   (FBlock 0x52 inst 00, fkt 0x440, about once a second, one copy per HMI receiver) and of its receiver status (FBlock 0xCD
   inst 01, fkt 0xC00), decodes them and logs them under `[GPS]`. It adds no device-controller keys. With `NBT_KNOB=0` the
   client still starts, for the GPS alone. A new fix goes to `aa_session` in Android Auto units (`aa_sensor_msg.hpp`) only if
   the newest status changed within 5 s and reports a 3D fix; the session sends it as sensor 1 once the phone has started that
   sensor, and a fix older than 5 s counts as no fix. The satellite count goes the same way. The session sends it as sensor 21
   on its own timer, about once a second once the phone has started that sensor, with 0 when the status is older than 5 s or
   the receiver has no fix.

### Cluster and HUD arrows (`kombi_nav`)

- `aa_session` hands every channel 10 message (0x8000 and up) to a nav-status callback. `kombi_nav` copies the
  newest 0x8003 (status), 0x8006 (next step), 0x8007 (distances), and the older 0x8004 / 0x8005, and returns.
- A worker thread (4 ticks a second) decodes them (`cluster/nav_msg.hpp`: field numbers as in opencardev/aasdk,
  maneuver types as androidx `Maneuver.TYPE_*`) and runs the state machine (`cluster/nav_core.cpp`):
  - new maneuver: the full 97-frame route-start graph, maneuver 0 patched;
  - changed distance text: one in-place distance frame (at most twice a second);
  - no distance yet: wait up to 3 s, then `-` (never the template's own distance);
  - lanes (0x8006 step field 3, `NavigationLane`): the graph carries a lane model; a lane-only change on the same
    maneuver resends the graph at most every 3 s, and a 0x11 position update follows at most once a second.
- The graph (`cluster/j29_graph.hpp`) is a captured factory route start replayed byte for byte
  (`cluster/j29_graph_template.hpp`, road names replaced by neutral text of the same length). Only fields proven on the
  car are changed: the direction enum in ManeuverDescription (0x0F), the distance text, its unit byte (0x01 mi,
  0x05 ft) and the red bar in ManeuverDistance (0x1D), and the road in TextResource (0x03).
- Lanes: the lane model (0x1B, method 0x0010 setLaneGuidingData) is decoded from 126 factory frames: per lane a kind
  (1 take, 2 other) and one arrow in the direction enum, the boundary bytes, and the section it covers (route
  positions in metres to the destination, as the 0x1D double). It is sent right before maneuver 0's 0x0F nodes, which
  then list it; the template's own lane models are dropped (93 frames). The KOMBI shows the lane row while the car's
  route position from the last 0x11 destination info lies inside the section, re-checked on every 0x11, so the
  daemon sends one after the graph and then at most once a second, from the phone's metres to the turn (clamped into
  the section). AA lane shapes: STRAIGHT 1, NORMAL_LEFT 6, NORMAL_RIGHT 7, SLIGHT_LEFT 2 are car-verified;
  SLIGHT_RIGHT 3, SHARP_* 4/5 and U_TURN_* 8/9 follow the enum names. No image resources (road shields) are sent.
- Direction enum: LEFT 6, RIGHT 7 and the destination flag 10 are car-verified. The other values follow the
  KOMBI's enum names (HALF_LEFT 2, TIGHT_LEFT 4, UTURN_LEFT 8, ROUNDABOUT_CCW 15, HIGHWAY_OUT_RIGHT 29, FORK_LEFT 37,
  ...) and may still need a parked check.
- `kombi_client` speaks SOME/IP over TCP: KOMBI magic cookies are skipped, a connection error gets one reconnect,
  and a non-E_OK reply stops the feature. The clear is the factory's own 6-frame cancel on a fresh connection, with
  the state-0 frame alone as a fallback.

### Touch frame layout

- Each datagram starts `B0 04 80 02` + BE32 length (datagram size - 8): a 16-byte header, then 8-byte records
  `[00 type flags seq][4 data bytes]`. Type `C5` starts a message, `C1` continues it, `C3` ends it; `seq` counts up by
  one per record, across datagrams.
- One touch message is 12 records. The Supra sends it in one 112-byte datagram; 1440x540 head units split it over
  several datagrams (for example 32 + 56 + 56 bytes). The daemon reassembles records by type and sequence, so both work;
  a lost datagram drops only that touch update.
- The data bytes of message records 4..11 form one 32-byte stream: `[flags][count]`, then `count` contacts of 6 bytes
  `x_hi x_lo y_hi y_lo size (state<<4 | id)`.
- State 1 = down, 2 = move, 3 = up. `id` is a stable finger id, used as the AA pointer id.
- Ranges: panel pixels, x 0..1279 / y 0..479 on the Supra, 0..1439 / 0..539 on a 1440x540 panel.
- Contacts are packed, so finger 1 straddles records 6 and 7.
- One physical touch reaches the phone as one tap. The forwarder uses the record `seq` to tell the next message
  from a gap: a duplicated message is skipped, a repeated "down" with no message lost in between is a move, and a
  finger it released itself (stuck for `NBT_TOUCH_IDLE_MS`, or missing from a message) is ignored while it is still
  reported, until the hardware sends its "up" or a new "down". Before, each of these reached the phone as an extra tap.
- Touch messages carry a marker in record 3: data bytes `00 00 40 xx`. Some head units send other messages in the same
  PDU: no marker (record 3 all zero), a slowly changing value in records 1-2, contact count 0. An F30 with a retrofitted
  touch display sends one between almost every two touch messages; the F-series capture has one. The forwarder skips
  them (`[TouchFwd] message without the touch marker ... skipped`, logged 3 times). Read as "no finger on the screen",
  they released every touch right after its "down", so a drag reached the phone as a tap and maps could not be panned.

Parser: `src/touch_frame.hpp`; test `tests/test_touch_frame.cpp` runs against real captures from three head units
(Supra pinch, F-series corner touches, F30 retrofit drag).

### Controller messages (CCS35up, `tests/fixtures/controls_2026-10-22_e5.txt`)

MOST FBlock 0xE5 instance 0x03, op Status, addressed to the HMI (dst 0x2023).

| fkt | Bytes | Meaning |
|---|---|---|
| 0xC46 | 8 | `[0]` counter, `[1..2]` BE16 detent position (+1 clockwise), `[3]` centre push (1 down / 0 up), `[4]` tilt as a 12-step clock (1 up, 4 right, 7 down, 10 left, 0 centred), `[7]` 0xff |
| 0xC47 / 0xC4F | 7 / 8 | One byte per hard key (0 released, 1 pressed, 2 held). Slots: 0 MENU, 1 BACK, 2 OPTIONS, 3 COM, 4 MEDIA, 5 NAV, 6 MAP |
| 0xC10 (old CCS) | 7 | `[2]` message counter (+1 per message), `[3..4]` BE16 knob position, `[6]` overflow |
| 0xC20 (old CCS) | 7 | One key event per message; `[2]` message counter; tilt 1/2/4/8 |

## The iDrive app (rhmiapp/)

NBT-AAD's menu entry is an iDrive **PluginApp**, the framework BMW uses for its own add-on apps (`SecurityMenu`,
`ActiveSeating`). At boot, HmiMain3D loads every `Plugins/<Name>/<Name>.manifest` under `/opt/hmi/ID5/data/ro` and
`/var/opt/hmi/data/ID5`. The entry button and its placement come from `NbtAad.xml`, so iDrive creates the row itself.
Nothing in HmiMain3D is patched.

| File | Purpose |
|---|---|
| `libNbtAad.so` | App code (`pluginAppInfo` entry point) |
| `NbtAad.manifest` | Tells CAppManager what to load |
| `NbtAad.xml` | Entry in Media/Radio (native state 20 = ST_Ent_Selection) after the Bluetooth audio row (focus 2270), opening the Start / Force Stop / Restart menu (raActions 21/22/23) with the **Settings** page (`hmiState` 14: Connection / Audio / Screen & controls / Cluster & HUD / Diagnostics, `hmiState` 22-26, each row a page of its own) and **About**, plus the one-press entry **Open Android Auto** right after it (raAction 2, see [Favourite key](#favourite-key)) |
| `NbtAad_Direct.xml` | Alternative: one-press entry that starts the daemon directly (raAction 2). Rename it to `NbtAad.xml` |
| `NbtAad_Multimedia.xml` | Alternative: iDrive's own Multimedia placement rule |
| `NbtAad_ALL_Texts.zip`, `NbtAad_ALL_Images.zip` | Text (6 languages) and icon DBs, regenerated by `python3 rhmiapp/make_db.py`. 55001 = 63x54 row icon, 55002 = 549x484 preview, 55010..55017 = connecting animation frames |

How it fits together:
- **Starting.** The app spawns `/opt/aa/nbt-aad` in a new process group, with the settings from `nbt-aad.env`.
  Daemon output goes to `/dev/null`; with Save logs to USB ticked the daemon opens `<stick>/nbt-aad.log` itself.
- **Single instance.** A running daemon owns UDP 127.0.0.1:52790. A second start sends `show` and exits. The
  app uses the same port for `quit` and `gear <n>`.
- **Status.** The daemon writes `"<idle|connecting|connected> <pid> <overlay>"` to `/dev/shmem/nbt-aad-state`. The
  file is written in place, because QNX `/dev/shmem` has no `rename()`; v1.8.3 fixed exactly that, which had made
  Force Stop and Restart see no daemon.
- **Polling.** Once a second the app polls the state file and switches the entry's text (`updateModel`). While
  connecting it animates the entry icon and shows iDrive's busy ring on the Start row.
- **Leaving the menu.** Once connected, the app triggers `focusEvent` 50 -> `NativeStateID` model 40, value 1
  (main menu), or 20 with `NBT_MENU_RETURN=media`. This is the mechanism ActiveSeating uses to leave its own screen.
  It is only accepted while our screen is on top.
- **Reverse.** The app subscribes to the car data property `driving.gear` and sends `gear <n>` to the daemon.
  Gear == `NBT_GEAR_REVERSE` hides the overlay for the camera.
- **Exit icon.** The phone's exit icon sends a VideoFocusRequest. The daemon answers it, hides the overlay and stops
  forwarding input. The menu entry brings the overlay back (FOCUSED is sent to the phone).

Not car-verified yet:
- the large preview (`previewModel="13"` -> preview-only hmiState 10, same pattern as BMW's SecurityMenu);
- that state 1 is the main menu on every car.

If the Media list rejects the XML, drop `previewModel`/`<hmiStates>`.

### Legacy HmiMain3D plugin (plugin/)

`plugin/` holds the earlier approach: `libhmiaad.so` + `NbtAadPlugin.xml` as a `hmiplugins/*.xml` bundle that adds a
`CHmiGenericMenuEntry` through iDrive's menu registry on the HMI thread, with code checks before calling two
non-exported functions. It is still built by `make all` (`plugin/plugin_check` loads it the way the framework does),
but the PluginApp above replaces it. To remove it, delete `NbtAadPlugin.xml` from `hmiplugins` and reboot. Optional
config was `/opt/aa/menu.cfg` (`menu=`, `text=`, `icon=`, `focus=`, `order=`) and `/opt/aa/menu.disable`.

## Building and tests

On the QNX SDP 6.5 VM (qcc, GCC 4.4.2):

```
make all        # nbt-aad, test_display, test_controls, plugin/, rhmiapp/
make rhmiapp    # only the iDrive app
```

- Don't add `-fPIC` to the daemon (it causes ELIBEXEC). The app and plugin are PIC shared objects built with the
  `_gpp` (GNU libstdc++) variant, to match HmiMain3D.
- QNX GCC 4.4.2 has no `__sync_*`/`__atomic_*`, so use pthread mutexes. Headers must include `<stddef.h>` for
  `size_t`.
- The daemon links `liba2i_client`, OpenSSL and `libscreen` from `lib/`, with RPATH `/opt/mm/lib`.
- The iDrive app needs `libAppFramework.A.so` and `libCoreFramework.A.so` from the firmware dump's
  `opt/hmi/ID5/lib`, copied into `rhmiapp/lib/`.

Host tests in `tests/` build with a Linux g++ (WSL is fine). `make check` builds and runs all of them, then
`test_session_lifecycle` under ThreadSanitizer; `make -C tests run-test_pcm` runs one. Each test's sources are
listed in `tests/Makefile`; binaries and logs go to `tests/build/`.

To review every maneuver picture at the measured F30 HUD resolution, run `make -C tests hud-preview` on Linux.
The ten SVG sheets under `tests/build/hud-arrows-{0,1}-{0..4}.svg` cover types 0..60, both rendering styles,
both roundabout directions, exit angles and numbered rings. Stage 0 shows plain arrows; stages 1..4 exercise
the near-view route, with each cell labelled when the driver falls back to an arrow. The renderer reads the
production driver's serialized polygons and double-buffer switches; it does not reproduce the geometry itself.
These are geometry previews, not photographs or a simulation of the cluster's fonts, colours or MOST timing.

On an automatically measured 126x77 HUD, ordinary static drawings use a 53x53 box with one scale for both axes;
Mapbox retains its original fitting bounds when its wings are narrowed. Near sharp turns and ramps have a longer shaft after the
bend so their heads clear the incoming stem or main road. Near Mapbox U-turn bodies use concentric circular edges with one
rounding step into the native grid, keeping their road, border and fill aligned. Near AA9–AA12 in both styles have
clean curved boundaries without rounding teeth. Parametric U-turns retain their selected outside; only their inner
edge is cleaned. Sharp-turn corners are rounded while their heads and straight endpoints stay fixed.
Roundabouts share one far/near drawing with a fixed circle diameter;
known exits have an 8px external shaft and the same Mapbox wing rules. Their inner circular edges have denser
samples without adding drawing commands or moving the input, exit, number or circle. Unknown angles show three
smooth circulation arrows with tangent heads and a plain entrance, without inventing an exit direction.
Explicit canvas/glyph pins and other buffer profiles retain their own ramp geometry. Junction selection and timing are unchanged. The full drawing batch
admits 64 commands (a complete Mapbox picture
can require 55); the in-flight window remains eight. Passing host geometry/transport tests does not establish
the readability of every maneuver or admission of a greater-than-32-command packet on a real head unit.

| Test | Covers |
|---|---|
| `test_sdr`, `test_sdr_drop` | Service discovery, channel drop list, audio mode, system-audio sink |
| `test_wpp` | Bluetooth wireless handshake framing |
| `test_bcl_detect` | Companion-app (BCL/Etch) link detection, incl. the BCL startup magic `12 34 56 78` |
| `test_spp_link_policy` | Silent links (MyBMW / AAIdrive) put on hold, Android Auto links never |
| `test_spp_direction` | Phone-opened (Android Auto) vs car-opened (BMW Apps) links, learning and switch-off |
| `test_session_lifecycle` | 400 session cycles with a position posted throughout (TSAN) |
| `test_session_owner` | Which transport (wireless / USB) may take the session from which |
| `test_usb_accessory` | USB accessory: devctl layout, frame lengths, bridge over a fake `/dev/oap` (pty), session limit, unplug, stop, a writer stuck on a phone that stopped reading, open / switch retries |
| `test_touch`, `test_touch_frame` | Touch decode against real captures (Supra pinch, 1440x540 split frames) |
| `test_ccs_decoder`, `test_ccs_push` | Controller decode (CCS35up + old CCS) against car captures |
| `test_most_msg`, `test_most_router`, `test_most_reassembler`, `test_most_registry` | MOST message parse and build, message classes, routing, joining segments, the registry |
| `test_most_trace` | `NBT_MOST_LOG` filter and the client's taps |
| `test_most_client`, `test_ccs_input` | MOST client against a fake `DsiClient` (`tests/fake_dsi_client.cpp`): request order, refusal, re-attach; a car capture from DSI frame to controller event |
| `test_ccs_config`, `test_ptt` | Controller settings, steering-wheel voice button timing |
| `test_volume_level`, `test_volume_input` | Car volume level against the car capture (AudioMaster 0x20/0x0C08), and from DSI frame to the overlay callback beside the controller |
| `test_aa_phone_status` | Android Auto phone status (ch 11, 0x8001): whether a call is ringing or active |
| `test_volume_pill` | Volume pill label (volume type, nav prompt focus) and drawing: layout per panel size, fill, label; writes `tests/build/volume_pill_*.ppm` to look at |
| `test_car_gps` | Car GPS decode (MOST 52/00 fkt 440 and CD/01 fkt C00, car captures), repeats and log cadence, the 3D fix check, from DSI frame to `LocationFix` and satellite count on the fake `DsiClient` |
| `test_aa_sensor_msg` | LOCATION (incl. 10-byte negative varints and the optional altitude, speed and bearing, which nothing sets yet) and GPS_SATELLITE event encodings, their age limits |
| `test_session_sensors` | Sensor channel in `aa_session` over a socket with the stub cryptor: SensorStartRequest, the events it starts, the satellite timer, old data |
| `test_ctl_wizard` | Wizard logic and env output |
| `test_voice_scenario` | Voice scenario default / off switch |
| `test_car_config` | `carplay.ini` parsing, NBT_SCREEN / NBT_VEHICLE, the display size with and without a coded size, driver's side |
| `test_video_geometry` (+ `src/sdr_builder.cpp`) | 480p, 720p and 1080p at 30 / 60 fps / unset across screen sizes: aspect ratio, phone insets, DPI, MINI calibration and touch coordinates |
| `test_pcm` | Ring buffer + resampler |
| `test_audio_mixer` | Browser mode mixer: ducking ramps, hold, saturation, gains; stream rate (declared / measured among the offered rates); drift loops P and PI in a one-hour closed loop at -300..+300 ppm |
| `test_audio_acks` | The session's deferred acks and underflow reports: off / on, sent guidance-media-system, a failed send, leftovers at a new stream, ack times, forced acks, `NBT_AA_MAX_UNACKED` |
| `test_keyframe_ask` | Keyframe request after a dropped video frame: focus off then on 500 ms later, once in 10 s, held back while iDrive has the screen, dropped when the session ends |
| `test_audio_config` | The audio settings: defaults, ranges and parsing of each browser / Bluetooth setting, `NBT_AUDIO_MODE` / `NBT_AUDIO_BT` precedence, the Entertainment rate (checkbox / `NBT_BROWSER_ENT_RATE`) and the drift default it sets |
| `test_media_catchup` | The media catch-up used while drift correction is off: learning the queue level, the floor, playing fast until back, the one-go drop and its spacing |
| `test_audio_channels` | The AA audio channel table: 8 / 9 / 16 <-> stream, other channels rejected, names, log order |
| `test_media_ack` | Deferred audio acks: acked once consumed, forced acks and skipped bytes, window-full count, a phone held to its window |
| `test_media_msgs` | AA media-channel messages byte for byte against Google's receiver library (media ack with arrival times, AudioUnderflowNotification) |
| `test_audio_format` | Offered AudioConfigs read back from the SDR, the phone's choice in AV START_INDICATION, guidance offered at one rate in browser mode |
| `test_route_policy` | Browser source build / release: grant timeout and 60 s backoff, release after `NBT_BROWSER_IDLE_S` with media and `NBT_BROWSER_PROMPT_IDLE_MS` without, no build while releasing, release timeout |
| `test_resampler` | speexdsp vs linear: passband 1-18 kHz, the 23 kHz alias, output length at 48 / 16 / 44.1 kHz, drift trim, chunked = whole, no click on trim changes, passthrough, engine switch, every trim clean across ±2 % (fixed-point speex needs a ratio denominator below 2^15) (link `src/audio/speex.c` built as C) |
| `rhmiapp_host_test` (+ `rhmiapp_fake_appframework`) | iDrive app logic against a fake framework |
| `test_entry_key` | What one press of the Open Android Auto entry / favourite key does, per daemon state |
| `test_kombi_nav_msg`, `test_kombi_graph`, `test_kombi_nav` (+ `src/cluster/nav_core.cpp src/cluster/j29_client.cpp -lpthread`) | Cluster/HUD arrows: ch 10 decode, graph bytes, state machine + client against a fake KOMBI, iDrive-route watch, the daemon runtime end to end |
| `test_media_payload.py` | Media metadata payloads |

## Source layout

- `src/`:
  - core: `main` (daemon loop, overlay ownership, control port, state file), `aa_session`, `aa_cryptor`,
    `tcp_server`, `sdr_builder`, `car_config.hpp`, `nbt_env.hpp`;
  - USB (experimental): `usb_accessory` (watcher + `/dev/oap` bridge), `usb_aoap.hpp` (aoap-switch devctls),
    `session_owner.hpp` (wireless vs USB: who owns the session, used by `startSession()` in `main`);
  - Bluetooth and Wi-Fi: `wireless_setup`, `bluetooth_manager`, `spp_rereg.hpp`, `dsi_client`;
  - video and touch: `video_manager`, `touch_probe` (+ `touch_frame.hpp`, `touch_types.hpp`);
  - MOST, in `src/most/` (the library: no Android Auto code, no environment reads, no consumer names): `most/client`
    (+ `most/msg.hpp`, `most/ids.hpp`, `most/router.hpp`, `most/reassembler.hpp`), and the `NBT_MOST_LOG` logger
    `most/trace` (+ `most/registry.hpp`);
  - consumers of the MOST client, in `src/car/`: `car/ccs_input` (+ `car/ccs_decoder.hpp`, `car/ccs_config.hpp`,
    `car/ptt.hpp`, `car/ctl_wizard.hpp`), with the keycodes in `aa_keys.hpp`, `car/volume_input`
    (+ `car/volume_level.hpp`) for the volume overlay, and `car/gps`, with the LOCATION event in
    `aa_sensor_msg.hpp`;
  - audio, in `src/audio/` (included as `"audio/<name>.hpp"`): `backend.hpp` (the `AudioBackend` interface main
    drives) with its three modes `bt_audio` (+ `bt_play`, `speech_out`), `browser_audio` and `a2i_audio`
    (+ `a2i_stream`); browser mode's parts: `stream_input.hpp` (one stream's state, by thread), `asound_device`
    (the libasound shim), `route_policy.hpp` (when the browser source is built and released), and its DSP: `mixer`
    (ducking, fades), `playout` (gap counters, late-input wait, pre-roll), `drift` (clock-drift loops),
    `stream_rate` (declared / measured rates), `resampler` (linear and speexdsp, through `speex.c` / `speex.h` and
    the vendored `third_party/speexdsp/`), `pcm_ring`; `config` (`NBT_AUDIO_MODE` and the browser / Bluetooth
    settings, read once at start-up), `channels.hpp` (AA channel <-> stream table), `mic_uplink` (car mic),
    `audio_route` (`audioconn` wrapper), `voice_scenario`, `audio_acks` (the session's deferred acks and underflow
    reports, over `media_ack.hpp`) + `aa_media_msgs.hpp` (media-channel messages);
  - cluster/HUD arrows: `kombi_nav` (+ `cluster/nav_msg.hpp`, `cluster/j29_graph.hpp`, `cluster/j29_graph_template.hpp`),
    `kombi_client`;
  - other: `crash_handler`, `license_text.hpp`, `screenshot` (`nbt-aad --screenshot`, + `screenshot_png.hpp`).
- `include/`: `a2i_client.h`, `dsi_controller.h`, `screen_video.h`.
- `rhmiapp/`: the iDrive PluginApp. `plugin/`: the legacy HmiMain3D plugin.
- `test_controls.cpp`: the controller monitor / wizard. `test_display.cpp`: a display test.

## Known issues and next steps

- Force Stop / Restart: the v1.8.3 state-file fix needs a car test.
- iDrive still reacts to touches while Android Auto is shown (the UDP touch stream goes to both).
- CarPlay after Android Auto (v1.8.6): confirm the CarPlay picture is no longer zoomed on a `1180_480` car.
- Firewall: `pf_aa --install` (one-time pf.conf rule + `NBT_KEEP_PF=1`) is the opt-in; making it the install default is open.
- The older CCS controller: knob rotation (v1.8.4) needs a car confirmation, including the turn direction.
- `carplay.ini` screen codings such as `1180_480` or `900_540` are the CarPlay picture size, not always the panel: set
  `NBT_SCREEN` to the real panel size (e.g. `1280x480`, `1440x540`) if Android Auto doesn't fill the screen.
- Media through the head unit's own audio path (A2I) is experimental and not audible yet.
- Cluster/HUD arrows (`kombi_nav`): confirm on the car that the head unit reaches the KOMBI directly, run a drive,
  and check the direction values other than LEFT / RIGHT / destination (parked).
- `NBT_SPEECH=1`: when the car's navigation speaks during an AA prompt, the AA prompt is cut (the car's prompter takes
  the shared endpoint). Between AA prompts the car's navigation speaks (endpoint opened per prompt, car-verified).
  After nbt-aad stops the focus is given back (the daemon waits up to 2 s at shutdown).
- Android Auto over USB (`NBT_USB=1`) needs a first car test. Check with the phone plugged in: does `ls /dev/android*`
  show a node (the car's medialauncher must still have its OAP probing on), does `/dev/oap*` appear after the
  `switch to accessory mode sent` line, and does `pidin fds | grep oap` show only nbt-aad on it? If BMW's
  `NBTMediaMainApp` (A4A) also has it open, the two share the phone's data and the session breaks.

## License

NBT-AAD is licensed under the **PolyForm Noncommercial License 1.0.0** (`SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0`).
The full text is embedded in `src/license_text.hpp` and printed by `./nbt-aad --license`.

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

NBT-AAD is free of charge. Selling it, or bundling it with anything sold, is not permitted.
If you paid for it, you were scammed: official releases are only published at https://github.com/Sq00ky/Supra-iDrive6-Android-Auto.

Android Auto is a trademark of Google LLC. BMW, iDrive, Toyota and GR Supra are trademarks of their owners. This
project is not affiliated with or endorsed by any of them.

### Third-party code

The browser audio mode's resampler is the speexdsp resampler (speexdsp 1.2.1, unmodified, in
`third_party/speexdsp/`; built through `src/audio/speex.c`). It is under its own BSD-3-Clause license, which applies to
those files and is reproduced here, as it requires for binary distributions (also in `third_party/speexdsp/COPYING`):

```
Copyright 2002-2008 	Xiph.org Foundation
Copyright 2002-2008 	Jean-Marc Valin
Copyright 2005-2007	Analog Devices Inc.
Copyright 2005-2008	Commonwealth Scientific and Industrial Research
                        Organisation (CSIRO)
Copyright 1993, 2002, 2006 David Rowe
Copyright 2003 		EpicGames
Copyright 1992-1994	Jutta Degener, Carsten Bormann

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

- Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.

- Redistributions in binary form must reproduce the above copyright
notice, this list of conditions and the following disclaimer in the
documentation and/or other materials provided with the distribution.

- Neither the name of the Xiph.org Foundation nor the names of its
contributors may be used to endorse or promote products derived from
this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR
CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

The sea-level table in `src/car/geoid.cpp` is copied unchanged from gpsd (`gpsd/geoid.c`), where it is generated from
EGM2008 with GeographicLib. It is under gpsd's BSD-2-Clause license, which applies to that table and is reproduced here, as
it requires for binary distributions:

```
Copyright by the GPSD project.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:

1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER
OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

## Experimental G30 cluster map

See [G30 independent Android Auto map](src/cluster/video/README.md) for the native PiP implementation, source build and runtime integration contract. The player includes native process supervision. Both receivers use the same release. See the [cluster code map](src/cluster/README.md).
