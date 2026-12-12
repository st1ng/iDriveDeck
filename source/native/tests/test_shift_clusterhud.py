"""ShiftDeck's worker as a clusterhud client (one picture: gear, shift bar, RPM), on a simulated HSFZ gateway.

The stand-in library (build/libfake-clusterhud.so) logs every client call and can keep each picture. With
CLUSTERHUD_SRC naming a built clusterhud checkout (make there: out/host/clusterhud-svc and
out/host/libclusterhud.so), one more test runs the worker against the real service and its null back end
playing a MINI F5x HUD and a MINI digital cluster.
"""
from pathlib import Path
import os
import socket
import struct
import subprocess
import tempfile
import threading
import time
import unittest

from test_transport import exact, frame
from udp_test_socket import telemetry_socket

BUILD = Path(__file__).resolve().parents[1] / "build"
FAKE = BUILD / "libfake-clusterhud.so"


class Gateway:
    """Answers every RPM and speed read until the worker hangs up."""

    def __init__(self, rpm, kph):
        self.reply = {bytes.fromhex("f412010c"): "12f4410c%04x" % (rpm * 4),
                      bytes.fromhex("f412010d"): "12f4410d%02x" % kph}
        self.listener = socket.socket()
        self.listener.bind(("127.0.0.1", 0))
        self.listener.listen()
        self.listener.settimeout(5)
        self.port = self.listener.getsockname()[1]
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        try:
            conn = self.listener.accept()[0]
        except OSError:
            return
        with conn:
            conn.settimeout(5)
            try:
                while True:
                    size, _ = struct.unpack(">IH", exact(conn, 6))
                    reply = self.reply.get(exact(conn, size))
                    if reply:
                        conn.sendall(frame(1, bytes.fromhex(reply)))
            except (EOFError, OSError):
                pass

    def close(self):
        self.listener.close()
        self.thread.join(5)


class ShiftClusterhudTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.home = self.dir / "home"
        self.home.mkdir()
        self.log = self.dir / "chs.log"
        self.prefs = self.dir / "ShiftDeck.v2.prefs"

    def tearDown(self):
        self.tmp.cleanup()

    def install_service(self):
        (self.home / "libclusterhud-svc.so").write_bytes(b"")

    def write_prefs(self, target_index, metric):
        self.prefs.write_bytes(bytes([ord("G"), 1, target_index, metric]))

    def run_shift(self, rpm, kph, cycles, extra=(), env_extra=None, library=FAKE):
        env = dict(os.environ, CLUSTERHUD_HOME=str(self.home), FAKE_CHS_LOG=str(self.log))
        env.update(env_extra or {})
        gateway = Gateway(rpm, kph)
        args = [BUILD / "shift-deck", "--host", "127.0.0.1", "--port", str(gateway.port),
                "--cycles", str(cycles), *extra]
        if library:
            args += ["--clusterhud-lib", str(library)]
        try:
            with telemetry_socket() as udp:
                args += ["--udp-port", str(udp.getsockname()[1])]
                result = subprocess.run(args, capture_output=True, text=True, timeout=60, env=env)
        finally:
            gateway.close()
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stderr

    def calls(self):
        return self.log.read_text().splitlines() if self.log.exists() else []

    def pictures(self):
        return [c for c in self.calls() if c.startswith("bitmap ") and "remove" not in c and "busy" not in c]

    def strip(self, w, h, gear, rpm, tone="white", bar="fill"):
        return subprocess.run([BUILD / "shift-strip-dump", str(w), str(h), gear, str(rpm), tone, bar],
                              capture_output=True, check=True, timeout=10).stdout

    def test_one_picture_on_the_hud_then_taken_down(self):
        self.install_service()
        self.write_prefs(5, 1)                       # 6500 RPM
        dump = self.dir / "dump"
        dump.mkdir()
        err = self.run_shift(4049, 100, 80, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_DUMP": str(dump)})
        calls = self.calls()
        self.assertEqual(calls[0], "open shiftdeck 1")
        self.assertIn("claim 1 1 8", calls)          # the HUD's SIDE area, as a picture
        pictures = self.pictures()
        self.assertTrue(pictures, err)
        self.assertTrue(all(" 1 1 248x72 at 1,22 " in p for p in pictures), pictures)
        # A steady reading is one picture; the gear, once learnt, is the only change (ratio 40: the one gear seen).
        self.assertLessEqual(len(pictures), 2, pictures)
        self.assertEqual(len(set(pictures)), len(pictures))
        self.assertEqual((dump / "0.rgb").read_bytes(), self.strip(248, 72, "-", 4000))
        if len(pictures) > 1:
            self.assertEqual((dump / "1.rgb").read_bytes(), self.strip(248, 72, "1", 4000))
        self.assertEqual(calls[-2:], ["bitmap 1 1 remove", "close"])
        self.assertTrue((self.dir / "ShiftDeck.gears").exists())   # the learnt ratio is kept for the next run

    def test_mini_digital_cluster_gets_the_large_strip(self):
        self.install_service()
        self.write_prefs(5, 1)
        self.run_shift(3600, 50, 40, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_FAMILY": "mini-digital"})
        self.assertIn("claim 0 2 8", self.calls())
        self.assertTrue(all(" 0 2 356x96 at 0,0 " in p for p in self.pictures()), self.pictures())

    def test_shift_point_is_steady_red(self):
        self.install_service()
        self.write_prefs(0, 1)                       # 6000 RPM, limiter 6300
        dump = self.dir / "dump"
        dump.mkdir()
        self.run_shift(6120, 100, 80, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_DUMP": str(dump)})
        pictures = self.pictures()
        self.assertLessEqual(len(pictures), 2, pictures)   # no blink: only the gear may change
        self.assertEqual((dump / "0.rgb").read_bytes(), self.strip(248, 72, "-", 6100, "red", "red"))

    def test_limiter_blinks_by_the_clock(self):
        self.install_service()
        self.write_prefs(0, 1)                       # 6000 RPM, limiter 6300
        started = time.monotonic()
        self.run_shift(6620, 100, 80, ["--clusterhud", str(self.prefs)])
        took = time.monotonic() - started
        sums = [p.split(" sum ")[1] for p in self.pictures()]
        # red and dark in turn every 250 ms
        # (the run includes the worker's start and the session set-up, so only an upper bound by the clock)
        self.assertGreaterEqual(len(sums), 4, sums)
        self.assertLessEqual(len(sums), int(took / 0.25) + 2, sums)
        self.assertTrue(all(a != b for a, b in zip(sums, sums[1:])), sums)

    def write_hud(self, text):
        (self.dir / "ShiftDeck.hud").write_text(text)

    def test_hud_settings_off(self):
        self.install_service()
        self.write_prefs(5, 1)
        self.write_hud("hud=0\n")
        self.run_shift(4000, 100, 40, ["--clusterhud", str(self.prefs)])
        self.assertIn("claim 1 1 8", self.calls())   # the area is held, so switching on later shows at once
        self.assertEqual(self.pictures(), [])

    def test_hud_settings_size_offset_and_switches(self):
        self.install_service()
        self.write_prefs(5, 1)
        self.write_hud("size=216x72\nx_offset=-40\nshow_gear=0\ntone_digits=0\namber_pct=70\nrpm_format=full\n")
        dump = self.dir / "dump"
        dump.mkdir()
        self.run_shift(5600, 100, 40, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_DUMP": str(dump)})
        pictures = self.pictures()
        # centred in the 250-wide box at x 17, 40 to the left
        self.assertTrue(pictures and all(" 1 1 216x72 at -23,22 " in p for p in pictures), pictures)
        got = subprocess.run([BUILD / "shift-strip-dump", "--hide-gear", "--plain", "--full-rpm", "--zones", "70", "95",
                              "216", "72", "-", "5600", "amber", "fill"], capture_output=True, check=True).stdout
        self.assertEqual((dump / "0.rgb").read_bytes(), got)

    def test_hud_settings_cluster_target_and_frame_cap(self):
        self.install_service()
        self.write_prefs(0, 1)
        self.write_hud("target=cluster\n")
        err = self.run_shift(4000, 100, 30, ["--clusterhud", str(self.prefs)])
        self.assertIn("no display takes the picture", err)   # this MINI HUD car has no cluster picture surface
        self.log.unlink()
        self.write_hud("max_fps=2\n")                        # the limiter blinks at 4 changes a second, capped at 2
        started = time.monotonic()
        self.run_shift(6620, 100, 80, ["--clusterhud", str(self.prefs)])
        took = time.monotonic() - started
        self.assertLessEqual(len(self.pictures()), int(took * 2) + 1, self.pictures())

    def test_busy_service_gets_the_newest_state_only(self):
        self.install_service()
        self.write_prefs(0, 1)
        self.run_shift(6620, 100, 80, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_MODE": "busy"})
        calls = self.calls()
        self.assertIn("bitmap busy", calls)
        sums = [p.split(" sum ")[1] for p in self.pictures()]
        self.assertGreaterEqual(len(sums), 2)
        self.assertTrue(all(a != b for a, b in zip(sums, sums[1:])), sums)

    def test_waits_for_the_display_on_the_first_service_start(self):
        # the first caps answer comes before the service has found the car: no picture yet, but not off for good
        self.install_service()
        self.write_prefs(5, 1)
        err = self.run_shift(6000, 100, 120, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_MODE": "late"})
        calls = self.calls()
        self.assertIn("caps none", calls)
        self.assertIn("event caps_changed", calls)
        self.assertIn("waiting (no display takes the picture", err)
        self.assertNotIn("clusterhud: off", err)
        self.assertGreaterEqual(len(self.pictures()), 1)
        self.assertGreater(calls.index(self.pictures()[0]), calls.index("event caps_changed"))

    def test_a_refused_picture_is_tried_again(self):
        self.install_service()
        self.write_prefs(5, 1)
        err = self.run_shift(6000, 100, 200, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_MODE": "refused"})
        calls = self.calls()
        self.assertIn("event refused busy", calls)
        self.assertIn("event refused arg", calls)
        self.assertNotIn("clusterhud: off", err)
        self.assertIn("waiting (bitmap -2", err)
        after = calls[calls.index("event refused arg"):]
        self.assertTrue(any(c.startswith("release") for c in after), after)   # the area given back while waiting
        self.assertTrue(any(c.startswith("bitmap ") and "remove" not in c for c in after), after)   # and shown again

    def test_no_picture_surface(self):
        self.install_service()
        self.write_prefs(5, 1)
        err = self.run_shift(4000, 100, 30, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_FAMILY": "g30-high"})
        self.assertIn("no display takes the picture", err)
        self.assertNotIn("clusterhud: off", err)   # waiting, asked again later; never latched off
        self.assertFalse(any(c.startswith(("claim", "bitmap")) for c in self.calls()))
        self.assertEqual(self.calls()[-1], "close")

    def test_nothing_without_the_service_installed(self):
        self.write_prefs(5, 1)
        self.run_shift(6000, 100, 20, ["--clusterhud", str(self.prefs)])
        self.assertEqual(self.calls(), [])

    def test_nothing_without_the_switch(self):
        self.install_service()                       # LaunchDeck and the full-screen app never pass --clusterhud
        self.run_shift(6000, 100, 20)
        self.run_shift(6000, 100, 20, ["--speed-only", "--clusterhud", str(self.prefs)])
        self.assertEqual(self.calls(), [])

    def test_missing_library_leaves_shiftdeck_as_it_was(self):
        self.install_service()
        self.write_prefs(5, 1)
        err = self.run_shift(6000, 100, 20, ["--clusterhud", str(self.prefs)],
                             library=self.dir / "no-such-libclusterhud.so")
        self.assertIn("clusterhud unavailable", err)

    def test_gives_up_when_the_service_never_answers(self):
        self.install_service()
        self.write_prefs(5, 1)
        started = time.monotonic()
        err = self.run_shift(6000, 100, 700, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_MODE": "nosvc"})
        calls = self.calls()
        self.assertGreater(time.monotonic() - started, 10)
        self.assertIn("no answer from the service", err)
        self.assertFalse(any(c.startswith("bitmap") for c in calls))
        self.assertEqual(calls.count("close"), 1)

    @unittest.skipUnless(os.environ.get("CLUSTERHUD_SRC"), "CLUSTERHUD_SRC names no clusterhud checkout")
    def test_real_service_null_back_end(self):
        src = Path(os.environ["CLUSTERHUD_SRC"]) / "out" / "host"
        for name in ("clusterhud-svc", "libclusterhud.so"):
            if not (src / name).exists():
                self.skipTest("clusterhud not built: %s" % (src / name))
        for family, where, size in (("mini-f5x-hud", "d=1 a=1", "w=248 h=72"), ("mini-digital", "d=0 a=2", "w=356 h=96")):
            with self.subTest(family=family):
                text = self.real_run(src, family)
                shown = [l for l in text.splitlines() if l.startswith("show_bitmap " + where + " ")]
                self.assertTrue(shown, text)
                self.assertIn(size, shown[0])
                self.assertIn("clear " + where, text.split("show_bitmap " + where + " ")[-1])

    def real_run(self, src, family):
        run = self.dir / family
        shm, home = run / "shm", run / "home"
        (home / "prefs").mkdir(parents=True)
        shm.mkdir()
        (home / "prefs" / "keep").write_text("")   # the service stays up between runs
        (home / "libclusterhud-svc.so").write_bytes(b"")
        self.write_prefs(5, 1)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        env = dict(os.environ, CHS_PORT=str(port), CHS_SHM_DIR=str(shm), CLUSTERHUD_HOME=str(home),
                   CHS_NULL_FAMILY=family)
        log = shm / "clusterhud-null.log"
        service = subprocess.Popen([src / "clusterhud-svc"], env=env,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        text = ""
        try:
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline and not (log.exists() and "open" in log.read_text()):
                time.sleep(0.05)
            saved, self.home = self.home, home
            try:
                self.run_shift(4000, 100, 120, ["--clusterhud", str(self.prefs)],
                               {k: env[k] for k in ("CHS_PORT", "CHS_SHM_DIR", "CHS_NULL_FAMILY")},
                               library=src / "libclusterhud.so")
            finally:
                self.home = saved
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline:
                text = log.read_text()
                if "clear " in text.split("show_bitmap ")[-1]:
                    break
                time.sleep(0.05)
        finally:
            service.terminate()
            service.wait(10)
        return text


if __name__ == "__main__":
    unittest.main()
