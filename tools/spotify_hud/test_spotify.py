# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Offline tests for Spotify's playlist, player and OAuth responses."""
import base64
import hashlib
import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch
from urllib.error import HTTPError
from urllib.parse import parse_qs, urlsplit

from spotify import MAX_ITEMS, REDIRECT, Spotify, SpotifyError, _Callback


def track(n):
    return dict(type="track", uri=f"spotify:track:{n}", name=f"Song {n}",
                artists=[{"name": "Singer"}, {"name": "Band"}])


class PlaylistTest(unittest.TestCase):
    def setUp(self):
        self.spotify = Spotify("client", Path("unused"))
        self.spotify._api = Mock(side_effect=self.respond)
        self.player = dict(is_playing=True, item=track(60),
                           device=dict(id="phone", is_active=True, type="Smartphone"),
                           context=dict(uri="spotify:playlist:abcdef"))
        self.revision = "v1"
        self.items = [dict(item=track(i)) for i in range(125)]
        self.selections = []
        self.pages = []

    def respond(self, path, **params):
        if path == "me/player":
            return self.player
        if path == "me/player/play":
            self.selections.append(params)
            return {}
        if path == "playlists/abcdef":
            return {"snapshot_id": self.revision}
        self.assertEqual(path, "playlists/abcdef/items")
        offset, limit = params["offset"], params["limit"]
        self.pages.append(offset)
        return dict(total=len(self.items), offset=offset, items=self.items[offset:offset + limit])

    def test_window_and_cache(self):
        p = self.spotify.snapshot()
        self.assertEqual((p.current, p.artist), (50, "Singer, Band"))
        self.assertEqual(p.titles, tuple(f"Song {i}" for i in range(10, 111)))
        self.assertEqual(p, self.spotify.snapshot())
        self.player["item"] = track(124)
        self.assertEqual(self.spotify.snapshot().current, 100)
        self.player["item"] = track(0)
        self.assertEqual(self.spotify.snapshot().current, 0)
        self.assertEqual(self.pages, [0, 50, 100])
        self.player["item"] = track(60)
        self.revision = "v2"
        self.spotify._check_at = 0
        self.assertNotEqual(p, self.spotify.snapshot())

    def test_skipped_items_preserve_original_offsets(self):
        self.items[61:66] = [None, {"item": None}, {"item": {"type": "episode"}},
                             {"is_local": True, "item": track(64)},
                             {"item": dict(track(65), is_playable=False)}]
        self.items[66]["item"]["name"] = "  A\t\x00B\n" + "é" * 60
        p = self.spotify.snapshot()
        self.assertEqual(p.titles[p.current + 1], "A  B " + "é" * 45)
        self.assertTrue(self.spotify.play(p, p.current + 1, float("inf")))
        self.assertEqual(self.selections, [dict(device_id="phone", body={
            "context_uri": "spotify:playlist:abcdef", "offset": {"position": 66}})])

    def test_no_guessing(self):
        self.items[124] = self.items[60]
        self.assertIsNone(self.spotify.snapshot())
        self.player["item"] = track(200)
        self.assertIsNone(self.spotify.snapshot())
        self.items = [dict(item=track(i)) for i in range(MAX_ITEMS + 1)]
        self.spotify._cached = None
        self.assertIsNone(self.spotify.snapshot())
        self.assertEqual(self.pages, [0, 50, 100, 0])

    def test_page_must_be_complete_and_consistent(self):
        self.spotify._revision = Mock(side_effect=["before", "after"])
        self.assertIsNone(self.spotify.snapshot())
        self.spotify._api.return_value = dict(offset=0, total=100, items=self.items[:49])
        self.spotify._api.side_effect = None
        with self.assertRaises(SpotifyError):
            self.spotify._page("playlists/abcdef", 0, 50)

    def test_stale_or_invalid_selection_never_sent(self):
        p = self.spotify.snapshot()
        self.assertFalse(self.spotify.play(p, 0, 0))  # expired while checking the context
        for pos in (-1, 101, True, p.current):
            self.assertFalse(self.spotify.play(p, pos, float("inf")))
        for change in (dict(is_playing=False), dict(context=None), dict(item=track(61)),
                       dict(item=None), dict(item=dict(track(60), artists=[]))):
            with patch.dict(self.player, change):
                self.assertFalse(self.spotify.play(p, 0, float("inf")))
        for change in (dict(id="other"), dict(is_active=False), dict(type="Computer"),
                       dict(is_restricted=True), dict(is_private_session=True)):
            with patch.dict(self.player["device"], change):
                self.assertFalse(self.spotify.play(p, 0, float("inf")))
        self.revision = "new"
        self.assertFalse(self.spotify.play(p, 0, float("inf")))
        self.revision = "v1"
        self.items[10] = dict(item=track(11))
        self.assertFalse(self.spotify.play(p, 0, float("inf")))
        self.assertFalse(self.selections)


class LoginTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "private" / "login.json"
        self.spotify = Spotify("client", self.path)
        self.spotify.http = Mock()

    @patch("spotify.HTTPServer")
    @patch("builtins.print")
    def test_pkce_and_refresh_rotation(self, output, http):
        server = http.return_value.__enter__.return_value
        server.handle_request.side_effect = lambda: setattr(server, "code", "authcode")
        token = dict(access_token="access", expires_in=3600)
        self.spotify._send = Mock(side_effect=[dict(token, refresh_token="first"),
                                               token, dict(token, refresh_token="second")])
        self.spotify.login()
        self.assertEqual(http.call_args.args[0], ("127.0.0.1", 8888))
        query = parse_qs(urlsplit(output.call_args.args[0]).query)
        params = parse_qs(self.spotify._send.call_args.args[0].data.decode())
        digest = hashlib.sha256(params["code_verifier"][0].encode()).digest()
        self.assertEqual(query["code_challenge"], [base64.urlsafe_b64encode(digest).decode().rstrip("=")])
        self.assertEqual(query["redirect_uri"], [REDIRECT])
        self.assertEqual(query["state"], [server.state])
        self.assertNotIn("client_secret", params)
        self.spotify._refresh()
        self.assertEqual(json.loads(self.path.read_text())["refresh_token"], "first")
        self.spotify._refresh()
        self.assertEqual(json.loads(self.path.read_text()), dict(client_id="client", refresh_token="second"))
        if os.name == "posix":
            self.assertEqual(self.path.stat().st_mode & 0o777, 0o600)
            self.path.chmod(0o644)
            with self.assertRaises(SpotifyError):
                self.spotify._refresh()

    def test_reject_different_state(self):
        request = Mock(path="/callback?code=fake&state=wrong")
        request.server.state = "correct"
        request.server.code = None
        _Callback.do_GET(request)
        self.assertIsNone(request.server.code)
        request.send_error.assert_called_once_with(400)

    def test_rate_limit_and_no_replay(self):
        self.spotify._access, self.spotify._expires = "token", float("inf")
        self.spotify.http.open.side_effect = HTTPError("", 429, "", {"Retry-After": "18"}, None)
        for _ in range(2):
            with self.assertRaises(SpotifyError) as exc:
                self.spotify.snapshot()
            self.assertEqual(exc.exception.retry_after, 18)
        self.spotify.http.open.assert_called_once()
        self.spotify._retry_at = 0
        self.spotify.http.open.side_effect = HTTPError("", 401, "", {}, None)
        with self.assertRaises(SpotifyError):
            self.spotify._api("me/player/play", body={"offset": {"position": 3}}, device_id="phone")
        request = self.spotify.http.open.call_args.args[0]
        self.assertEqual(request.get_method(), "PUT")
        self.assertEqual(request.full_url, "https://api.spotify.com/v1/me/player/play?device_id=phone")
        self.assertEqual(self.spotify.http.open.call_count, 2)


if __name__ == "__main__":
    unittest.main()
