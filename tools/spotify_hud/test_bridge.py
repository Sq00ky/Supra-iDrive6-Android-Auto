# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""No car, Spotify credentials or network needed."""
from dataclasses import replace
import hmac
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import Mock, patch

from bridge import Bridge, pairing_key
from spotify import Playlist, SpotifyError

KEY = bytes(range(32))
CAR = ("172.16.224.1", 12345)
VIEW = Playlist("Artist", ("one", "二", "three"), 1, "phone", "context", "rev", ("a", "b", "c"), (0, 1, 4))


def signed(body):
    return hmac.new(KEY, body, "sha256").digest() + body


class BridgeTest(unittest.TestCase):
    def setUp(self):
        clock = patch("bridge.time.monotonic", return_value=100)
        self.now = clock.start()
        self.addCleanup(clock.stop)
        self.api = Mock()
        self.api.snapshot.return_value = VIEW
        self.bridge = Bridge(self.api, KEY)
        self.serial = 0

    def poll(self):
        self.serial += 1
        self.nonce = f"{self.serial:032x}".encode()
        self.get = signed(b"GET " + self.nonce + b"\n")
        reply = self.bridge.handle(self.get, CAR)
        body = reply[32:]
        self.assertEqual(reply, signed(body))
        self.assertEqual(body.split()[1], self.nonce)
        return body

    def selection(self):
        self.bridge.refresh()
        generation = self.poll().split()[2]
        return signed(b"PLAY %s %s 2\n" % (self.nonce, generation))

    def test_poll_uses_cache_and_replaces_generation_on_device_change(self):
        self.assertEqual(self.poll(), b"EMPTY " + self.nonce + b"\n")
        self.api.snapshot.assert_not_called()
        self.assertTrue(self.bridge.wake.is_set())
        self.bridge.refresh()
        body = self.poll()
        generation = body.split()[2]
        self.assertRegex(generation, rb"^[0-9a-f]{32}$")
        self.assertEqual(body, b"LIST %s %s 1\n" % (self.nonce, generation) + "Artist\none\n二\nthree\n".encode())
        self.now.return_value += 4
        self.bridge.refresh()
        self.assertEqual(self.poll().split()[2], generation)
        self.now.return_value += 4
        self.api.snapshot.return_value = replace(VIEW, device="another")
        self.bridge.refresh()
        self.assertNotEqual(self.poll().split()[2], generation)

    def test_invalid_packets_cannot_wake_worker(self):
        request = signed(b"GET " + b"a" * 32 + b"\n")
        for packet in (b"", request[32:], request[:-1] + b"!", signed(request[32:].upper()),
                       signed(request[32:] + b"\n"), signed(b"GET short\n")):
            self.assertIsNone(self.bridge.handle(packet, CAR))
        self.assertFalse(self.bridge.wake.is_set())

    def test_selection_requires_peer_nonce_generation_and_index_then_consumes_all_polls(self):
        play = self.selection()
        body = play[32:]
        self.bridge.handle(play, (CAR[0], CAR[1] + 1))
        for invalid in (body.replace(self.nonce, b"f" * 32), body.replace(body.split()[2], b"e" * 32),
                        body[:-2] + b"1\n", body[:-2] + b"3\n", body[:-2] + b"-1\n", body + b"PLAY\n"):
            self.bridge.handle(signed(invalid), CAR)
        self.bridge.refresh()
        self.api.play.assert_not_called()
        later = self.selection()
        for packet in (play, later, play):
            self.assertIsNone(self.bridge.handle(packet, CAR))
        self.assertTrue(self.poll().startswith(b"EMPTY "))
        self.api.play.assert_not_called()
        self.bridge.refresh()
        self.api.play.assert_called_once_with(VIEW, 2, 105)
        self.now.return_value += 4
        self.bridge.refresh()
        self.assertNotEqual(self.poll().split()[2], body.split()[2])

    def test_get_replay_cannot_revive_play_and_snapshot_expires(self):
        play = self.selection()
        self.now.return_value += 6
        self.assertIsNone(self.bridge.handle(self.get, CAR))
        self.bridge.handle(play, CAR)
        self.assertTrue(self.poll().startswith(b"LIST "))
        self.now.return_value += 6
        self.assertTrue(self.poll().startswith(b"EMPTY "))
        self.bridge.refresh()
        self.api.play.assert_not_called()
        self.assertNotEqual(self.poll().split()[2], play[32:].split()[2])

    def test_selection_during_snapshot_is_not_overwritten(self):
        play = self.selection()

        def during_refresh():
            self.bridge.handle(play, CAR)
            return VIEW

        self.now.return_value += 4
        self.api.snapshot.side_effect = during_refresh
        self.bridge.refresh()
        self.assertTrue(self.poll().startswith(b"EMPTY "))
        self.bridge.refresh()
        self.api.play.assert_called_once_with(VIEW, 2, 105)

    def test_delayed_worker_drops_expired_selection(self):
        play = self.selection()
        self.now.return_value += 4
        self.bridge.handle(play, CAR)
        self.now.return_value += 2
        self.bridge.refresh()
        self.api.play.assert_not_called()

    @patch("builtins.print")
    def test_retry_after_withdraws_old_view(self, _print):
        play = self.selection()
        self.api.snapshot.side_effect = SpotifyError("Spotify HTTP 429", retry_after=20)
        self.now.return_value += 4
        self.bridge.refresh()
        self.bridge.handle(play, CAR)
        self.assertTrue(self.poll().startswith(b"EMPTY "))
        self.api.snapshot.side_effect = None
        self.now.return_value += 19
        self.bridge.refresh()
        self.assertEqual(self.api.snapshot.call_count, 2)
        self.now.return_value += 1
        self.bridge.refresh()
        self.assertNotEqual(self.poll().split()[2], play[32:].split()[2])
        self.api.play.assert_not_called()

    def test_key_creation_is_private_and_idempotent(self):
        with tempfile.TemporaryDirectory() as directory:
            keyfile = Path(directory) / "key"
            key = pairing_key(keyfile, create=True)
            self.assertEqual(len(key), 32)
            self.assertEqual(key, pairing_key(keyfile, create=True))
            keyfile.write_text("invalid")
            with self.assertRaises(SpotifyError):
                pairing_key(keyfile)
            if os.name == "posix":
                keyfile.write_text(key.hex())
                keyfile.chmod(0o644)
                with self.assertRaises(SpotifyError):
                    pairing_key(keyfile)


if __name__ == "__main__":
    unittest.main()
