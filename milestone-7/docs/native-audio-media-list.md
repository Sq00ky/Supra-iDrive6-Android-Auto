# Native Audio in the F30 high media list

Firmware selection and diagnostic behavior are described in
[Native media compatibility](native-media-compatibility.md). The Build66
addresses and private layout now live in a compiled compatibility profile.

The Build66 adapter replaces two existing placeholder rows with the current
Android Auto title and artist while Browser Audio owns the media route. It uses
the existing native high publisher and subscribers. Raw input decoding and
audio-source selection are unchanged.

Upstream v1.9.133 retains the Native Audio default Entertainment route `0x1d0`.
This adapter retains the verified legacy Browser route `0xb8` guard: select
**Disable Entertainment audio source**, or set `NBT_BROWSER_ENT=0`, to use the
tested list path. The upstream source default and A2I fallback stay unchanged.
Entertainment and custom routes do not mark the media record active for this
adapter; their native windows and media handoff need separate vehicle evidence.

## Native list ownership after CarPlay or radio

The high-list text decorator alone does not select the factory list controller.
CarPlay can leave its previous title in the HUD while the Android Auto media
record is current. The native IC input handler can also open the radio list and
act on its selected station while the daemon sends the same physical key to AA.

For the verified Build66 profile, the adapter also retains the root audio
window's existing input handler through a per-object vtable copy. On the IC
thread, fresh Native Audio playback redirects only decoded media keys54–56 to
the native C495 placeholder window and consumes their factory action. The
daemon remains the sole sender of Android Auto media commands; raw MOST input,
AA key codes, console handling and audio-source routing are unchanged. This
prevents the factory radio/CarPlay action from accompanying the AA action.

An already open audio popup can change to the AA list when the record becomes
active. A closed popup remains closed until wheel activity; metadata heartbeats
and input-hook installation retries do not reopen or repeatedly repaint it.
CarPlay window C49D/mode44 has an explicit profile guard because the factory
audio-window classifier does not include it. Rear control mode50, all four
native priority flags, foreign windows and other keys retain native handling.
The source mode and selected-mode fields are never overwritten.

When AA withdraws, the adapter restores the current factory list through its
native selector only if the displayed window is still the adapter's C495. It
does not reopen a closed popup or restore cached CarPlay text into a new source.
A PUSH release captured by the adapter remains consumed across source loss;
final hook removal waits for that release, retaining the callback library.

The last outgoing AA frame is tracked separately from popup visibility. If AA
withdraws after the popup has closed, the adapter requests one complete current
factory Content/Position/Info transaction with a fresh common generation. This
also covers CarPlay without new music metadata. All three native send results
are checked; HighUpdate's return value alone does not confirm them. One immediate
retry is allowed, then a later native publication/Get can retry the pending
withdrawal without a timer loop. Priority windows and invalid owner/subscriber
layouts defer publication. A complete newer nonempty factory frame releases the
AA lease, so later withdrawal does not erase that source's cached title. Empty
popup closure retains the lease until AA withdraws, even if the factory sent an
empty frame during closure. Native property
values, including the empty model's retained Position count, are not normalized.
These are sender receipts, not physical HUD acknowledgements.

This ownership path is specific to the fingerprinted Build66 IC controller. It
does not add a general audio-source observer or change the daemon's existing
media-key policy for inactive sources, J29, F15 or A2I. Offline tests cover the
controller and native high-list protocol. The owner accepted the complete
AA-to-CarPlay-to-AA handoff, including withdrawal without CarPlay music, in
integrated legacy Browser build `85fbbe2` on 2026-11-29. That is component
evidence, rather than a new installation of this refreshed PR head.

## Two different native states

| Window | Native role | Observed Russian rows |
| --- | --- | --- |
| `C495` | `CDMM_NO_AUDIO`, mode49: no active entertainment source | `Нет активного` / `источника развл.` |
| `C491` | `CDMM_BT_NotAvailable`, mode20: external Bluetooth media unavailable | `Внешние устр-ва` / `отсутствуют` |

These are native HMI states of the same media-list mechanism. The wording does
not diagnose the Android Auto USB connection. Browser Audio can be playing
successfully while the factory external-device list remains empty.

The exact window mapping comes from the saved Build66 HMI and GUI data, not
from a public BMW specification. The mode-name table includes
`CDMM_USB_NotAvailable`19, `CDMM_BT_NotAvailable`20 and `CDMM_NO_AUDIO`49.
The native constructor at `0x00F85ADC..0x00F85AFC` creates `C491` and stores
it in the mode20 slot at app+`7A8`. The independent IC-thread observation after
selecting stock Bluetooth returns window`C491` and audio mode20. The adapter
does not decorate the generic media/radio notice windows `C43D`/`C43C`.

The actual F30 capture while Native Audio played contained two rows with
IDs1/2, type2, formats1/1 and symbol0, a registered native subscriber, and
the two external-device labels above. Its native Info fields at offsets
`2C/44/48` were `3/1/3`; the saved GUI defines `C491` with
ListIdentifier3, ListFormat1 and ListColor3. These fields are also shared by
other windows and cannot identify the context alone. The previous emulator fixture
opened only `C495`, whose corresponding values are `0/1/2`. The earlier
`d7e436b` guard therefore omitted the real-car media-placeholder case.

