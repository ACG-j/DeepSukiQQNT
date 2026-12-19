"""Exercise configuration generation and validation without network access."""
import json
import pathlib
import os
import signal
import socket
import subprocess
import time
import sys
import tempfile
import unittest

EXE = sys.argv.pop(1)


class ConfigIntegration(unittest.TestCase):
    @unittest.skipUnless(os.name == "posix", "POSIX process signals")
    def test_shutdown_does_not_miss_stop_requests(self):
        env = {k: v for k, v in os.environ.items() if not k.startswith("DEEPSUKI_")}
        for sig in (signal.SIGTERM, signal.SIGINT):
            with self.subTest(signal=sig), tempfile.TemporaryDirectory() as temp:
                with socket.socket() as sock:
                    sock.bind(("127.0.0.1", 0))
                    addr = sock.getsockname()
                args = [str(pathlib.Path(EXE).resolve()), "--host", "127.0.0.1",
                        "--http-port", str(addr[1]), "--no-ws", "--no-auto-login",
                        "--defer-login", "--msf-host", "127.0.0.1"]
                with subprocess.Popen(args, cwd=temp, env=env, stdout=subprocess.DEVNULL,
                                      stderr=subprocess.DEVNULL) as proc:
                    try:
                        deadline = time.monotonic() + 5
                        while True:
                            self.assertIsNone(proc.poll(), "exited before listening")
                            try:
                                with socket.create_connection(addr, timeout=.2):
                                    break
                            except OSError:
                                if time.monotonic() >= deadline:
                                    self.fail("server did not start")
                                time.sleep(.02)
                        proc.send_signal(sig)
                        proc.send_signal(sig)
                        self.assertEqual(proc.wait(timeout=4), 0)
                    finally:
                        if proc.poll() is None:
                            proc.kill()

    def test_config_commands_apply_cli_overrides_and_check_before_write(self):
        env = {k: v for k, v in os.environ.items() if not k.startswith("DEEPSUKI_")}
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / "input.json"
            output = pathlib.Path(temp) / "output.json"
            path.write_text(json.dumps({"qq": {"device_name": "JsonDevice"}}), encoding="utf-8")
            args = [EXE, "--device-name", "CliDevice", "--config", str(path),
                    "--init-config", str(output)]
            checked = subprocess.run(args + ["--check-config"], env=env,
                                     capture_output=True, timeout=10)
            self.assertEqual(checked.returncode, 0, checked.stderr)
            self.assertIn(b"valid; OneBot endpoints:", checked.stdout)
            self.assertFalse(output.exists())

            created = subprocess.run(args, env=env, capture_output=True, timeout=10)
            self.assertEqual(created.returncode, 0, created.stderr)
            self.assertEqual(json.loads(output.read_text(encoding="utf-8"))["qq"]["device_name"],
                             "CliDevice")

            rejected = subprocess.run([EXE, "--config", str(output), "--check-config", "--no-ws"],
                                      env=env, capture_output=True, timeout=10)
            self.assertEqual(rejected.returncode, 2)
            self.assertIn(b"configure OneBot endpoints in the JSON file", rejected.stderr)

    def test_generated_device_config_round_trips(self):
        env = {k: v for k, v in os.environ.items() if not k.startswith("DEEPSUKI_")}
        with tempfile.TemporaryDirectory() as temp:
            path = pathlib.Path(temp) / "device.json"
            copied = pathlib.Path(temp) / "copied.json"
            created = subprocess.run([EXE, "--init-config", str(path), "--device-name", "UnitDevice"],
                                     env=env, capture_output=True, timeout=10)
            self.assertEqual(created.returncode, 0, created.stderr)
            original = json.loads(path.read_text(encoding="utf-8"))["qq"]
            self.assertEqual(original["device_name"], "UnitDevice")
            self.assertRegex(original["guid"], r"^[0-9a-f]{32}$")

            replayed = subprocess.run([EXE, "--config", str(path), "--init-config", str(copied)],
                                      env=env, capture_output=True, timeout=10)
            self.assertEqual(replayed.returncode, 0, replayed.stderr)
            restored = json.loads(copied.read_text(encoding="utf-8"))["qq"]
            self.assertEqual(restored["guid"], original["guid"])
            self.assertEqual(restored["device_name"], original["device_name"])

    def test_template_and_validation(self):
        with tempfile.TemporaryDirectory() as temp:
            env = dict(os.environ)
            env.pop("DEEPSUKI_QSIGN_API_TOKEN", None)
            path = pathlib.Path(temp) / "config.json"
            created = subprocess.run([EXE, "--init-config", str(path)], env=env, capture_output=True, timeout=10)
            self.assertEqual(created.returncode, 0, created.stderr)
            data = json.loads(path.read_text(encoding="utf-8"))
            self.assertEqual(len(data["onebot"]["endpoints"]), 4)
            checked = subprocess.run([EXE, "--config", str(path), "--check-config"], env=env, capture_output=True, timeout=10)
            self.assertEqual(checked.returncode, 0, checked.stderr)
            self.assertEqual(data["qq"]["sign_api_key"], "")
            data["qq"]["sign_api_key"] = "bad\nheader"
            path.write_text(json.dumps(data), encoding="utf-8")
            rejected = subprocess.run([EXE, "--config", str(path), "--check-config"], env=env, capture_output=True, timeout=10)
            self.assertNotEqual(rejected.returncode, 0)
            self.assertNotIn(b"bad", rejected.stderr)
            env["DEEPSUKI_QSIGN_API_TOKEN"] = "fixture-override"
            checked = subprocess.run([EXE, "--config", str(path), "--check-config"], env=env, capture_output=True, timeout=10)
            self.assertEqual(checked.returncode, 0, checked.stderr)
            data["onebot"]["endpoints"][0]["port"] = 99999
            path.write_text(json.dumps(data), encoding="utf-8")
            checked = subprocess.run([EXE, "--config", str(path), "--check-config"], env=env, capture_output=True, timeout=10)
            self.assertNotEqual(checked.returncode, 0)
            self.assertIn(b"port", checked.stderr)


if __name__ == "__main__":
    unittest.main()
