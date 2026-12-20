"""Exercise the version gate without building or packaging QQNT."""

from contextlib import redirect_stdout
from io import StringIO
import os
import shutil
import subprocess
import sys
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

if __package__:
    from . import build_release, build_silk, qqnt_version
else:
    import build_release
    import build_silk
    import qqnt_version


class ReleaseVersionTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = self.root = Path(temp.name)
        self.header = root / build_release.VERSION_HEADER
        self.header.parent.mkdir(parents=True)
        self.header.write_text('inline constexpr std::string_view kFrameworkVersion = "1.2.3";\n')
        self.manifest = root / "mcpp.toml"
        self.manifest.write_text('[package]\nversion = "1.2.3" # mirror\n[build]\n')
        root_patch = patch.object(build_release, "ROOT", root)
        root_patch.start()
        self.addCleanup(root_patch.stop)

    def test_development_and_matching_tag(self):
        for env in ({}, {"GITHUB_REF": "refs/heads/main"}, {"GITHUB_REF": "refs/tags/v1.2.3"}):
            with self.subTest(env=env), patch.dict(os.environ, env, clear=True):
                self.assertEqual(build_release.check_version(), "1.2.3")

    def test_wrong_tag(self):
        with patch.dict(os.environ, {"GITHUB_REF": "refs/tags/v1.2.4"}):
            with self.assertRaisesRegex(SystemExit, r"tag v1\.2\.4 does not match kFrameworkVersion"):
                build_release.check_version()

    def test_stale_manifest_without_tag(self):
        self.manifest.write_text('[package]\nversion = "1.2.2"\n')
        with patch.dict(os.environ, clear=True):
            with self.assertRaisesRegex(SystemExit, r"package\.version 1\.2\.2 does not match kFrameworkVersion"):
                build_release.check_version()

    def test_version_in_another_table_is_not_package_version(self):
        self.manifest.write_text('[package]\nname = "qqnt"\n[other]\nversion = "1.2.3"\n')
        with self.assertRaisesRegex(SystemExit, r"missing \[package\] version string"):
            build_release.check_version()

    def test_missing_header_declaration(self):
        self.header.write_text('// inline constexpr std::string_view kFrameworkVersion = "1.2.3";\n')
        with self.assertRaisesRegex(SystemExit, "kFrameworkVersion was not found"):
            build_release.check_version()

    def test_prerelease_tag(self):
        self.write_versions("1.2.4-rc.1")
        with patch.dict(os.environ, {"GITHUB_REF": "refs/tags/v1.2.4-rc.1"}):
            self.assertEqual(build_release.check_version(), "1.2.4-rc.1")
        with patch.dict(os.environ, {"GITHUB_REF": "refs/tags/v1.2.4"}):
            with self.assertRaisesRegex(SystemExit, "does not match kFrameworkVersion"):
                build_release.check_version()

    def write_versions(self, version):
        self.header.write_text(f'inline constexpr std::string_view kFrameworkVersion = "{version}";\n')
        self.manifest.write_text(f'[package]\nversion = "{version}" # mirror\n[build]\n')

    def snapshot(self):
        return self.header.read_bytes(), self.manifest.read_bytes()

    def set_version(self, version, *, dry_run=False):
        with redirect_stdout(StringIO()) as output:
            qqnt_version.set_version(self.root, version, dry_run=dry_run)
        return output.getvalue()

    @patch.dict(os.environ, clear=True)
    def test_release_channels(self):
        for phase in ("alpha", "beta", "rc"):
            self.write_versions(f"1.2.4-{phase}.1")
            self.assertEqual(qqnt_version.release_flag(self.root, []), "--prerelease")
        self.write_versions("1.2.4")
        self.assertEqual(qqnt_version.release_flag(self.root, ["v1.2.3", "webui-v9.0.0"]), "--latest")
        self.assertEqual(qqnt_version.release_flag(self.root, ["v1.2.10"]), "--latest=false")
        self.assertEqual(qqnt_version.release_flag(self.root, ["v1.3.0"]), "--latest=false")
        marker = self.root / ".github/release-notes/v1.2.4.prerelease"
        marker.parent.mkdir(parents=True)
        marker.touch()
        self.assertEqual(qqnt_version.release_flag(self.root, []), "--prerelease")

    def test_version_order(self):
        versions = [
            "1.2.3-alpha.1", "1.2.3-alpha.2", "1.2.3-alpha.10",
            "1.2.3-beta.1", "1.2.3-rc.1", "1.2.3-rc.2",
            "1.2.3-rc.10", "1.2.3", "1.2.4-alpha.1", "1.3.0", "2.0.0",
        ]
        for old, new in zip(versions, versions[1:]):
            with self.subTest(old=old, new=new):
                self.write_versions(old)
                self.set_version(new)
                self.assertEqual(qqnt_version.read_versions(self.root)[0].value, new)
                before = self.snapshot()
                with self.assertRaisesRegex(SystemExit, "cannot downgrade"):
                    self.set_version(old)
                self.assertEqual(self.snapshot(), before)

    def test_reject_invalid_versions(self):
        before = self.snapshot()
        for value in ("1.2", "01.2.3", "1.02.3", "1.2.03", "v1.2.3", "1.2.3+build",
                      "1.2.3-rc", "1.2.3-rc.0", "1.2.3-rc.01", "1.2.3-alpha.-1",
                      "1.2.3-beta.０", "1.2.3-preview.1", "1.2.3 ", "1.2.3\n"):
            with self.subTest(value=value):
                with self.assertRaisesRegex(SystemExit, "invalid version"):
                    self.set_version(value)
                self.assertEqual(self.snapshot(), before)

    def test_invalid_current_version(self):
        self.write_versions("1.2.3-rc.0")
        before = self.snapshot()
        with self.assertRaisesRegex(SystemExit, "invalid version"):
            build_release.check_version()
        with self.assertRaisesRegex(SystemExit, "invalid version"):
            self.set_version("1.2.4")
        self.assertEqual(self.snapshot(), before)

    def test_manifest_preflight(self):
        for text in (
            '[package]\nversion = 123\n',
            '[package]\nversion = "1.2.3-rc.0"\n',
            '[package]\nversion = "1.2.2"\n',
            '[package]\n[other]\nversion = "1.2.3"\n',
            '[package]\nversion = "1.2.3"\nversion = "1.2.3"\n',
            '[package]\nversion = "1.2.3"\nversion = 123\n',
        ):
            with self.subTest(text=text):
                self.manifest.write_text(text)
                before = self.snapshot()
                for dry_run in (True, False):
                    with self.assertRaises(SystemExit):
                        self.set_version("1.2.4", dry_run=dry_run)
                    self.assertEqual(self.snapshot(), before)
        self.manifest.unlink()
        header = self.header.read_bytes()
        with self.assertRaisesRegex(SystemExit, "cannot read"):
            self.set_version("1.2.4")
        self.assertEqual(self.header.read_bytes(), header)
        self.assertFalse(self.manifest.exists())

    def test_header_preflight(self):
        for text in (
            '// inline constexpr std::string_view kFrameworkVersion = "1.2.3";\n',
            '/*\ninline constexpr std::string_view kFrameworkVersion = "1.2.3";\n*/\n',
            'inline constexpr std::string_view kFrameworkVersion = "bad";\n',
            'inline constexpr std::string_view kFrameworkVersion = "1.2.3";\n' * 2,
        ):
            with self.subTest(text=text):
                self.header.write_text(text)
                before = self.snapshot()
                with self.assertRaises(SystemExit):
                    self.set_version("1.2.4")
                self.assertEqual(self.snapshot(), before)

    def test_set_preserves_other_bytes(self):
        self.header.write_bytes(
            b'/*\r\ninline constexpr std::string_view kFrameworkVersion = "1.2.3";\r\n*/\r\n'
            b'inline constexpr std::string_view kOtherVersion = "1.2.3";\r\n'
            b'  inline constexpr std::string_view kFrameworkVersion  =  "1.2.3"; // 1.2.3\r\n'
        )
        self.manifest.write_bytes(
            b'# version = "1.2.3"\r\n[other]\r\nversion = "1.2.3"\r\n'
            b'[package] # mirror\r\nname = "name#1.2.3"\r\n  version = "1.2.3" # 1.2.3\r\n'
            b'[build]\nversion = "1.2.3"'
        )
        before = self.snapshot()
        preview = self.set_version("1.2.4-rc.1", dry_run=True)
        self.assertIn(qqnt_version.VERSION_HEADER, preview)
        self.assertIn("mcpp.toml", preview)
        self.assertIn("1.2.3 -> 1.2.4-rc.1", preview)
        self.assertEqual(self.snapshot(), before)
        self.set_version("1.2.4-rc.1")
        self.assertEqual(self.snapshot(), (
            before[0].replace(b'  =  "1.2.3";', b'  =  "1.2.4-rc.1";'),
            before[1].replace(b'  version = "1.2.3"', b'  version = "1.2.4-rc.1"'),
        ))

    def test_same_version_does_not_write(self):
        before = self.snapshot()
        with patch.object(Path, "write_bytes", side_effect=AssertionError("unexpected write")):
            self.set_version("1.2.3")
        self.assertEqual(self.snapshot(), before)

    def test_cli_entry_points(self):
        # Exercise direct execution against a disposable repository, not this checkout.
        scripts = self.root / "scripts"
        scripts.mkdir()
        for module in (qqnt_version, build_release, build_silk):
            shutil.copyfile(module.__file__, scripts / Path(module.__file__).name)
        self.write_versions("0.3.0")
        before = self.snapshot()
        env = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")
        env.pop("GITHUB_REF", None)

        def run(script, *args, **kwargs):
            return subprocess.run(
                [sys.executable, str(scripts / script), *args], cwd=self.root.parent,
                env=env, text=True, capture_output=True, **kwargs,
            )

        checked = run("qqnt_version.py", "check", check=True)
        self.assertEqual(checked.stdout.strip(), "0.3.0")
        preview = run("qqnt_version.py", "set", "0.4.0-rc.1", "--dry-run", check=True)
        self.assertIn("0.3.0 -> 0.4.0-rc.1", preview.stdout)
        self.assertEqual(self.snapshot(), before)
        run("qqnt_version.py", "set", "0.4.0-rc.1", check=True)
        self.assertEqual(run("qqnt_version.py", "check", check=True).stdout.strip(), "0.4.0-rc.1")
        before = self.snapshot()
        rejected = run("qqnt_version.py", "set", "0.4.0-beta.1")
        self.assertNotEqual(rejected.returncode, 0)
        self.assertIn("cannot downgrade", rejected.stderr)
        self.assertEqual(self.snapshot(), before)
        env["GITHUB_REF"] = "refs/tags/v0.4.0"
        gate = run("build_release.py", "--report", "unused", "--artifact", "linux-x64")
        self.assertNotEqual(gate.returncode, 0)
        self.assertIn("tag v0.4.0 does not match kFrameworkVersion", gate.stderr)


if __name__ == "__main__":
    unittest.main()
