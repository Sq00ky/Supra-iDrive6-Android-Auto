# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Phone-side playlist provider. Only display text and row numbers need to leave the phone."""
import base64
import hashlib
import json
import math
import os
import re
import secrets
import tempfile
import time
import unicodedata
from dataclasses import dataclass
from http.client import HTTPException
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from urllib.error import HTTPError
from urllib.parse import parse_qs, urlencode, urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener


REDIRECT = "http://127.0.0.1:8888/callback"
SCOPES = "user-read-playback-state user-modify-playback-state playlist-read-private"
PAGE = 50
MAX_ITEMS = 1000


class SpotifyError(RuntimeError):
    def __init__(self, message, retry_after=0, status=None):
        super().__init__(message)
        self.retry_after = retry_after
        self.status = status


@dataclass(frozen=True)
class Playlist:
    artist: str
    titles: tuple
    current: int
    device: str
    context: str
    revision: str
    uris: tuple
    offsets: tuple  # Spotify positions, including holes from unavailable items


def _text(value):
    if not isinstance(value, str):
        return ""
    value = "".join(" " if unicodedata.category(c) in ("Cc", "Cs", "Cf", "Zl", "Zp") else c for c in value)
    return value.strip().encode()[:96].decode("utf-8", "ignore").rstrip()


def _track(item):
    if (not isinstance(item, dict) or item.get("type") != "track" or item.get("is_local")
            or item.get("is_playable") is False or item.get("restrictions")):
        return None
    uri, title = item.get("uri"), _text(item.get("name"))
    if title and isinstance(uri, str) and re.fullmatch("spotify:track:[a-zA-Z0-9]+", uri):
        return uri, title


class _Callback(BaseHTTPRequestHandler):
    timeout = 5

    def log_message(self, *args):
        pass  # The request URL contains the authorization code.

    def do_GET(self):
        url = urlsplit(self.path)
        query = parse_qs(url.query)
        if url.path != "/callback" or query.get("state") != [self.server.state]:
            self.send_error(400)
            return
        self.server.code = query.get("code", [""])[0]
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(b"Return to the Spotify HUD helper. You can close this tab.")


class _NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


