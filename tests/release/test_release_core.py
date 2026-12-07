# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors
"""Safety boundaries of the portable release tooling.

Runs offline with the standard library:

    python3 -m unittest discover -s tests/release -v
"""

from __future__ import annotations

import gzip
import hashlib
import io
import json
import os
import signal
import subprocess
import sys
import tarfile
import tempfile
import time
import unittest
import urllib.request
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))

import release  # noqa: E402
import release_github  # noqa: E402
from release_common import (  # noqa: E402
    BANNER_URL,
    CommandError,
    ReleaseError,
    archive_manifest,
    check_source_versions,
    command,
    debian_upstream_version,
    extract_archive,
    gzip_deterministic,
    is_prerelease_version,
    load_context,
    parse_tag,
    parse_version,
    release_notes,
    result,
    rpm_release,
    rpm_version,
    run_process,
    sha256_bytes,
    version_sort_key,
)

COMMIT = "a964a908ecb8904c079a8148403bebaaa427a821"
PINNED = "90798370719E91DDE1D5028AAA660B7C5AB258E7"


def source_files(
    version: str = "1.2.3", revision: str = "1", **overrides: str
) -> dict[str, str]:
    parsed = parse_version(version)
    release_type = ' type="development"' if parsed.is_prerelease else ""
    files = {
        "CMakeLists.txt": f'set(KDOCKW_VERSION "{version}")\nproject(kdockw VERSION {parsed.core} LANGUAGES C CXX)\n',
        "CHANGELOG.md": f"# Changelog\n\n## [Unreleased]\n\n## [{version}] - 2026-10-05\n\n### Fixed\n\n- Something\n\n## [0.1.0] - 2026-01-01\n",
        "src/com.thicking.kdockw.metainfo.xml": (
            '<?xml version="1.0"?>\n<component><releases>'
            f'<release version="{version}" date="2026-10-05"{release_type}/>'
            '<release version="0.1.0"/>'
            "</releases></component>\n"
        ),
        "src/po/ru/kdockw.po": (
            'msgid ""\nmsgstr ""\n'
            f'"Project-Id-Version: KDockW {version}\\n"\n'
        ),
        "packaging/obs/kdockw.spec": (
            "Name: kdockw\n"
            f"Version:        {rpm_version(version)}\n"
            f"Release:        {rpm_release(version)}%{{?dist}}\n"
            f"%global upstream_version {version}\n"
            "Source0:        https://github.com/thicking/%{name}/archive/refs/tags/"
            "kdockw-v%{upstream_version}.tar.gz\n"
        ),
        "packaging/obs/kdockw.dsc": (
            f"Format: 1.0\nSource: kdockw\nVersion: {debian_upstream_version(version)}-{revision}\n"
            f"DEBTRANSFORM-TAR: kdockw-{version}.tar.gz\n"
        ),
        "packaging/obs/debian.changelog": f"kdockw ({debian_upstream_version(version)}-{revision}) unstable; urgency=medium\n\n  * x\n",
        "tests/distro/targets.tsv": "# comment\nfedora-42\tfedora\tfedora:42\tsha256:x\tFedora_42\t*.rpm\n",
    }
    files.update(overrides)
    return files


def make_archive(
    files: dict[str, str],
    version: str = "1.2.3",
    commit: str | None = COMMIT,
    links: dict[str, str] | None = None,
    raw_names: list[str] | None = None,
) -> bytes:
    raw = io.BytesIO()
    headers = {"comment": commit} if commit else {}
    root = f"kdockw-{version}"
    with tarfile.open(
        fileobj=raw, mode="w", format=tarfile.PAX_FORMAT, pax_headers=headers
    ) as tar:
        top = tarfile.TarInfo(root + "/")
        top.type = tarfile.DIRTYPE
        top.mode = 0o755
        tar.addfile(top)
        for name, text in sorted(files.items()):
            data = text.encode()
            info = tarfile.TarInfo(f"{root}/{name}")
            info.size = len(data)
            info.mode = 0o644
            tar.addfile(info, io.BytesIO(data))
        for name, target in (links or {}).items():
            info = tarfile.TarInfo(f"{root}/{name}")
            info.type = tarfile.SYMTYPE
            info.linkname = target
            tar.addfile(info)
        for name in raw_names or []:
            info = tarfile.TarInfo(name)
            info.size = 0
            tar.addfile(info, io.BytesIO(b""))
    return gzip_deterministic(raw.getvalue())


class TempDirTest(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name).resolve()

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def fresh(self) -> Path:
        return Path(tempfile.mkdtemp(dir=self.tmp)).resolve()


