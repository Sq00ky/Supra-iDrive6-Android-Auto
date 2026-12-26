# Browse a Spotify playlist on the F-series HUD

This experiment builds on [the F-series MOST list in #445](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/pull/445).
It needs a build with both changes. The car display and Android phone setup still need testing on hardware.

## Wheel controls

1. Start playing a track in a playlist on Spotify on the Android Auto phone.
2. Roll up once for **Previous** or down once for **Next**. Pressing either still sends the usual AA command.
3. Keep rolling in the same direction. The three displayed rows scroll through earlier or later titles.
   Rolling back to the current song returns to the shortcuts. The list stops at each end of the available tracks.
4. Press on a highlighted title to play it directly. A selection closes the list. Letting the list fade cancels browsing.

The titles follow the saved playlist order, even when shuffle is on. Previous and Next follow the player's normal
skip behaviour. Selecting a title starts that position in the playlist and may change the pending playback queue.

## What you need

- Wireless Android Auto, Native Audio, steering wheel media controls enabled and a working F-series cluster list.
  Leave `NBT_F_KOMBI_LIST` on automatic and leave the Ethernet list `NBT_KOMBI_LIST` off. Verify the normal pop-up
  while parked before pairing. With HUD disabled, look in the instrument cluster.
- A phone with Python 3.9 or newer (for instance, Termux), network access to Spotify while on the car Wi-Fi, and a
  [Spotify developer app](https://developer.spotify.com/dashboard) for personal use. The
  [playback endpoint](https://developer.spotify.com/personal/documentation/web-api/reference/start-a-users-playback)
  requires Spotify Premium. No AAIdrive connection or additional Python packages are needed.

## Pair the phone

1. In the Spotify app settings in the developer dashboard, enable the Web API and register the exact redirect URI
   `http://127.0.0.1:8888/callback`. Copy the **client ID**. The helper uses PKCE and needs no client secret.
2. Copy `spotify.py` and `bridge.py` together to a private directory on the phone. From that directory run

   ```sh
   python bridge.py --login --client-id YOUR_CLIENT_ID
   ```

   Open the printed sign-in URL **on that phone**. The authorization grants access to playback state, private
   playlists and playback control. The helper keeps the refresh token in `~/.config/spotify-hud/auth.json`.
3. Read `~/.config/spotify-hud/key` privately. Copy just the 64 lowercase hex digits into a new line
   `NBT_SPOTIFY_PSK=YOUR_64_HEX_DIGITS` in the head unit's `nbt-aad.env`, then restart NBT-AAD.
   Keep the file and the pairing key private. Never copy your Spotify login, access token or refresh token to the car.
4. Connect to wireless AA. Find the phone's IPv4 address on the car Wi-Fi in Android's network details.
   Run the helper with that address, replacing the placeholders below. The optional `--car` restricts the sender
   to the head unit's Wi-Fi address.

   ```sh
   python bridge.py --bind PHONE_WIFI_IP --car HEAD_UNIT_WIFI_IP
   ```

   Keep the helper running. If the Wi-Fi address changes, restart it with the new address. Allow a few seconds for
   the first playlist fetch. The helper fetches only when the car polls it. Stop it with Ctrl+C.

## When the standard controls stay on screen

- Check that the active playback device is the connected smartphone, a song is playing, and its title and artist
  match the Android Auto metadata exactly. Private sessions, restricted devices, paused playback, a missing artist
  or a track that appears twice in the playlist prevent browsing. A change of source or track cancels a selection.
- Use a [playlist the Spotify Web API can read](https://developer.spotify.com/personal/documentation/web-api/reference/get-playlists-items).
  Spotify editorial playlists, albums, Liked Songs and manually queued tracks outside the active playlist are
  unsupported. The helper handles up to 1,000 entries and shows up to 101 playable tracks around the current one.
  It skips unavailable items and episodes while preserving each track's original position.
- Look for `[FKombiList]` in the daemon log. If the helper reports an API error or loses access, the car drops stale
  titles and keeps the standard shortcuts. A sent selection is not a playback acknowledgement. The helper checks
  the active device, current track, playlist revision and selected item again before issuing one playback request.
- The car uses the wireless AA peer address and polls UDP port 52831 on the phone every two seconds while eligible.
  The existing control port stays local. HMAC-SHA256 authenticates the messages. Titles and artist names are
  visible to anyone who can read the network traffic, so use a trusted car network. A firewall or Android network
  policy may prevent replies. USB-only connections have no wireless AA peer.

To disable, remove `NBT_SPOTIFY_PSK` and restart NBT-AAD. To unpair fully, revoke the app in your Spotify account
and remove the saved login and key from the phone. A new key requires pairing again.

## Checks

From the repository root on a Linux host with the normal test dependencies, run

```sh
make -C milestone-7/tests run-test_spotify_hud run-test_f_kombi_list
python3 -B -m unittest discover -s tools/spotify_hud
```

The tests use a fake MOST client, a loopback phone and mocked Spotify responses. For a parked car check, start
in the middle of a short playlist of distinct titles. Check both shortcuts, two or more rolls in either direction,
selecting a non-adjacent song, long titles, timeout, moving to FM and disconnecting the helper. Confirm the HUD
actually highlights the intended row before pressing. The three-title MOST row layout is experimental.
