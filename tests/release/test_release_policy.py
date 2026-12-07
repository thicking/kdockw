from __future__ import annotations

import sys
import unittest
from contextlib import redirect_stderr
from io import StringIO
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import release  # noqa: E402
from release_common import ReleaseError  # noqa: E402


class GitHubOnlyReleasePolicyTest(unittest.TestCase):
    def test_github_is_the_only_active_publication_channel(self) -> None:
        self.assertEqual(release.CHANNELS, ("github",))
        self.assertEqual(set(release.INACTIVE_ADAPTERS), {"obs", "copr", "ppa"})

    def test_all_means_github_only_for_publish_and_status(self) -> None:
        parser = release._parser()
        for command in ("publish", "status"):
            args = [command, "--context", "unused", "--channel", "all"]
            self.assertEqual(parser.parse_args(args).channel, "all")

    def test_inactive_channels_are_rejected_by_cli_and_publish_guard(self) -> None:
        parser = release._parser()
        with redirect_stderr(StringIO()), self.assertRaises(SystemExit):
            parser.parse_args(["publish", "--context", "unused", "--channel", "aur"])
        with self.assertRaises(ReleaseError):
            release.publish(None, ["copr"], Path("."), release.PINNED_SIGNERS, execute=False)

    def test_policy_docs_keep_package_matrix_and_release_channel_distinct(self) -> None:
        runbook = (ROOT / "docs/releasing/release-process.md").read_text(encoding="utf-8")
        policy = (ROOT / "docs/releasing/distribution-support-policy.md").read_text(encoding="utf-8")
        self.assertIn("only publication channel", runbook)
        self.assertIn("Distro E2E", runbook)
        self.assertIn("AUR, OBS, COPR, and Launchpad/PPA", runbook)
        matrix = (ROOT / "tests/distro/targets.tsv").read_text(encoding="utf-8")
        self.assertIn("fedora-44", matrix)
        gate_text = (ROOT / "tests/distro/release-targets.txt").read_text(encoding="utf-8")
        gates = [
            line for line in gate_text.splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        ]
        self.assertEqual(gates, ["debian-13", "ubuntu-26.04", "fedora-45"])
        self.assertIn("v0.3.2", policy)
        self.assertIn("release-targets.txt", runbook)
        self.assertIn("Arch Linux is not a supported package target", runbook)
        ci = (ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8")
        self.assertIn("scripts/check_distro_releases.py", ci)
        self.assertIn("GitHub Release", runbook)

    def test_panel_inherit_ksvg_runtime_dependencies_are_preserved(self) -> None:
        """The QML import is runtime-only, so package metadata must carry it."""
        spec = (ROOT / "packaging/obs/kdockw.spec").read_text(encoding="utf-8")
        self.assertIn("Requires:       ksvg-imports", spec)
        self.assertIn("Requires:       kf6-ksvg", spec)
        control = (ROOT / "packaging/obs/debian.control").read_text(encoding="utf-8")
        self.assertIn("qml6-module-org-kde-ksvg", control)


if __name__ == "__main__":
    unittest.main()