class VersionTests(TempDirTest):
    def tree(self, **overrides: str) -> Path:
        source = self.fresh() / "kdockw-1.2.3"
        for name, text in source_files(**overrides).items():
            path = source / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
        return source

    def test_tag_format(self) -> None:
        self.assertEqual(parse_tag("v0.10.0"), "0.10.0")
        self.assertEqual(parse_tag("kdockw-v0.10.0"), "0.10.0")
        self.assertEqual(parse_tag("kdockw-v0.3.0"), "0.3.0")
        self.assertEqual(parse_tag("kdockw-v0.8.0-beta.1"), "0.8.0-beta.1")
        self.assertEqual(parse_tag("kdockw-v0.8.0-beta.10"), "0.8.0-beta.10")
        self.assertEqual(parse_tag("kdockw-v0.8.0-rc.1"), "0.8.0-rc.1")
        self.assertEqual(parse_tag("v0.8.1-beta.1"), "0.8.1-beta.1")
        for bad in (
            "0.10.0",
            "v0.10",
            "v01.2.3",
            "v1.2.3-rc1",
            "v1.2.3-alpha.1",
            "v1.2.3-beta.0.1",
            "v1.2.3-beta.01",
            "v1.2.3+build",
            "v1.2.3/../x",
            "kdockw-0.10.0",
            "kdockw-v01.2.3",
            "other-v1.2.3",
        ):
            with self.assertRaises(ReleaseError, msg=bad):
                parse_tag(bad)

    def test_prerelease_mapping_and_order(self) -> None:
        expected = {
            "0.8.0-beta.1": ("0.8.0", "0.8.0~beta.1", "0.1.beta.1", True),
            "0.8.0-beta.10": ("0.8.0", "0.8.0~beta.10", "0.1.beta.10", True),
            "0.8.0-rc.1": ("0.8.0", "0.8.0~rc.1", "0.1.rc.1", True),
            "0.8.0": ("0.8.0", "0.8.0", "1", False),
        }
        for version, (core, debian, release, prerelease) in expected.items():
            with self.subTest(version=version):
                parsed = parse_version(version)
                self.assertEqual(parsed.core, core)
                self.assertEqual(parsed.debian_upstream, debian)
                self.assertEqual(parsed.rpm_release, release)
                self.assertEqual(parsed.is_prerelease, prerelease)
                self.assertTrue(is_prerelease_version(version) == prerelease)
                self.assertEqual(rpm_version(version), core)
                self.assertEqual(rpm_release(version), release)

        order = [
            "0.8.0-beta.1",
            "0.8.0-beta.2",
            "0.8.0-beta.10",
            "0.8.0-rc.1",
            "0.8.0",
            "0.8.1-beta.1",
        ]
        self.assertEqual(
            sorted(order, key=version_sort_key),
            order,
        )
        self.assertEqual(
            sorted(reversed(order), key=version_sort_key),
            order,
        )

    def test_prerelease_source_metadata(self) -> None:
        source = self.tree(version="0.8.0-beta.1")
        self.assertEqual(check_source_versions(source, "0.8.0-beta.1"), "1")
        source = self.tree(version="0.8.0-rc.1")
        self.assertEqual(check_source_versions(source, "0.8.0-rc.1"), "1")

    def test_prerelease_source_rejects_stable_package_forms(self) -> None:
        source = self.tree(
            version="0.8.0-beta.1",
            **{
                "packaging/obs/kdockw.spec": (
                    "Name: kdockw\nVersion:        0.8.0-beta.1\n"
                    "Release:        1%{?dist}\n"
                    "%global upstream_version 0.8.0-beta.1\n"
                ),
            },
        )
        with self.assertRaises(ReleaseError) as caught:
            check_source_versions(source, "0.8.0-beta.1")
        self.assertIn("mismatch", str(caught.exception))

    def test_agreeing_source_returns_revision(self) -> None:
        self.assertEqual(check_source_versions(self.tree(), "1.2.3"), "1")

    def test_arch_package_metadata_is_not_part_of_release_version_checks(self) -> None:
        source = self.tree()
        self.assertEqual(check_source_versions(source, "1.2.3"), "1")

    def test_each_disagreeing_field_is_rejected(self) -> None:
        cases = {
            "CMakeLists.txt": 'set(KDOCKW_VERSION "1.2.2")\nproject(kdockw VERSION 1.2.3 LANGUAGES C CXX)\n',
            "CHANGELOG.md": "# Changelog\n\n## [Unreleased]\n",
            "src/com.thicking.kdockw.metainfo.xml": '<component><releases><release version="1.2.2"/></releases></component>',
            "packaging/obs/kdockw.spec": "Version: 1.2.2\n",
            "packaging/obs/kdockw.dsc": "Version: 1.2.3-1\nDEBTRANSFORM-TAR: kdockw-1.2.2.tar.gz\n",
            "packaging/obs/debian.changelog": "kdockw (1.2.3-2) unstable; urgency=medium\n",
        }
        for name, text in cases.items():
            with self.subTest(name=name):
                source = self.tree(**{name: text})
                with self.assertRaises(ReleaseError) as caught:
                    check_source_versions(source, "1.2.3")
                self.assertIn("mismatch", str(caught.exception))


class ArchiveSafetyTests(TempDirTest):
    def assert_rejected(self, data: bytes) -> None:
        with self.assertRaises(ReleaseError):
            archive_manifest(data, "1.2.3")
        with self.assertRaises(ReleaseError):
            extract_archive(data, "1.2.3", self.tmp)
        self.assertEqual(list(self.tmp.iterdir()), [])

    def test_path_traversal_and_foreign_roots(self) -> None:
        for name in (
            "kdockw-1.2.3/../evil",
            "/etc/evil",
            "other-1.2.3/file",
            "kdockw-1.2.3/./x",
        ):
            with self.subTest(name=name):
                self.assert_rejected(make_archive(source_files(), raw_names=[name]))

    def test_unsafe_symlinks(self) -> None:
        cases = [
            {"escape": "../../etc/passwd"},
            {"absolute": "/etc/passwd"},
            {"dot": ".", "chain": "dot/../outside"},
        ]
        for links in cases:
            with self.subTest(links=links):
                self.assert_rejected(make_archive(source_files(), links=links))

    def test_member_below_symlink(self) -> None:
        files = source_files()
        files["dir/payload"] = "x"
        self.assert_rejected(make_archive(files, links={"dir": "packaging"}))

    def test_internal_relative_symlink_is_kept(self) -> None:
        files = source_files()
        files["LICENSES/GPL.txt"] = "license"
        data = make_archive(files, links={"LICENSE": "LICENSES/GPL.txt"})
        comment, manifest = archive_manifest(data, "1.2.3")
        self.assertEqual(comment, COMMIT)
        self.assertEqual(manifest["LICENSE"], ("link", "LICENSES/GPL.txt", False))
        source = extract_archive(data, "1.2.3", self.tmp)
        self.assertEqual((source / "LICENSE").read_text(), "license")


class ContextFixture(TempDirTest):
    def write_context(
        self,
        files: dict[str, str] | None = None,
        *,
        source_version: str = "1.2.3",
        release_tag: str | None = None,
        **changes: object,
    ) -> Path:
        """A context produced like ``prepare`` does, in its own work_dir."""
        files = source_files(source_version) if files is None else files
        release_tag = release_tag or f"v{source_version}"
        work = self.fresh()
        data = make_archive(files, version=source_version)
        archive = work / f"kdockw-{source_version}.tar.gz"
        archive.write_bytes(data)
        source = extract_archive(data, source_version, work)
        banner = BANNER_URL
        notes = work / "notes.md"
        notes.write_text(
            release_notes(files["CHANGELOG.md"], source_version, banner), encoding="utf-8"
        )
        context = {
            "schema_version": 1,
            "repository": "thicking/kdockw",
            "tag": release_tag,
            "version": source_version,
            "commit": COMMIT,
            "source_dir": str(source),
            "archive": str(archive),
            "sha256": sha256_bytes(data),
            "source_url": f"https://github.com/thicking/kdockw/releases/download/{release_tag}/kdockw-{source_version}.tar.gz",
            "work_dir": str(work),
            "notes_path": str(notes),
            "debian_revision": "1",
        }
        context.update(changes)
        path = work / "context.json"
        path.write_text(json.dumps(context))
        return path


