<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
     Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) -->

# Cluster output

Vehicle profiles contain the hardware choices. The J29 Guidance driver and G30 video player implement the
protocols, navigation state and video playback.

| Location | Responsibility |
| --- | --- |
| `profiles/guidance.hpp` | J29/G30 Guidance endpoints, existing controller handles and the default vector backend. |
| `profiles/g30.hpp` | Verified G30 video geometry, Screen output, network addresses and metadata. |
| `profiles/video.hpp` | Shared Screen and video resource contract. |
| `j29_client.*`, `j29_display.*`, `j29_graph.hpp` | Shared SOME/IP turn-instruction client, graph builder and display implementation. |
| `j29_graph_template.hpp` | One captured J29 reference graph, used by both turn instructions and PiP. |
| `video/` | Android Auto stream negotiation, buffering, decoder, player and process supervision. |
| `video/native/` | Native PiP control, resource acquisition and QNX Screen presentation. |
| `nav_core.*`, `nav_msg.hpp`, `display.hpp` | Navigation messages, state machine and display interface. |
| `hud_terminal.*`, `hud6wa_*`, `hudterm*` | Existing MOST HUDTerminal transport and 6WA layout. |

## Build

Run `make all` in `milestone-7` with the QNX SDP 6.5 environment. Both cars
use the resulting `nbt-aad`, `rhmiapp/libNbtAad.so`, RHMI assets and
`build/cluster/unified/kombi-player`. The existing `NBT_CLUSTER` setting
selects the guidance backend. The independent **Cluster map profile** picker offers Off (default),
Automatic, Toyota Supra (J29) and BMW G30. The player verifies the DisplaySink notification
before configuring Guidance. Selection 1 accepts the G30 620×313 or Supra
460×237 inset. Selection 0 accepts the measured G30 277×160 HUD inset.

## Shared data, different presentations

The reference graph contains 97 startup and 6 cancellation messages captured
upstream from a J29. Its bytes and replay order are retained in one header.
The turn-instruction driver patches road names, distances, direction and lanes.
The G30 video client activates the configured Guidance application, registers a PiP resource, attaches it
to a working copy of the graph, and removes the template's text/bar overlays.

G30 factory captures supplied the 800×480 backing, 620×313 visible sink and
metadata used by the video profile. A shared Guidance graph does not prove
that another vehicle supports this video configuration. J29 video is therefore
not enabled by its build profile. A new supported output needs a verified
profile and capability selection, rather than another copy of the player.

See [video/README.md](video/README.md) for playback, deployment and validation
details. Run `make check-cluster-video` for profile and playback regressions;
the existing navigation tests continue to cover the shared Guidance backend.
