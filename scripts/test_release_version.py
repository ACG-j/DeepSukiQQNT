"""Exercise the version gate without building or packaging QQNT."""

import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import build_release


class ReleaseVersionTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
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


if __name__ == "__main__":
    unittest.main()
