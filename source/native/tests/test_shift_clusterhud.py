"""ShiftDeck's worker as a clusterhud client, on a simulated HSFZ gateway.

The stand-in library (build/libfake-clusterhud.so) logs every client call. With CLUSTERHUD_SRC naming a
built clusterhud checkout (make there: out/host/clusterhud-svc and out/host/libclusterhud.so), one more
test runs the worker against the real service and its null back end playing a MINI F5x HUD.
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

    def test_rpm_and_speed_go_to_both_sides_then_come_down(self):
        self.install_service()
        self.write_prefs(5, 1)                       # 6500 RPM, km/h
        self.run_shift(6000, 100, 60, ["--clusterhud", str(self.prefs)])
        calls = self.calls()
        self.assertEqual(calls[0], "open shiftdeck 1")
        self.assertIn("claim 0 1 32", calls)          # SIDE of the cluster and the HUD, as a drawing
        self.assertIn("claim 1 1 32", calls)
        for display in (0, 1):
            self.assertIn("draw %d 1 urgent=0 polys=0 [3:6000 RPM] [4:100 km/h]" % display, calls)
            self.assertIn("draw %d 1 remove" % display, calls)
        self.assertEqual(calls[-1], "close")
        # One drawing per change: the same reading is not sent again.
        self.assertEqual(sum(c.startswith("draw 1 1 urgent") for c in calls), 1)

    def test_shift_target_and_units_come_from_the_settings_file(self):
        self.install_service()
        self.write_prefs(0, 0)                       # 6000 RPM, mph
        self.run_shift(6000, 100, 60, ["--clusterhud", str(self.prefs)])
        self.assertIn("draw 1 1 urgent=1 polys=0 [3:SHIFT 6000] [4:62 mph]", self.calls())

    def test_polygon_areas_get_the_rpm_bar(self):
        self.install_service()
        self.write_prefs(5, 1)
        self.run_shift(3000, 50, 60, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_SIZE": "200x40"})
        self.assertIn("draw 1 1 urgent=0 polys=2 [3:3000 RPM] [4:50 km/h]", self.calls())

    def test_only_the_display_that_takes_it(self):
        self.install_service()
        self.write_prefs(5, 1)
        err = self.run_shift(6000, 100, 60, ["--clusterhud", str(self.prefs)], {"FAKE_CHS_MODE": "hud"})
        calls = self.calls()
        self.assertFalse(any(c.startswith("draw 0 ") for c in calls))
        self.assertTrue(any(c.startswith("draw 1 1 urgent=0") for c in calls))
        self.assertIn("display 0 off", err)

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
        self.assertFalse(any(c.startswith("draw") for c in calls))
        self.assertEqual(calls.count("close"), 1)

    @unittest.skipUnless(os.environ.get("CLUSTERHUD_SRC"), "CLUSTERHUD_SRC names no clusterhud checkout")
    def test_real_service_null_back_end(self):
        src = Path(os.environ["CLUSTERHUD_SRC"]) / "out" / "host"
        for name in ("clusterhud-svc", "libclusterhud.so"):
            if not (src / name).exists():
                self.skipTest("clusterhud not built: %s" % (src / name))
        shm = self.dir / "shm"
        shm.mkdir()
        (self.home / "prefs").mkdir()
        (self.home / "prefs" / "keep").write_text("")   # the service stays up between runs
        self.install_service()
        self.write_prefs(5, 1)
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
        env = dict(os.environ, CHS_PORT=str(port), CHS_SHM_DIR=str(shm), CLUSTERHUD_HOME=str(self.home),
                   CHS_NULL_FAMILY="mini-f5x-hud")
        log = shm / "clusterhud-null.log"
        service = subprocess.Popen([src / "clusterhud-svc"], env=env,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline and not (log.exists() and "open" in log.read_text()):
                time.sleep(0.05)
            self.run_shift(6000, 100, 120, ["--clusterhud", str(self.prefs)],
                           {k: env[k] for k in ("CHS_PORT", "CHS_SHM_DIR", "CHS_NULL_FAMILY")},
                           library=src / "libclusterhud.so")
            deadline = time.monotonic() + 3
            text = ""
            while time.monotonic() < deadline:
                text = log.read_text()
                if "clear d=1 a=1" in text.split("show_drawing d=1 a=1 ")[-1]:
                    break
                time.sleep(0.05)
        finally:
            service.terminate()
            service.wait(10)
        drawings = [l for l in text.splitlines() if l.startswith("show_drawing d=1 a=1 ")]
        self.assertTrue(drawings, text)
        self.assertIn('text3="6000 RPM" text4="100 km/h"', drawings[0])
        # Taken down when the worker ends.
        self.assertIn("clear d=1 a=1", text.split("show_drawing d=1 a=1 ")[-1])
        # The MINI F5x cluster has no SIDE area: only the HUD shows it.
        self.assertFalse([l for l in text.splitlines() if l.startswith("show_drawing d=0 a=1 ")])


if __name__ == "__main__":
    unittest.main()