class ContextTests(ContextFixture):
    def assert_invalid(self, path: Path, fragment: str) -> None:
        with self.assertRaises(ReleaseError) as caught:
            load_context(path)
        self.assertIn(fragment, str(caught.exception))

    def test_valid_context_loads(self) -> None:
        context = load_context(self.write_context())
        self.assertEqual(
            (context.tag, context.version, context.debian_revision),
            ("v1.2.3", "1.2.3", "1"),
        )

    def test_notes_are_bound_to_the_tagged_changelog(self) -> None:
        path = self.write_context()
        notes = path.parent / "notes.md"
        notes.write_text(
            notes.read_text(encoding="utf-8") + "\nUnreviewed text\n", encoding="utf-8"
        )
        self.assert_invalid(path, "notes_path does not match")

    def test_banner_line_follows_the_tagged_tree(self) -> None:
        files = source_files()
        context = load_context(self.write_context())
        self.assertTrue(
            context.notes_path.read_text(encoding="utf-8").startswith(
                f"![KDockW v1.2.3 release banner — lightweight KDE Plasma 6 dock for Wayland]({BANNER_URL})"
            )
        )

        path = self.write_context()
        (path.parent / "notes.md").write_text(
            release_notes(source_files()["CHANGELOG.md"], "1.2.3", None), encoding="utf-8"
        )
        self.assert_invalid(path, "notes_path does not match")

    def test_tampered_archive_bytes(self) -> None:
        path = self.write_context()
        archive = path.parent / "kdockw-1.2.3.tar.gz"
        archive.write_bytes(archive.read_bytes() + b"\0")
        self.assert_invalid(path, "does not match context sha256")

    def test_tampered_source_tree(self) -> None:
        path = self.write_context()
        (path.parent / "kdockw-1.2.3" / "CMakeLists.txt").write_text("changed\n")
        self.assert_invalid(path, "source_dir differs")

    def test_extra_file_in_source_tree(self) -> None:
        path = self.write_context()
        (path.parent / "kdockw-1.2.3" / "injected").write_text("x")
        self.assert_invalid(path, "unexpected injected")

    def test_symlink_injected_into_source_tree(self) -> None:
        path = self.write_context()
        os.symlink("/etc/passwd", path.parent / "kdockw-1.2.3" / "leak")
        self.assert_invalid(path, "symlink")

    def test_mismatched_identity(self) -> None:
        cases = [
            ({"commit": "b" * 40}, "not generated from the context commit"),
            ({"tag": "v1.2.4"}, "does not match tag"),
            ({"version": "1.2.4", "tag": "v1.2.4"}, "source_url"),
            ({"debian_revision": "2"}, "debian_revision"),
            ({"source_url": "https://example.com/kdockw-1.2.3.tar.gz"}, "source_url"),
            ({"repository": "../kdockw"}, "owner/name"),
            ({"schema_version": 2}, "schema_version"),
        ]
        for changes, fragment in cases:
            with self.subTest(changes=changes):
                self.assert_invalid(self.write_context(**changes), fragment)

    def test_paths_outside_work_dir_or_symlinked(self) -> None:
        outside = self.fresh()
        (outside / "notes.md").write_text("x")
        self.assert_invalid(
            self.write_context(notes_path=str(outside / "notes.md")), "outside work_dir"
        )

        path = self.write_context()
        linked = path.parent / "notes-link.md"
        os.symlink(path.parent / "notes.md", linked)
        context = json.loads(path.read_text())
        context["notes_path"] = str(linked)
        path.write_text(json.dumps(context))
        self.assert_invalid(path, "symlink")

        path = self.write_context()
        context = json.loads(path.read_text())
        context["archive"] = str(path.parent / "sub" / ".." / "kdockw-1.2.3.tar.gz")
        path.write_text(json.dumps(context))
        self.assert_invalid(path, "canonical")

    def test_unknown_or_missing_fields(self) -> None:
        self.assert_invalid(self.write_context(token="x"), "fields mismatch")


class GateTests(unittest.TestCase):
    EXPECTED = ["fedora-42", "debian-13"]

    def run_(
        self,
        rid: int,
        *,
        targets=None,
        conclusion="success",
        status="completed",
        event="push",
        sha=COMMIT,
    ):
        names = self.EXPECTED if targets is None else targets
        jobs = [
            {"name": "Resolve targets", "status": "completed", "conclusion": "success"}
        ]
        jobs += [
            {
                "name": f"Distro E2E ({t})",
                "status": status,
                "conclusion": conclusion if status == "completed" else None,
            }
            for t in names
        ]
        return {
            "id": rid,
            "head_sha": sha,
            "event": event,
            "status": status,
            "conclusion": conclusion if status == "completed" else None,
            "html_url": f"https://example/{rid}",
            "jobs": jobs,
        }

    def test_targets_follow_the_tagged_file(self) -> None:
        tsv = (
            "# header\n\n"
            "a\tsuse\timg\tsha256:1\tA\t*.rpm\n"
            "  # indented comment\n"
            "short\tline\n"
            "b\tdebian\timg\tpending\tB\t*.deb\n"
        )
        self.assertEqual(release.expected_targets(tsv), ["a", "b"])
        self.assertEqual(release.expected_targets(tsv, "b\na\n"), ["b", "a"])
        with self.assertRaises(ReleaseError):
            release.expected_targets(tsv, "arch\n")
        with self.assertRaises(ReleaseError):
            release.expected_targets(tsv, "b\nb\n")
        with self.assertRaises(ReleaseError):
            release.expected_targets(tsv, "# empty\n")
        with self.assertRaises(ReleaseError):
            release.expected_targets("a\tx\ty\tz\na\tx\ty\tz\n")
        with self.assertRaises(ReleaseError):
            release.expected_targets("# nothing\n")

    def test_repository_target_file_has_targets(self) -> None:
        tsv = (ROOT / "tests/distro/targets.tsv").read_text()
        rows = [
            line
            for line in tsv.splitlines()
            if line and not line.lstrip().startswith("#")
        ]
        self.assertEqual(
            release.expected_targets(tsv), [r.split("\t")[0] for r in rows]
        )

    def test_repository_release_gate_is_small_and_uses_current_representatives(self) -> None:
        tsv = (ROOT / "tests/distro/targets.tsv").read_text()
        gates = (ROOT / "tests/distro/release-targets.txt").read_text()
        expected = ["debian-13", "ubuntu-26.04", "fedora-45"]
        self.assertEqual(release.expected_targets(tsv, gates), expected)
        self.assertFalse(any(target.startswith("opensuse-") for target in expected))

    def test_full_green_run_is_ready(self) -> None:
        decision = release.classify_runs([self.run_(7)], self.EXPECTED, COMMIT)
        self.assertEqual((decision["status"], decision["run_id"]), ("ready", 7))

    def test_partial_matrix_never_qualifies(self) -> None:
        partial = self.run_(8, targets=["fedora-42"], event="workflow_dispatch")
        decision = release.classify_runs([partial], self.EXPECTED, COMMIT)
        self.assertEqual(decision["status"], "failed")
        self.assertIn("partial matrix", " ".join(decision["runs"][0]["problems"]))

    def test_partial_without_dispatch_allows_one_dispatch(self) -> None:
        decision = release.classify_runs(
            [self.run_(8, targets=["debian-13"])], self.EXPECTED, COMMIT
        )
        self.assertEqual(decision["status"], "needs_dispatch")

    def test_wrong_sha_extra_target_and_failed_job(self) -> None:
        runs = [
            self.run_(1, sha="c" * 40),
            self.run_(2, targets=[*self.EXPECTED, "rogue"]),
            self.run_(3, conclusion="failure", event="workflow_dispatch"),
        ]
        decision = release.classify_runs(runs, self.EXPECTED, COMMIT)
        self.assertEqual(decision["status"], "failed")
        self.assertEqual({r["run_id"] for r in decision["runs"]}, {2, 3})

    def test_cancelled_or_skipped_target_fails(self) -> None:
        run = self.run_(4, event="workflow_dispatch")
        run["jobs"][1]["conclusion"] = "skipped"
        self.assertEqual(
            release.classify_runs([run], self.EXPECTED, COMMIT)["status"], "failed"
        )

    def test_in_progress_full_run_is_pending(self) -> None:
        run = self.run_(5, status="in_progress")
        self.assertEqual(
            release.classify_runs([run], self.EXPECTED, COMMIT)["status"], "pending"
        )
        partial = self.run_(
            6, status="in_progress", targets=["debian-13"], event="workflow_dispatch"
        )
        self.assertEqual(
            release.classify_runs([partial], self.EXPECTED, COMMIT)["status"], "failed"
        )

    def test_no_runs_needs_dispatch(self) -> None:
        self.assertEqual(
            release.classify_runs([], self.EXPECTED, COMMIT)["status"], "needs_dispatch"
        )


