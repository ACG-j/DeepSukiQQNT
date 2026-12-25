"""Tests for the Windows bundle packager and one-click launcher."""
import ast
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

SCRIPTS = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("run_trial", SCRIPTS / "windows_bundle" / "run_trial.py")
launcher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(launcher)

packager_spec = importlib.util.spec_from_file_location("package_windows_all", SCRIPTS / "package_windows_all.py")
packager = importlib.util.module_from_spec(packager_spec)
packager_spec.loader.exec_module(packager)


class PrepareTests(unittest.TestCase):
    def test_new_configuration_is_relocatable_and_reused(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            data = root / "data"
            def init(command, **_kwargs):
                Path(command[-1]).write_text(json.dumps({"qq": {}, "qr": {}, "onebot": {}}), encoding="utf-8")
            with mock.patch.multiple(launcher, ROOT=root, DATA=data, CONFIG=data / "config.json",
                                     SECRETS=data / "trial-secrets.json", EXE=root / "qqnt_onebot.exe"), \
                 mock.patch.object(launcher.subprocess, "run", side_effect=init) as run:
                credentials = launcher.prepare()
                config_bytes = launcher.CONFIG.read_bytes()
                config = json.loads(config_bytes)
                self.assertEqual(config["qq"]["keystore"], "data/keystore.json")
                self.assertEqual(config["qr"]["file"], "data/qrcode.png")
                self.assertEqual(launcher.prepare(), credentials)
                self.assertEqual(launcher.CONFIG.read_bytes(), config_bytes)
                run.assert_called_once()

    def test_existing_config_without_secrets_is_preserved(self):
        with tempfile.TemporaryDirectory() as temp:
            data = Path(temp)
            config = data / "config.json"
            config.write_text("existing", encoding="utf-8")
            with mock.patch.multiple(launcher, DATA=data, CONFIG=config, SECRETS=data / "trial-secrets.json"):
                with self.assertRaisesRegex(RuntimeError, "configuration was not changed"):
                    launcher.prepare()
            self.assertEqual(config.read_text(encoding="utf-8"), "existing")


class StageWebuiTests(unittest.TestCase):
    def test_stages_all_webui_runtime_modules_and_local_imports(self):
        root = Path(__file__).resolve().parents[2]
        webui_src = root / "webui"
        expected = {
            path.name
            for path in webui_src.glob("*.py")
            if not path.name.startswith("test_")
        }
        with tempfile.TemporaryDirectory() as temp:
            stage = Path(temp) / "DeepSukiQQNT"
            stage.mkdir()
            frontend = Path(temp) / "dist"
            frontend.mkdir()
            (frontend / "index.html").write_text("<!doctype html>", encoding="utf-8")
            with mock.patch.multiple(packager, STAGE=stage, FRONTEND=frontend):
                packager.stage_webui()
            staged_webui = stage / "webui"
            actual = {path.name for path in staged_webui.glob("*.py")}
            self.assertEqual(actual, expected)
            self.assertTrue((staged_webui / "requirements.txt").is_file())
            self.assertTrue((staged_webui / "src" / "data" / "faces.json").is_file())

            all_repo_modules = {path.stem for path in webui_src.glob("*.py")}
            for path in staged_webui.glob("*.py"):
                tree = ast.parse(path.read_text(encoding="utf-8"))
                for node in ast.walk(tree):
                    names = []
                    if isinstance(node, ast.Import):
                        names = [alias.name.split(".")[0] for alias in node.names]
                    elif isinstance(node, ast.ImportFrom) and node.module and node.level == 0:
                        names = [node.module.split(".")[0]]
                    for name in names:
                        if name in all_repo_modules:
                            self.assertIn(f"{name}.py", actual, f"{path.name} imports missing {name}.py")

            if importlib.util.find_spec("aiohttp") is not None:
                env = {k: v for k, v in os.environ.items() if k != "PYTHONPATH"}
                check = subprocess.run(
                    [sys.executable, "-c", "import sys; sys.path.insert(0, sys.argv[1]); import server", str(staged_webui)],
                    cwd=temp,
                    env=env,
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(check.returncode, 0, check.stderr)


if __name__ == "__main__":
    unittest.main()
