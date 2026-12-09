#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors
"""Regression tests for the core-dump process identity resolver."""

from __future__ import annotations

import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "appium"))

import core_metadata  # noqa: E402


def make_core(path: Path, pid: int, fname: str, psargs: str) -> None:
    """Write a minimal ELF64 core with one NT_PRPSINFO note."""
    desc = bytearray(136)
    struct.pack_into("<i", desc, 24, pid)
    encoded_name = fname.encode("utf-8")[:15]
    desc[40 : 40 + len(encoded_name)] = encoded_name
    encoded_args = psargs.encode("utf-8")
    desc[56 : 56 + min(len(encoded_args), 79)] = encoded_args[:79]

    note = struct.pack("<III", 5, len(desc), core_metadata.NT_PRPSINFO)
    note += b"CORE\0" + b"\0" * 3
    note += bytes(desc)
    note += b"\0" * ((4 - len(note) % 4) % 4)

    header = bytearray(64)
    header[:4] = b"\x7fELF"
    header[4] = 2  # ELFCLASS64
    header[5] = 1  # little endian
    header[6] = 1  # EV_CURRENT
    struct.pack_into("<HHI", header, 16, 4, 62, 1)  # ET_CORE, x86-64, version
    struct.pack_into("<Q", header, 0x20, 64)  # e_phoff
    struct.pack_into("<H", header, 0x34, 64)  # e_ehsize
    struct.pack_into("<H", header, 0x36, 56)  # e_phentsize
    struct.pack_into("<H", header, 0x38, 1)  # e_phnum

    note_offset = 64 + 56
    phdr = struct.pack("<IIQQQQQQ", 4, 0, note_offset, 0, 0, len(note), len(note), 4)
    path.write_bytes(bytes(header) + phdr + note)


class CoreMetadataTest(unittest.TestCase):
    def test_reads_thread_named_core_and_matching_manifest(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            core = root / "core.QQuickPixmapRea.4242.123"
            make_core(core, 4242, "QQuickPixmapRea", "/usr/bin/kdockw --flag")
            artifacts = root / "artifacts/test-case"
            artifacts.mkdir(parents=True)
            manifest = artifacts / "kdockw-1.process.json"
            manifest.write_text(json.dumps({"pid": 4242, "executable": "/usr/bin/kdockw"}), encoding="utf-8")

            identity = core_metadata.resolve_core_identity(core, root / "artifacts")
            self.assertEqual(identity["pid"], 4242)
            self.assertEqual(identity["fname"], "QQuickPixmapRea")
            self.assertEqual(identity["executable"], "/usr/bin/kdockw")
            self.assertEqual(identity["metadata"], str(manifest))

    def test_falls_back_to_core_note_when_manifest_is_missing(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            core = root / "core.QQuickPixmapRea.4243.124"
            make_core(core, 4243, "QQuickPixmapRea", "/usr/bin/kdockw")
            identity = core_metadata.resolve_core_identity(core, root / "artifacts")
            self.assertEqual(identity["pid"], 4243)
            self.assertEqual(identity["executable"], "/usr/bin/kdockw")
            self.assertEqual(identity["metadata"], "")

    def test_rejects_non_elf_input(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            core = Path(temp) / "core.bogus.1"
            core.write_bytes(b"not a core")
            with self.assertRaises(ValueError):
                core_metadata.read_core_identity(core)


if __name__ == "__main__":
    unittest.main()