class TrustAndResultTests(unittest.TestCase):
    def status(self, *keywords: str, fpr: str = PINNED, primary: str = PINNED) -> str:
        lines = [f"[GNUPG:] {k} 1234 Byeonghoon Yoo" for k in keywords]
        lines.append(f"[GNUPG:] VALIDSIG {fpr} 2026-10-04 0 0 4 0 1 10 00 {primary}")
        return "\n".join(lines)

    def test_pinned_signature_accepted_including_subkey(self) -> None:
        self.assertEqual(
            release.parse_gpg_status(self.status("GOODSIG"), (PINNED,)), PINNED
        )
        sub = "1" * 40
        self.assertEqual(
            release.parse_gpg_status(self.status("GOODSIG", fpr=sub), (PINNED,)), PINNED
        )

    def test_unpinned_bad_or_missing_signature_rejected(self) -> None:
        other = "2" * 40
        for text in (
            self.status("GOODSIG", fpr=other, primary=other),
            self.status("BADSIG"),
            self.status("EXPKEYSIG"),
            "[GNUPG:] ERRSIG x\n[GNUPG:] NO_PUBKEY x",
            "",
        ):
            with self.subTest(text=text):
                with self.assertRaises(ReleaseError):
                    release.parse_gpg_status(text, (PINNED,))

    def test_signer_fingerprints_validated(self) -> None:
        self.assertEqual(release.normalize_signers(None), (PINNED,))
        with self.assertRaises(ReleaseError):
            release.normalize_signers(["DEADBEEF"])

    def test_result_vocabulary_and_secret_fields(self) -> None:
        self.assertEqual(result("github", "published", "ok")["status"], "published")
        with self.assertRaises(ReleaseError):
            result("github", "done", "x")
        with self.assertRaises(ReleaseError):
            result("github", "planned", "x", api_token="x")
        self.assertNotIn(
            "ghp_", result("x", "failed", "token ghp_" + "a" * 36)["detail"]
        )

    def test_assets_are_never_overwritten(self) -> None:
        sha = "a" * 64
        self.assertEqual(release_github.classify_asset(sha, None, None), "missing")
        self.assertEqual(
            release_github.classify_asset(sha, {"state": "uploaded"}, sha), "match"
        )
        self.assertEqual(
            release_github.classify_asset(sha, {"state": "uploaded"}, "b" * 64),
            "mismatch",
        )
        self.assertEqual(
            release_github.classify_asset(sha, {"state": "starter"}, None), "incomplete"
        )

    def test_notes_come_from_the_changelog_section(self) -> None:
        notes = release_notes(
            source_files()["CHANGELOG.md"], "1.2.3", "https://b/banner.png"
        )
        self.assertTrue(notes.startswith("![KDockW v1.2.3 release banner"))
        self.assertIn("- Something", notes)
        self.assertNotIn("0.1.0", notes)
        with self.assertRaises(ReleaseError):
            release_notes("## [1.2.3] - 2026-10-05\n\n## [1.2.2]\n", "1.2.3", None)


GRANDCHILD = """
import json, os, subprocess, sys, time
child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"])
tmp = sys.argv[1] + ".tmp"
with open(tmp, "w") as handle:
    json.dump([os.getpid(), child.pid], handle)
os.replace(tmp, sys.argv[1])
time.sleep(60)
"""

EARLY_EXIT = """
import json, os, subprocess, sys
child = subprocess.Popen([sys.executable, "-c", "import time; time.sleep(60)"])
tmp = sys.argv[1] + ".tmp"
with open(tmp, "w") as handle:
    json.dump([child.pid], handle)
os.replace(tmp, sys.argv[1])
"""


