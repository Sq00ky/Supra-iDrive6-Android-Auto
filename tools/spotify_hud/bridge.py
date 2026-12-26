#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Run on the phone. The car polls a signed, short-lived view of Spotify's current playlist."""
import argparse
from collections import deque
import hmac
from ipaddress import IPv4Address
import json
import os
from pathlib import Path
import re
import secrets
import socket
import threading
import time

from spotify import Spotify, SpotifyError

PORT = 52831
GET = re.compile(rb"GET ([0-9a-f]{32})\n")
PLAY = re.compile(rb"PLAY ([0-9a-f]{32}) ([0-9a-f]{32}) (0|[1-9][0-9]{0,2})\n")


class Bridge:
    def __init__(self, spotify, key):
        self.spotify = spotify
        self.key = key
        self.lock = threading.Lock()
        self.wake = threading.Event()
        self.pending = None
        self.playlist = None
        self.due = self.expires = 0
        self.seen = set()
        self.answered = deque(maxlen=4)
        self._rotate()

    def _rotate(self):
        self.generation = secrets.token_hex(16).encode()
        self.answered.clear()

    def handle(self, packet, peer):
        body = packet[32:]
        if not hmac.compare_digest(packet[:32], hmac.digest(self.key, body, "sha256")):
            return
        get = GET.fullmatch(body)
        play = PLAY.fullmatch(body)
        if not get and not play:
            return
        with self.lock:
            now = time.monotonic()
            if self.playlist and now >= self.expires:
                self.playlist = None
                self._rotate()
            view = self.playlist
            if play:
                nonce, generation, number = play.groups()
                index = int(number)
                deadline = next((end for n, p, end in self.answered if n == nonce and p == peer), 0)
                if (view and now < deadline and generation == self.generation
                        and index < len(view.titles) and index != view.current):
                    self.pending = (view, index, deadline)
                    self.playlist = None
                    self.due = 0
                    self._rotate()  # Consume the entire view before the API call, including on failure.
                    self.wake.set()
                return

            nonce = get[1]
            if nonce in self.seen:
                return  # Replaying a GET must never renew an old PLAY's five-second window.
            if len(self.seen) >= 4096:
                self.seen.clear()
                self._rotate()
            self.seen.add(nonce)
            if now >= self.due:
                self.wake.set()
            if view is None:
                reply = b"EMPTY " + nonce + b"\n"
            else:
                self.answered.append((nonce, peer, now + 5))
                header = b"LIST %s %s %d\n" % (nonce, self.generation, view.current)
                # Spotify supplies cleaned, UTF-8 bounded strings. Keep URIs and account data on the phone.
                reply = header + ("\n".join((view.artist, *view.titles)) + "\n").encode()
        return hmac.digest(self.key, reply, "sha256") + reply

    def refresh(self):
        # Only this worker talks to Spotify. A wheel press can arrive during a slow refresh.
        with self.lock:
            now = time.monotonic()
            play, self.pending = self.pending, None
            if not play and now < self.due:
                return
        try:
            if play:
                view, index, deadline = play
                if now < deadline:
                    self.spotify.play(view, index, deadline)  # Revalidates device, current track and playlist.
                return
            view = self.spotify.snapshot()
        except SpotifyError as exc:
            with self.lock:
                self.pending = self.playlist = None
                self._rotate()
                self.due = time.monotonic() + max(5, exc.retry_after)
            print(f"Spotify unavailable ({exc}). Will retry on a later poll.", flush=True)
            return
        with self.lock:
            if self.pending:
                return  # Don't republish the pre-selection snapshot.
            if view != self.playlist or time.monotonic() >= self.expires:
                self._rotate()
            self.playlist = view
            self.expires = time.monotonic() + 12
            self.due = now + 4

    def worker(self):
        while self.wake.wait():
            self.wake.clear()
            self.refresh()

    def serve(self, bind, car):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
            sock.bind((bind, PORT))
            threading.Thread(target=self.worker, daemon=True).start()
            print(f"Listening for HUD polls on {bind}:{PORT}", flush=True)
            while True:
                try:
                    packet, peer = sock.recvfrom(128)  # The largest valid request is 107 bytes.
                    if car and peer[0] != car:
                        continue
                    reply = self.handle(packet, peer)
                    if reply:
                        sock.sendto(reply, peer)
                except ConnectionError:
                    continue  # The car may disconnect at any time.


def private_text(path):
    if path.is_symlink() or (os.name == "posix" and path.stat().st_mode & 0o077):
        raise SpotifyError(f"{path} must be private (mode 600)")
    return path.read_text(encoding="utf-8").strip()


def pairing_key(path, create=False):
    if create and not path.exists():
        with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as f:
            f.write(secrets.token_hex(32) + "\n")
    value = private_text(path)
    if not re.fullmatch("[0-9a-f]{64}", value):
        raise SpotifyError(f"Invalid pairing key in {path}")
    return bytes.fromhex(value)


def address(value):
    ip = IPv4Address(value)
    if ip.is_unspecified or ip.is_multicast or ip.is_reserved:
        raise argparse.ArgumentTypeError("use a specific Wi-Fi IPv4 address")
    return str(ip)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--login", action="store_true", help="authorize Spotify and generate the pairing key")
    mode.add_argument("--bind", type=address, help="phone IPv4 address on the car Wi-Fi")
    parser.add_argument("--client-id", help="Spotify app client ID for --login")
    parser.add_argument("--car", type=address, help="accept packets only from this head unit IPv4")
    args = parser.parse_args()
    folder = Path.home() / ".config" / "spotify-hud"
    auth, key = folder / "auth.json", folder / "key"
    if args.login:
        if not args.client_id or args.car:
            parser.error("--login requires --client-id and does not use --car")
        folder.mkdir(mode=0o700, parents=True, exist_ok=True)
        Spotify(args.client_id, auth).login()
        pairing_key(key, create=True)
        print(f"Copy the 64 hex digits in {key} to NBT_SPOTIFY_PSK in nbt-aad.env. Keep the key private.")
        return
    if args.client_id:
        parser.error("--client-id is only for --login")
    if not auth.is_file() or not key.is_file():
        parser.error("run --login --client-id CLIENT_ID first")
    client = json.loads(private_text(auth))["client_id"]
    Bridge(Spotify(client, auth), pairing_key(key)).serve(args.bind, args.car)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
    except (OSError, SpotifyError) as exc:
        raise SystemExit(str(exc)) from None
    except (ValueError, KeyError, TypeError):
        raise SystemExit("Invalid private settings. Run --login --client-id CLIENT_ID again.") from None