class Spotify:
    def __init__(self, client_id: str, cache_path: Path):
        self.client_id = client_id
        self.path = cache_path
        self.http = build_opener(_NoRedirect)
        self._expires = self._retry_at = self._check_at = 0
        self._cached = None

    def login(self):
        verifier = secrets.token_urlsafe(64)
        digest = hashlib.sha256(verifier.encode()).digest()
        challenge = base64.urlsafe_b64encode(digest).decode().rstrip("=")
        try:
            with HTTPServer(("127.0.0.1", 8888), _Callback) as server:
                server.timeout = 1
                server.state = secrets.token_urlsafe(32)
                server.code = None
                params = dict(response_type="code", client_id=self.client_id, scope=SCOPES,
                              redirect_uri=REDIRECT, state=server.state,
                              code_challenge_method="S256", code_challenge=challenge)
                print("Open this link on this phone to sign in to Spotify:")
                print("https://accounts.spotify.com/authorize?" + urlencode(params), flush=True)
                deadline = time.monotonic() + 180
                while server.code is None and time.monotonic() < deadline:
                    server.handle_request()
        except OSError:
            raise SpotifyError("Cannot receive the Spotify login callback on port 8888") from None
        if not server.code:
            raise SpotifyError("Spotify login cancelled or timed out")
        self._token(grant_type="authorization_code", code=server.code, code_verifier=verifier,
                    redirect_uri=REDIRECT)

    def _send(self, request):
        remaining = self._retry_at - time.monotonic()
        if remaining > 0:
            raise SpotifyError("Spotify rate limit", math.ceil(remaining))
        try:
            with self.http.open(request, timeout=5) as response:
                if response.status == 204:
                    return {}
                result = json.load(response)
                if not isinstance(result, dict):
                    raise ValueError()
                return result
        except HTTPError as exc:
            exc.close()
            wait = 0
            if exc.code == 429:
                value = exc.headers.get("Retry-After", "")
                wait = max(1, int(value)) if value.isdecimal() and len(value) < 10 else 30
                self._retry_at = time.monotonic() + wait
            raise SpotifyError(f"Spotify HTTP {exc.code}", wait, exc.code) from None
        except (OSError, HTTPException, ValueError):
            raise SpotifyError("Cannot read Spotify response") from None

    def _token(self, **params):
        form = urlencode(dict(params, client_id=self.client_id)).encode()
        result = self._send(Request("https://accounts.spotify.com/api/token", data=form))
        refresh = result.get("refresh_token") or params.get("refresh_token")
        access = result.get("access_token")
        lifetime = result.get("expires_in")
        if (not isinstance(refresh, str) or not refresh or not isinstance(access, str)
                or not access or not isinstance(lifetime, int) or lifetime <= 0):
            raise SpotifyError("Incomplete Spotify authorization")
        # Keep only the refresh token on disk. A refresh may rotate it.
        if refresh != params.get("refresh_token"):
            tmp = None
            try:
                self.path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
                with tempfile.NamedTemporaryFile("w", dir=self.path.parent, delete=False) as tmp:
                    json.dump(dict(client_id=self.client_id, refresh_token=refresh), tmp)
                os.replace(tmp.name, self.path)
            except OSError:
                if tmp:
                    Path(tmp.name).unlink(missing_ok=True)
                raise SpotifyError("Cannot save private Spotify login") from None
        self._access = access
        self._expires = time.monotonic() + lifetime - 60

    def _refresh(self):
        try:
            if self.path.is_symlink() or (os.name == "posix" and self.path.stat().st_mode & 0o077):
                raise SpotifyError("Spotify login file must be private (mode 600)")
            saved = json.loads(self.path.read_text(encoding="utf-8"))
            if saved["client_id"] != self.client_id or not saved["refresh_token"]:
                raise ValueError()
        except (OSError, ValueError, TypeError, KeyError):
            raise SpotifyError("Run Spotify login first") from None
        self._token(grant_type="refresh_token", refresh_token=saved["refresh_token"])

    def _api(self, path, body=None, **params):
        url = "https://api.spotify.com/v1/" + path
        if params:
            url += "?" + urlencode(params)
        request = Request(url)
        if body is not None:
            request.method = "PUT"
            request.data = json.dumps(body).encode()
            request.add_header("Content-Type", "application/json")
        for attempt in range(2):
            if time.monotonic() >= self._expires:
                self._refresh()
            request.add_header("Authorization", "Bearer " + self._access)
            try:
                return self._send(request)
            except SpotifyError as exc:
                if exc.status != 401:
                    raise
                self._expires = 0
                if attempt or body is not None:  # Never replay a selection.
                    raise

    def _player(self):
        state = self._api("me/player")
        device, context = state.get("device"), state.get("context")
        if not isinstance(device, dict) or not isinstance(context, dict):
            return None
        context = context.get("uri")
        item = state.get("item")
        track = _track(item)
        if (state.get("is_playing") is not True or not track or not device.get("id")
                or device.get("is_active") is not True or device.get("is_private_session")
                or device.get("is_restricted") or str(device.get("type")).lower() != "smartphone"
                or not isinstance(context, str) or not re.fullmatch("spotify:playlist:[a-zA-Z0-9]+", context)):
            return None
        artists = item.get("artists")
        if not isinstance(artists, list):
            return None
        artist = _text(", ".join(_text(a.get("name")) for a in artists if isinstance(a, dict)))
        if not artist:
            return None
        return device["id"], context, track[0], artist

    def _revision(self, path):
        return self._api(path, fields="snapshot_id").get("snapshot_id")

    def _page(self, path, offset, limit):
        data = self._api(path + "/items", offset=offset, limit=limit, additional_types="track,episode",
                         fields="offset,total,items(is_local,item(type,uri,name,is_playable,is_local,restrictions))")
        total, items = data.get("total"), data.get("items")
        if (not isinstance(total, int) or data.get("offset") != offset or not isinstance(items, list)
                or len(items) != min(limit, total - offset)):
            raise SpotifyError("Incomplete Spotify playlist page")
        rows = []
        for i, entry in enumerate(items, offset):
            if isinstance(entry, dict) and not entry.get("is_local"):
                track = _track(entry.get("item"))
                if track:
                    rows.append((i, *track))
        return total, rows

    def snapshot(self):
        active = self._player()
        if not active:
            self._cached = None
            return None
        device, context, uri, artist = active
        path = "playlists/" + context.split(":")[-1]
        if not self._cached or self._cached[0] != context or time.monotonic() >= self._check_at:
            revision = self._revision(path)
            if not revision:
                return None
            if not self._cached or self._cached[:2] != (context, revision):
                total, rows = self._page(path, 0, PAGE)
                # Check all entries to rule out duplicate occurrences of the current URI.
                if total > MAX_ITEMS:
                    rows = []
                else:
                    for offset in range(PAGE, total, PAGE):
                        count, page = self._page(path, offset, PAGE)
                        if count != total:
                            return None
                        rows.extend(page)
                    if self._revision(path) != revision or self._player() != active:
                        return None
                self._cached = context, revision, rows
            self._check_at = time.monotonic() + 30
        _, revision, rows = self._cached
        matches = [i for i, row in enumerate(rows) if row[1] == uri]
        if len(matches) != 1 or len(rows) < 2:
            return None
        start = max(0, min(matches[0] - 50, len(rows) - 101))
        offsets, uris, titles = zip(*rows[start:start + 101])
        return Playlist(artist, titles, matches[0] - start, device, context, revision, uris, offsets)

    def play(self, playlist: Playlist, index: int, deadline: float):
        if type(index) is not int or not 0 <= index < len(playlist.titles) or index == playlist.current:
            return False
        path = "playlists/" + playlist.context.split(":")[-1]
        offset = playlist.offsets[index]
        _, rows = self._page(path, offset, 1)
        if (rows != [(offset, playlist.uris[index], playlist.titles[index])]
                or self._revision(path) != playlist.revision):
            self._cached = None
            return False
        if self._player() != (playlist.device, playlist.context, playlist.uris[playlist.current], playlist.artist):
            return False
        if time.monotonic() >= deadline:  # The validation requests may have been slow.
            return False
        self._api("me/player/play", device_id=playlist.device,
                  body={"context_uri": playlist.context, "offset": {"position": offset}})
        return True