class ProcessGroupTests(TempDirTest):
    """Real subprocess trees: no descendant may outlive a timeout or a stop."""

    def pids(self, path: Path) -> list[int]:
        deadline = time.monotonic() + 15
        while not path.exists():
            if time.monotonic() > deadline:
                self.fail("process tree never started")
            time.sleep(0.05)
        return json.loads(path.read_text())

    def assert_gone(self, pid: int) -> None:
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            try:
                os.kill(pid, 0)
            except ProcessLookupError:
                return
            time.sleep(0.05)
        os.kill(pid, signal.SIGKILL)
        self.fail(f"descendant {pid} survived")

    def test_command_timeout_kills_descendants(self) -> None:
        pidfile = self.tmp / "tree.json"
        with self.assertRaises(ReleaseError) as caught:
            command([sys.executable, "-c", GRANDCHILD, str(pidfile)], timeout=3)
        self.assertIn("timed out after 3s", str(caught.exception))
        for pid in self.pids(pidfile):
            self.assert_gone(pid)

    def test_leader_exit_with_pipe_holding_descendant(self) -> None:
        """The leader exits at once; its child keeps the pipes open."""
        pidfile = self.tmp / "tree.json"
        with self.assertRaises(ReleaseError) as caught:
            command([sys.executable, "-c", EARLY_EXIT, str(pidfile)], timeout=3)
        self.assertIn("timed out after 3s", str(caught.exception))
        for pid in self.pids(pidfile):
            self.assert_gone(pid)

    def test_command_failure_keeps_redacted_diagnostics(self) -> None:
        with self.assertRaises(CommandError) as caught:
            command(
                [sys.executable, "-c", "import sys; sys.exit('token ghp_' + 'a' * 36)"]
            )
        self.assertEqual(caught.exception.returncode, 1)
        self.assertNotIn("ghp_", str(caught.exception))

    def test_sigterm_cascades_into_nested_sessions(self) -> None:
        """SIGTERM to a release.py-like parent stops the child's own session."""
        pidfile = self.tmp / "tree.json"
        parent = (
            f"import sys; sys.path.insert(0, {str(ROOT / 'scripts')!r})\n"
            "from release_common import run_process\n"
            f"run_process([sys.executable, '-c', {GRANDCHILD!r}, {str(pidfile)!r}], timeout=60)\n"
        )
        proc = subprocess.Popen([sys.executable, "-c", parent], start_new_session=True)
        try:
            tree = self.pids(pidfile)
            proc.send_signal(signal.SIGTERM)
            self.assertEqual(proc.wait(timeout=15), 128 + signal.SIGTERM)
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()
        for pid in tree:
            self.assert_gone(pid)


class GitArchiveTests(TempDirTest):
    """``release._git_archive`` returns the raw tar bytes of a real commit."""

    GIT_ENV = {
        "GIT_CONFIG_GLOBAL": os.devnull,
        "GIT_CONFIG_NOSYSTEM": "1",
        "GIT_AUTHOR_NAME": "Release Test",
        "GIT_AUTHOR_EMAIL": "test@example.com",
        "GIT_COMMITTER_NAME": "Release Test",
        "GIT_COMMITTER_EMAIL": "test@example.com",
    }

    def test_git_archive_returns_tar_bytes(self) -> None:
        repo = self.tmp / "repo"
        repo.mkdir()
        release.git(repo, "init", "-b", "main")
        (repo / "README.md").write_text("hello\n")
        release.git(repo, "add", "README.md")
        command(
            ["git", "-C", str(repo), "commit", "-m", "init"],
            env=self.GIT_ENV,
        )
        commit = release.git(repo, "rev-parse", "HEAD")
        data = release._git_archive(repo, commit, "1.2.3")
        self.assertIsInstance(data, bytes)
        with tarfile.open(fileobj=io.BytesIO(data), mode="r:") as tar:
            self.assertIn("kdockw-1.2.3/README.md", tar.getnames())

    def test_git_archive_rejects_bad_commit(self) -> None:
        repo = self.tmp / "repo"
        repo.mkdir()
        release.git(repo, "init", "-b", "main")
        with self.assertRaises(ReleaseError) as caught:
            release._git_archive(repo, "0" * 40, "1.2.3")
        self.assertIn("git archive failed", str(caught.exception))

    def test_run_process_binary_keeps_raw_bytes(self) -> None:
        """binary=True must not UTF-8-decode stdout; the default still does."""
        script = "import sys; sys.stdout.buffer.write(b'\\xff\\xfe\\x80')"
        proc = run_process([sys.executable, "-c", script], binary=True)
        self.assertEqual(proc.stdout, b"\xff\xfe\x80")
        text = run_process([sys.executable, "-c", script])
        self.assertNotEqual(text.stdout, b"\xff\xfe\x80")
        self.assertIsInstance(text.stdout, str)


class GateDispatchTests(ContextFixture):
    def gate(self, context, dispatch) -> dict:
        decision = {
            "status": "needs_dispatch",
            "runs": [],
            "expected_targets": ["fedora-42", "debian-13"],
        }
        checks = [{"check": "tag", "ok": True, "detail": "ok"}]
        with (
            mock.patch.object(release, "evaluate_gate", return_value=decision),
            mock.patch.object(release, "trust_checks", return_value=checks),
            mock.patch.object(release, "command", side_effect=dispatch),
        ):
            return release.gate(context, self.tmp, (PINNED,), execute=True)

    def test_failed_dispatch_rolls_back_the_marker(self) -> None:
        context = load_context(self.write_context())
        marker = context.work_dir / release.DISPATCH_MARKER

        def fail(argv, **_):
            raise CommandError(
                "gh workflow failed (exit 1): HTTP 502", returncode=1, stderr="HTTP 502"
            )

        out = self.gate(context, fail)
        self.assertEqual(out["status"], "failed")
        self.assertIn("HTTP 502", out["detail"])
        self.assertFalse(os.path.lexists(marker))

        out = self.gate(context, lambda argv, **_: "")
        self.assertEqual(out["status"], "pending")
        self.assertEqual(json.loads(marker.read_text())["commit"], COMMIT)

    def test_dispatch_binds_run_to_exact_candidate_sha(self) -> None:
        context = load_context(self.write_context())
        captured: list[list[str]] = []
        out = self.gate(context, lambda argv, **_: captured.append(argv) or "")
        self.assertEqual(out["status"], "pending")
        argv = captured[0]
        self.assertIn("--ref", argv)
        self.assertEqual(argv[argv.index("--ref") + 1], context.tag)
        self.assertIn(f"expected_sha={context.commit}", argv)
        self.assertIn("targets=all", argv)


    def test_prerelease_tag_is_dispatched_as_the_workflow_ref(self) -> None:
        version = "1.2.3-beta.1"
        tag = "kdockw-v1.2.3-beta.1"
        context = load_context(
            self.write_context(source_files(version), source_version=version, release_tag=tag)
        )
        captured: list[list[str]] = []
        out = self.gate(context, lambda argv, **_: captured.append(argv) or "")
        self.assertEqual(out["status"], "pending")
        argv = captured[0]
        self.assertEqual(argv[argv.index("--ref") + 1], tag)
        self.assertIn(f"expected_sha={COMMIT}", argv)