The real-car snapshot contains cached mode20 in the pinned audio-mode controller.
`C491` additionally requires this exact mode. Other modes, including USB19
and rear-control priority50, are rejected even with two rows. Generic `C43D`
can carry rear-control notices and is excluded entirely. Android Auto over USB
is a separate transport from the factory USB media-device state.

Both accepted windows still require the exact two-row shape, a supported HMI,
fresh complete metadata, a Playing/Stopped status and an open stream on the
granted Native Audio media route.
Localized label text is never used as the guard. Radio, telephone, real device
lists, changed row layouts and other HMI builds retain their native behavior.
Stopping, pausing or losing the Native Audio route restores each unchanged
adapter-owned row to its saved native value.

A partial in-place metadata write is rejected without withdrawing the last
complete view. Its original freshness deadline still applies. A complete inactive
record or removal of the record file withdraws the view immediately.

## Bluetooth-style presentation

This feature adds the stock Bluetooth high-list vocabulary: previous/current/next
rows, native skip symbols and a selected row. The current title occupies the
centre row; the artist uses the native list header. Each text is bounded to
25 UTF-16 units. The accepted two-label implementation remains the fallback.

The factory C491/C495 model stays two-row. Only outgoing native properties use
temporary three-row views. Content, position and list information are published
with the same native generation to the same existing subscriber cohort. Empty or
different subscriber lists retain the two-label view. A partially failed send
discards the richer view and schedules one fresh native-generation redraw.
The adapter also answers native Content and Info Gets from the last committed
view, preserving row-ID, selector and requester semantics. Position Get retains
the factory's unsupported response. Subscription initialization and repeated
subscriptions use the same cached position count and focus as the rich content,
including the Position property's separate mode0 publication path.
If the metadata reader holds its lock during publication, the IC thread uses
the committed frame while it is still fresh and schedules a retry. This applies
to Get responses and complete native update transactions; it does not extend
playback freshness or retain a partially failed transaction.
Yandex Music can report `stopped` between titles while its Native Audio stream
and route remain open. That status retains the list and selection, including
when new metadata precedes `playing`. Closing the stream, losing its route,
missing/expired metadata or stopping AAD still withdraws the list immediately.

Wheel decisions and Android Auto key dispatch still have one owner. The daemon
shares the Native Audio previous/next choice with the existing MOST wheel-press
handler and mirrors it, with the last wheel activity time, into the metadata record.
Closing the popup keeps the chosen button; the informational title is never selected.
Before the first selection, Next is shown and used by a press. Playback heartbeats
do not reopen the popup. Pause, source loss, player change, metadata expiry
and shutdown clear the presentation state. No native Bluetooth or CarPlay input
controller is activated; the daemon's Android Auto key callback is unchanged.
Previous sends the existing Android Auto Previous command once; restart-from-beginning
versus previous-track behavior remains the phone player's decision.

The upstream opt-in `NBT_KOMBI_LIST` instance keeps priority when it owns the
wheel: its cursor supplies Previous/Next, its title row sends no key, and its
wheel events do not change this adapter's remembered selection. Media updates,
expiry and session cleanup also reach that list.

The instrument cluster and HUD consume this native high-list protocol. Exact
header placement, orange highlighting and truncation remain physical display
checks; a virtual MOST consumer verifies the emitted layout and selection but
does not emulate the cluster's own renderer.

## Settings and upstream documentation

- **Use Native Audio instead of Bluetooth** selects Browser Audio. The upstream
  author describes why this source does not automatically supply the factory
  Bluetooth media UI in [issue163](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/issues/163).
- **Song title in gauge cluster** is a separate navigation-street-line feature
  on6WA. The [v1.9.116 release notes](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/releases/tag/v1.9.116)
  distinguish it from J29's native track-list support. It is not required for
  the F30 high-list adapter and can remain off.
- **Native Functionality Media Controls Restore** follows upstream v1.9.125:
  Native Audio forces it on and hides the checkbox; an explicit `NBT_LCI_MEDIA`
  still wins. The legacy Browser choice follows the remembered upper/lower
  button when the upstream own-list instance does not own the wheel.
- **Nav prompts mixed into Music** changes prompt audio routing, not native
  media-list recognition or Unicode metadata.

BMW's public [Bluetooth audio FAQ](https://faq.bmwusa.com/s/article/Connectivity-Bluetooth-Bluetooth-Audio-k8vpo?language=en_US)
describes external Bluetooth devices and their activation in MEDIA. It does not
document these internal window IDs or the aftermarket Browser Audio adapter.

## Validation scope

The owner accepted the BT-style list, track titles, remembered previous/next
selection, track changes and bidirectional media handoff on BMW F30 / 6WA / HUD
with Build66 / NBTevo_N18032I, ending with integrated legacy Browser build
`85fbbe2`. Artist metadata is displayed when supplied; stock BT/Yandex Music
also showed title-only behavior on this car, which this change does not fix.
This main-based PR carries the same adapter, record format and compatibility
profile; its new commit and the upstream own-list interaction are host-checked,
not a separate car test. Entertainment/front-player extensions require their
own validation and are not included here.

The current upstream includes navigation graphics, roundabouts and native
speed-bar suppression from #317, #318 and #346. This media adapter leaves those
features and the cluster media card unchanged.
