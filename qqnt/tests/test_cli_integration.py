"""End-to-end checks for the mcpplibs.cmdline-based qqnt_onebot CLI."""
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import tempfile
import time
import unittest


def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


@unittest.skipUnless(os.environ.get("QQNT_ONEBOT_BIN"), "set QQNT_ONEBOT_BIN to the built executable")
class CliIntegrationTests(unittest.TestCase):
    def setUp(self):
        self.exe = str(Path(os.environ["QQNT_ONEBOT_BIN"]).resolve())
        self.tmp = tempfile.TemporaryDirectory()
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("DEEPSUKI_")}

    def tearDown(self):
        self.tmp.cleanup()

    def run_cli(self, *args, env=None):
        return subprocess.run(
            [self.exe, *args],
            cwd=self.tmp.name,
            env=self.env if env is None else env,
            capture_output=True,
            text=True,
            timeout=15,
        )

    def test_help_version_and_completions(self):
        ver = self.run_cli("--version")
        self.assertEqual(ver.returncode, 0, ver.stderr)
        self.assertTrue(ver.stdout.strip())

        sub_ver = self.run_cli("version")
        self.assertEqual(sub_ver.returncode, 0, sub_ver.stderr)
        self.assertIn("qqnt_onebot ", sub_ver.stdout)

        help_cfg = self.run_cli("help", "config")
        self.assertEqual(help_cfg.returncode, 0, help_cfg.stderr)
        self.assertIn("init", help_cfg.stdout)
        self.assertIn("set", help_cfg.stdout)

        comp = self.run_cli("completions", "bash")
        self.assertEqual(comp.returncode, 0, comp.stderr)
        self.assertIn("__complete", comp.stdout)

        help_common = self.run_cli("--help")
        self.assertEqual(help_common.returncode, 0, help_common.stderr)
        self.assertIn("--agent-skill-doc", help_common.stdout)
        self.assertNotIn("--msf-host", help_common.stdout)

        help_all = self.run_cli("--help", "--all")
        self.assertEqual(help_all.returncode, 0, help_all.stderr)
        self.assertIn("device", help_all.stdout)
        self.assertIn("--http-port", help_all.stdout)

        help_expert = self.run_cli("--help", "--all", "--expert")
        self.assertEqual(help_expert.returncode, 0, help_expert.stderr)
        self.assertIn("--msf-host", help_expert.stdout)

        skill_root = self.run_cli("--agent-skill-doc")
        self.assertEqual(skill_root.returncode, 0, skill_root.stderr)
        self.assertIn("configuration", skill_root.stdout)

        skill_topic = self.run_cli("--agent-skill-doc", "configuration")
        self.assertEqual(skill_topic.returncode, 0, skill_topic.stderr)
        self.assertIn("DEEPSUKI_QSIGN_API_TOKEN", skill_topic.stdout)

        skill_run = self.run_cli("run", "--agent-skill-doc")
        self.assertEqual(skill_run.returncode, 0, skill_run.stderr)
        self.assertIn("--defer-login", skill_run.stdout)

    def test_config_crud_and_redaction(self):
        cfg = str(Path(self.tmp.name) / "app.json")
        res = self.run_cli("config", "init", cfg, "--device-name", "CliBot")
        self.assertEqual(res.returncode, 0, res.stderr)

        # Refuse accidental overwrite without --force.
        refused = self.run_cli("config", "init", cfg)
        self.assertNotEqual(refused.returncode, 0)

        forced = self.run_cli("config", "init", cfg, "--force", "--device-name", "CliBot2")
        self.assertEqual(forced.returncode, 0, forced.stderr)

        self.assertEqual(self.run_cli("-c", cfg, "config", "set", "qq.sign_api_key", "super-secret-key").returncode, 0)
        self.assertEqual(self.run_cli("-c", cfg, "config", "set", "qq.suki_command", "false").returncode, 0)
        self.assertEqual(self.run_cli("-c", cfg, "config", "set", "qr.style", "ascii").returncode, 0)
        self.assertEqual(self.run_cli("-c", cfg, "config", "set", "qq.guid", "random").returncode, 0)
        self.assertNotEqual(self.run_cli("-c", cfg, "config", "set", "qq.platform", "invalid").returncode, 0)
        self.assertNotEqual(self.run_cli("-c", cfg, "config", "set", "qq.msf_port", "99999").returncode, 0)

        show = self.run_cli("-c", cfg, "config", "show", "--json")
        self.assertEqual(show.returncode, 0, show.stderr)
        self.assertNotIn("super-secret-key", show.stdout)
        parsed = json.loads(show.stdout)
        self.assertTrue(parsed["qq"]["sign_api_key_set"])
        self.assertFalse(parsed["qq"]["suki_command"])
        self.assertEqual(parsed["qr"]["style"], "ascii")

        got_key = self.run_cli("-c", cfg, "config", "get", "qq.sign_api_key")
        self.assertEqual(got_key.returncode, 0, got_key.stderr)
        self.assertEqual(got_key.stdout.strip(), "<set>")

        self.assertEqual(self.run_cli("-c", cfg, "config", "unset", "qq.flash_save_dir").returncode, 0)
        self.assertEqual(self.run_cli("config", "check", cfg).returncode, 0)

    def test_endpoint_management_and_validation(self):
        cfg = str(Path(self.tmp.name) / "ep.json")
        self.assertEqual(self.run_cli("config", "init", cfg).returncode, 0)

        # Non-loopback listener without token must be rejected.
        bad = self.run_cli(
            "-c", cfg, "endpoint", "add", "lan-http",
            "--type", "http", "--host", "0.0.0.0", "--port", "5799",
        )
        self.assertNotEqual(bad.returncode, 0)
        self.assertIn("access_token", bad.stderr)

        good = self.run_cli(
            "-c", cfg, "endpoint", "add", "extra-rws",
            "--type", "reverse_ws", "--url", "ws://127.0.0.1:9999/ws",
            "--token", "my-ep-secret", "--reconnect-ms", "2000",
        )
        self.assertEqual(good.returncode, 0, good.stderr)

        self.assertEqual(self.run_cli("-c", cfg, "endpoint", "disable", "extra-rws").returncode, 0)
        self.assertEqual(self.run_cli("-c", cfg, "endpoint", "enable", "extra-rws").returncode, 0)
        self.assertEqual(self.run_cli("-c", cfg, "endpoint", "set", "extra-rws", "--post-format", "cq").returncode, 0)

        listing = self.run_cli("-c", cfg, "endpoint", "list", "--json")
        self.assertEqual(listing.returncode, 0, listing.stderr)
        self.assertNotIn("my-ep-secret", listing.stdout)
        eps = json.loads(listing.stdout)
        match = [e for e in eps if e["name"] == "extra-rws"]
        self.assertEqual(len(match), 1)
        self.assertTrue(match[0]["access_token_set"])
        self.assertEqual(match[0]["post_format"], "cq")

        self.assertEqual(self.run_cli("-c", cfg, "endpoint", "remove", "extra-rws").returncode, 0)
        self.assertEqual(self.run_cli("config", "check", cfg).returncode, 0)

    def test_device_and_keystore_commands(self):
        cfg = str(Path(self.tmp.name) / "dev.json")
        self.assertEqual(self.run_cli("config", "init", cfg).returncode, 0)

        before = json.loads(self.run_cli("-c", cfg, "device", "show", "--json").stdout)
        self.assertNotEqual(self.run_cli("-c", cfg, "device", "regen-guid").returncode, 0)
        self.assertEqual(self.run_cli("-c", cfg, "device", "regen-guid", "--yes").returncode, 0)
        after = json.loads(self.run_cli("-c", cfg, "device", "show", "--json").stdout)
        self.assertNotEqual(before["guid"], after["guid"])

        ks_path = Path(self.tmp.name) / "fake_keystore.json"
        ks_missing = self.run_cli("keystore", "status", "--path", str(ks_path), "--json")
        self.assertEqual(ks_missing.returncode, 0, ks_missing.stderr)
        self.assertFalse(json.loads(ks_missing.stdout)["exists"])

        ks_path.write_text("{}", encoding="utf-8")
        self.assertNotEqual(self.run_cli("keystore", "clear", "--path", str(ks_path)).returncode, 0)
        self.assertTrue(ks_path.exists())
        self.assertEqual(self.run_cli("keystore", "clear", "--path", str(ks_path), "--yes").returncode, 0)
        self.assertFalse(ks_path.exists())

    def test_control_commands_against_live_management_listener(self):
        cfg = Path(self.tmp.name) / "live.json"
        mgmt_port = free_port()
        http_port = free_port()
        mgmt_token = "cli-test-mgmt-token-123456"
        cfg.write_text(json.dumps({
            "onebot": {"endpoints": [
                {"name": "http", "type": "http", "host": "127.0.0.1", "port": http_port}
            ]},
            "qq": {
                "guid": "00112233445566778899aabbccddeeff",
                "msf_host": "127.0.0.1",
                "msf_port": 9,
                "sign_url": "http://127.0.0.1:9/sign",
                "auto_login": False,
                "suki_command": True,
            },
        }), encoding="utf-8")

        proc = subprocess.Popen(
            [
                self.exe, "run", "--config", str(cfg), "--defer-login",
                "--mgmt-host", "127.0.0.1", "--mgmt-port", str(mgmt_port),
                "--mgmt-token", mgmt_token,
            ],
            cwd=self.tmp.name,
            env=self.env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            deadline = time.monotonic() + 5.0
            while True:
                self.assertIsNone(proc.poll(), "server exited early")
                try:
                    with socket.create_connection(("127.0.0.1", mgmt_port), timeout=0.2):
                        break
                except OSError:
                    if time.monotonic() >= deadline:
                        self.fail("management listener did not start")
                    time.sleep(0.02)

            common = ["--mgmt-host", "127.0.0.1", "--mgmt-port", str(mgmt_port), "--mgmt-token", mgmt_token]
            caps = self.run_cli("control", "capabilities", *common)
            self.assertEqual(caps.returncode, 0, caps.stderr)
            self.assertIn("api_version", caps.stdout)

            status = self.run_cli("control", "status", "--json", *common)
            self.assertEqual(status.returncode, 0, status.stderr)
            self.assertFalse(json.loads(status.stdout)["online"])

            suki_off = self.run_cli("control", "suki", "off", *common)
            self.assertEqual(suki_off.returncode, 0, suki_off.stderr)
            self.assertIn("off", suki_off.stdout)
            self.assertFalse(json.loads(cfg.read_text(encoding="utf-8"))["qq"]["suki_command"])

            logs = self.run_cli("control", "logs", "--json", *common)
            self.assertEqual(logs.returncode, 0, logs.stderr)
            self.assertIn("items", json.loads(logs.stdout))

            logout = self.run_cli("control", "logout", "--no-login", *common)
            self.assertEqual(logout.returncode, 0, logout.stderr)
        finally:
            if proc.poll() is None:
                proc.send_signal(signal.SIGTERM)
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()


if __name__ == "__main__":
    unittest.main()