class ReleaseCliDefaultsTest(unittest.TestCase):
    def test_default_repository_is_the_kdockw_fork(self) -> None:
        self.assertEqual(release.DEFAULT_REPOSITORY, "thicking/kdockw")

    def test_versions_command_reports_package_mappings_without_writes(self) -> None:
        args = release._parser().parse_args(
            [
                "versions",
                "--tag",
                "kdockw-v0.8.0-beta.10",
                "--tag",
                "kdockw-v0.8.0-rc.1",
                "--tag",
                "kdockw-v0.8.0",
            ]
        )
        out, code = release.run(args)
        self.assertEqual(code, 0)
        self.assertEqual(
            [
                (
                    item["version"],
                    item["debian_upstream"],
                    item["rpm_version"],
                    item["rpm_release"],
                    item["github_prerelease"],
                    item["github_make_latest"],
                )
                for item in out["versions"]
            ],
            [
                ("0.8.0-beta.10", "0.8.0~beta.10", "0.8.0", "0.1.beta.10", True, False),
                ("0.8.0-rc.1", "0.8.0~rc.1", "0.8.0", "0.1.rc.1", True, False),
                ("0.8.0", "0.8.0", "0.8.0", "1", False, True),
            ],
        )

    def test_versions_command_rejects_an_invalid_tag(self) -> None:
        args = release._parser().parse_args(
            ["versions", "--tag", "kdockw-v0.8.0-alpha.1"]
        )
        out, code = release.run(args)
        self.assertEqual(code, 2)
        self.assertEqual(out["versions"], [])
        self.assertIn("not a", out["error"])


def recompress(raw_tar: bytes, mtime: int) -> bytes:
    """The same tar stream with other gzip framing, like GitHub's autoarchive."""
    out = io.BytesIO()
    with gzip.GzipFile(
        filename="", mode="wb", fileobj=out, compresslevel=6, mtime=mtime
    ) as gz:
        gz.write(raw_tar)
    return out.getvalue()


class PrepareArchiveSourceTests(TempDirTest):
    """Which source bytes ``prepare`` records for a real annotated tag."""

    URL = "https://github.com/thicking/kdockw/releases/download/v1.2.3/kdockw-1.2.3.tar.gz"

    def setUp(self) -> None:
        super().setUp()
        env = GitArchiveTests.GIT_ENV
        self.repo = self.tmp / "repo"
        self.repo.mkdir()
        release.git(self.repo, "init", "-q", "-b", "main")
        for name, text in source_files().items():
            path = self.repo / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
        release.git(self.repo, "add", "-A")
        command(["git", "-C", str(self.repo), "commit", "-q", "-m", "x"], env=env)
        command(
            ["git", "-C", str(self.repo), "tag", "-a", "v1.2.3", "-m", "v1.2.3"],
            env=env,
        )
        self.commit = release.git(self.repo, "rev-parse", "HEAD")
        raw = release._git_archive(self.repo, self.commit, "1.2.3")
        self.generated = gzip_deterministic(raw)
        self.legacy = recompress(raw, mtime=1)
        self.uploaded = recompress(raw, mtime=2)
        self.assertEqual(len({self.generated, self.legacy, self.uploaded}), 3)

    def prepare(self, releases: list[dict], *, asset=None, autoarchive=None):
        output = self.fresh()
        asset_dl = mock.Mock(return_value=asset)
        tag_dl = mock.Mock(return_value=autoarchive)
        with (
            mock.patch.object(release, "verify_signature", return_value=PINNED),
            mock.patch.object(release_github, "find_releases", return_value=releases),
            mock.patch.object(release_github, "download_asset", asset_dl),
            mock.patch.object(release_github, "download_tag_archive", tag_dl),
        ):
            out = release.prepare(
                "v1.2.3", output, self.repo, "thicking/kdockw", (PINNED,)
            )
        return out, asset_dl, tag_dl

    def assert_recorded(self, out: dict, data: bytes, origin: str) -> None:
        self.assertEqual(out["archive_origin"], origin)
        self.assertEqual(out["sha256"], sha256_bytes(data))
        self.assertEqual(Path(out["archive"]).read_bytes(), data)
        context = load_context(Path(out["context"]))
        self.assertEqual(context.sha256, sha256_bytes(data))
        self.assertEqual(context.commit, self.commit)
        self.assertEqual(context.source_url, self.URL)

    def test_published_release_without_asset_reuses_its_autoarchive_bytes(
        self,
    ) -> None:
        published = {"draft": False, "assets": [{"name": "unrelated.txt"}]}
        out, asset_dl, tag_dl = self.prepare([published], autoarchive=self.legacy)
        self.assert_recorded(out, self.legacy, "autoarchive")
        tag_dl.assert_called_once_with("thicking/kdockw", "v1.2.3")
        asset_dl.assert_not_called()

    def test_new_or_draft_only_tag_keeps_the_generated_archive(self) -> None:
        for releases in ([], [{"draft": True, "assets": []}]):
            with self.subTest(releases=releases):
                out, asset_dl, tag_dl = self.prepare(releases, autoarchive=self.legacy)
                self.assert_recorded(out, self.generated, "generated")
                tag_dl.assert_not_called()
                asset_dl.assert_not_called()

    def test_named_release_asset_takes_precedence_over_the_autoarchive(
        self,
    ) -> None:
        asset = {
            "name": "kdockw-1.2.3.tar.gz",
            "state": "uploaded",
            "digest": f"sha256:{sha256_bytes(self.uploaded)}",
        }
        out, _, tag_dl = self.prepare(
            [{"draft": False, "assets": [asset]}],
            asset=self.uploaded,
            autoarchive=self.legacy,
        )
        self.assert_recorded(out, self.uploaded, "published")
        tag_dl.assert_not_called()

    def test_autoarchive_of_another_commit_tree_or_root_fails_closed(self) -> None:
        changed = source_files(**{"CMakeLists.txt": 'set(KDOCKW_VERSION "1.2.2")\nproject(kdockw VERSION 1.2.3)\n'})
        cases = {
            "commit": (
                make_archive(source_files(), commit="b" * 40),
                "different commit",
            ),
            "tree": (
                make_archive(changed, commit=self.commit),
                "changed CMakeLists.txt",
            ),
            "root": (
                make_archive(source_files(), version="9.9.9", commit=self.commit),
                "",
            ),
        }
        for name, (data, fragment) in cases.items():
            with self.subTest(case=name):
                with self.assertRaises(ReleaseError) as caught:
                    self.prepare([{"draft": False, "assets": []}], autoarchive=data)
                self.assertIn(fragment, str(caught.exception))

    def test_autoarchive_redirects_stay_on_github_archive_hosts(self) -> None:
        handler = release_github._ArchiveRedirect()
        request = urllib.request.Request(
            release_github.tag_archive_url("thicking/kdockw", "v1.2.3")
        )
        for url in (
            "https://example.com/kdockw-1.2.3.tar.gz",
            "http://codeload.github.com/thicking/kdockw/tar.gz/refs/tags/v1.2.3",
        ):
            with self.subTest(url=url), self.assertRaises(ReleaseError):
                handler.redirect_request(request, None, 302, "Found", {}, url)
        allowed = "https://codeload.github.com/thicking/kdockw/tar.gz/refs/tags/v1.2.3"
        followed = handler.redirect_request(request, None, 302, "Found", {}, allowed)
        self.assertEqual(followed.full_url, allowed)


class GithubPublishTests(ContextFixture):
    TAG_OBJECT = "1" * 40
    MATCH = {"kdockw-1.2.3.tar.gz": "match", "SHA256SUMS": "match"}

    def refs(
        self, tag_object: str = TAG_OBJECT, commit: str = COMMIT
    ) -> dict[str, str]:
        return {"refs/tags/v1.2.3": tag_object, "refs/tags/v1.2.3^{}": commit}

    def publish(self, context, inspections, refs) -> tuple[dict, list]:
        calls: list = []
        with (
            mock.patch.object(release_github, "inspect", side_effect=inspections),
            mock.patch.object(release_github, "remote_tag_oids", side_effect=refs),
            mock.patch.object(
                release_github,
                "command",
                side_effect=lambda argv, **_: calls.append(argv) or "",
            ),
        ):
            return release_github.publish(context, execute=True), calls

    def draft(self) -> dict:
        return {
            "state": "draft",
            "id": 7,
            "release": "https://x/7",
            "assets": dict(self.MATCH),
            "ours": True,
        }

    def test_tag_move_leaves_the_draft_unpublished(self) -> None:
        context = load_context(self.write_context())
        out, calls = self.publish(
            context,
            [self.draft(), self.draft()],
            [self.refs(), self.refs(tag_object="2" * 40)],
        )
        self.assertEqual(out["status"], "failed")
        self.assertIn("moved", out["detail"])
        self.assertIn("unpublished draft", out["detail"])
        self.assertFalse(any("draft=false" in argv for argv in calls))

    def test_verified_draft_is_published_by_id_after_the_final_tag_check(self) -> None:
        context = load_context(self.write_context())
        present = {
            "state": "present",
            "id": 7,
            "release": "https://x/7",
            "assets": dict(self.MATCH),
        }
        out, calls = self.publish(
            context, [self.draft(), self.draft(), present], [self.refs()] * 3
        )
        self.assertEqual(out["status"], "published")
        self.assertEqual(
            calls,
            [
                [
                    "gh",
                    "api",
                    "--method",
                    "PATCH",
                    "repos/thicking/kdockw/releases/7",
                    "-F",
                    "draft=false",
                    "-F",
                    "prerelease=false",
                    "-F",
                    "make_latest=true",
                ]
            ],
        )

    def test_prerelease_is_published_as_a_non_latest_prerelease(self) -> None:
        version = "1.2.3-beta.1"
        tag = "kdockw-v1.2.3-beta.1"
        context = load_context(
            self.write_context(source_files(version), source_version=version, release_tag=tag)
        )
        match = {f"kdockw-{version}.tar.gz": "match", "SHA256SUMS": "match"}
        draft = {
            "state": "draft",
            "id": 7,
            "release": "https://x/7",
            "assets": dict(match),
            "ours": True,
            "prerelease": True,
        }
        present = {
            "state": "present",
            "id": 7,
            "release": "https://x/7",
            "assets": dict(match),
            "prerelease": True,
        }
        refs = {
            f"refs/tags/{tag}": self.TAG_OBJECT,
            f"refs/tags/{tag}^{{}}": COMMIT,
        }
        out, calls = self.publish(context, [draft, draft, present], [refs] * 3)
        self.assertEqual(out["status"], "published")
        self.assertEqual(
            calls,
            [
                [
                    "gh",
                    "api",
                    "--method",
                    "PATCH",
                    "repos/thicking/kdockw/releases/7",
                    "-F",
                    "draft=false",
                    "-F",
                    "prerelease=true",
                    "-F",
                    "make_latest=false",
                ]
            ],
        )

    def test_missing_prerelease_draft_is_created_with_the_flag(self) -> None:
        version = "1.2.3-beta.1"
        tag = "kdockw-v1.2.3-beta.1"
        context = load_context(
            self.write_context(source_files(version), source_version=version, release_tag=tag)
        )
        match = {f"kdockw-{version}.tar.gz": "match", "SHA256SUMS": "match"}
        missing = {"state": "missing", "id": None, "release": None, "assets": {}}
        draft = {
            "state": "draft",
            "id": 7,
            "release": "https://x/7",
            "assets": dict(match),
            "ours": True,
            "prerelease": True,
        }
        present = {
            "state": "present",
            "id": 7,
            "release": "https://x/7",
            "assets": dict(match),
            "prerelease": True,
        }
        refs = {
            f"refs/tags/{tag}": self.TAG_OBJECT,
            f"refs/tags/{tag}^{{}}": COMMIT,
        }
        out, calls = self.publish(
            context, [missing, draft, draft, present], [refs] * 3
        )
        self.assertEqual(out["status"], "published")
        create = next(argv for argv in calls if argv[:3] == ["gh", "release", "create"])
        self.assertIn("--prerelease", create)
        self.assertTrue(any("make_latest=false" in argv for argv in calls))

    def test_existing_release_with_wrong_prerelease_flag_fails(self) -> None:
        context = load_context(self.write_context())
        present = {
            "state": "present",
            "id": 7,
            "release": "https://x/7",
            "assets": dict(self.MATCH),
            "prerelease": True,
        }
        out, calls = self.publish(context, [present], [])
        self.assertEqual(out["status"], "failed")
        self.assertIn("prerelease", out["detail"])
        self.assertEqual(calls, [])

    def test_notes_changed_after_validation_are_never_published(self) -> None:
        context = load_context(self.write_context())
        context.notes_path.write_text("Unreviewed\n", encoding="utf-8")
        missing = {"state": "missing", "id": None, "release": None, "assets": {}}
        out, calls = self.publish(context, [missing], [self.refs()])
        self.assertEqual(out["status"], "failed")
        self.assertIn("notes changed", out["detail"])
        self.assertEqual(calls, [])

    def test_tag_peeling_to_another_commit_is_refused(self) -> None:
        context = load_context(self.write_context())
        missing = {"state": "missing", "id": None, "release": None, "assets": {}}
        out, calls = self.publish(context, [missing], [self.refs(commit="b" * 40)])
        self.assertEqual(out["status"], "failed")
        self.assertEqual(calls, [])

    def test_foreign_draft_blocks(self) -> None:
        context = load_context(self.write_context())
        foreign = dict(self.draft(), ours=False)
        out, calls = self.publish(context, [foreign], [])
        self.assertEqual(out["status"], "blocked")
        self.assertEqual(calls, [])

    def test_sums_file_is_created_atomically_and_never_follows_links(self) -> None:
        context = load_context(self.write_context())
        path = release_github._sums_file(context)
        self.assertEqual(path.read_text(), f"{context.sha256}  kdockw-1.2.3.tar.gz\n")
        self.assertEqual(sorted(p.name for p in path.parent.iterdir()), ["SHA256SUMS"])
        self.assertEqual(release_github._sums_file(context), path)

        path.unlink()
        os.symlink(self.tmp / "absent", path)
        with self.assertRaises(ReleaseError):
            release_github._sums_file(context)
        self.assertFalse(os.path.lexists(self.tmp / "absent"))

        path.unlink()
        path.write_text("truncated")
        with self.assertRaises(ReleaseError):
            release_github._sums_file(context)

    def test_github_release_assets_use_only_the_required_gate_targets(self) -> None:
        files = source_files()
        files["tests/distro/targets.tsv"] = (
            "debian-13\tdebian\tdebian:13\tsha256:d\tDebian_13\t*.deb\n"
            "ubuntu-26.04\tdebian\tubuntu:26.04\tsha256:u\txUbuntu_26.04\t*.deb\n"
            "fedora-45\tfedora\tfedora:45\tsha256:f\tFedora_45\t*.rpm\n"
            "opensuse-tumbleweed\tsuse\topensuse/tumbleweed:latest\tsha256:o\topenSUSE_Tumbleweed\t*.rpm\n"
        )
        files["tests/distro/release-targets.txt"] = (
            "debian-13\nubuntu-26.04\nfedora-45\n"
        )
        context = load_context(self.write_context(files))
        self.assertEqual(
            release_github._target_formats(context),
            {"debian-13": "deb", "ubuntu-26.04": "deb", "fedora-45": "rpm"},
        )

    def test_exact_matrix_package_artifacts_are_verified_and_added_to_checksums(self) -> None:
        files = source_files()
        files["tests/distro/targets.tsv"] = (
            "debian-13\tdebian\tdebian:13\tsha256:d\tDebian_13\t*.deb\n"
            "ubuntu-26.04\tdebian\tubuntu:26.04\tsha256:u\txUbuntu_26.04\t*.deb\n"
            "fedora-45\tfedora\tfedora:45\tsha256:f\tFedora_45\t*.rpm\n"
        )
        files["tests/distro/release-targets.txt"] = (
            "debian-13\nubuntu-26.04\nfedora-45\n"
        )
        context = load_context(self.write_context(files))
        payloads = {
            "debian-13": ("kdockw_1.2.3-1_amd64.deb", b"debian package"),
            "ubuntu-26.04": ("kdockw_1.2.3-1_amd64.deb", b"ubuntu package"),
            "fedora-45": ("kdockw-1.2.3-1.x86_64.rpm", b"rpm package"),
        }

        def download(argv, **_):
            target = argv[argv.index("--name") + 1].removeprefix("kdockw-package-")
            directory = Path(argv[argv.index("--dir") + 1])
            filename, content = payloads[target]
            package = directory / filename
            package.write_bytes(content)
            package_format = "rpm" if target == "fedora-45" else "deb"
            (directory / "manifest.json").write_text(
                json.dumps({
                    "target": target,
                    "commit": COMMIT,
                    "version": "1.2.3",
                    "format": package_format,
                    "filename": filename,
                    "sha256": hashlib.sha256(content).hexdigest(),
                }),
                encoding="utf-8",
            )
            return ""

        with (
            mock.patch.object(release, "evaluate_gate", return_value={"status": "ready", "run_id": 12}),
            mock.patch.object(release_github, "command", side_effect=download),
        ):
            result = release_github.download_verified_packages(context)

        self.assertEqual(result["targets"], 3)
        assets = release_github.expected_assets(context)
        self.assertIn("kdockw-1.2.3-debian-13.deb", assets)
        self.assertIn("kdockw-1.2.3-ubuntu-26.04.deb", assets)
        self.assertIn("kdockw-1.2.3-fedora-45.rpm", assets)
        sums = release_github._sums_file(context).read_text()
        self.assertIn("kdockw-1.2.3-debian-13.deb", sums)
        self.assertIn("kdockw-1.2.3-ubuntu-26.04.deb", sums)
        self.assertIn("kdockw-1.2.3-fedora-45.rpm", sums)

    def test_package_artifact_wrong_commit_is_rejected(self) -> None:
        context = load_context(self.write_context())

        def download(argv, **_):
            target = argv[argv.index("--name") + 1].removeprefix("kdockw-package-")
            directory = Path(argv[argv.index("--dir") + 1])
            filename = (
                "kdockw-1.2.3-1.x86_64.rpm"
                if target == "fedora-42"
                else "kdockw_1.2.3-1_amd64.deb"
            )
            payload = b"package"
            (directory / filename).write_bytes(payload)
            (directory / "manifest.json").write_text(
                json.dumps({
                    "target": target,
                    "commit": "f" * 40,
                    "version": "1.2.3",
                    "format": "rpm" if target == "fedora-42" else "deb",
                    "filename": filename,
                    "sha256": hashlib.sha256(payload).hexdigest(),
                }),
                encoding="utf-8",
            )
            return ""

        with (
            mock.patch.object(release, "evaluate_gate", return_value={"status": "ready", "run_id": 12}),
            mock.patch.object(release_github, "command", side_effect=download),
        ):
            with self.assertRaisesRegex(ReleaseError, "does not match the release commit"):
                release_github.download_verified_packages(context)


if __name__ == "__main__":
    unittest.main()
