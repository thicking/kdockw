#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Krema Contributors
"""Resolve a Linux core dump's process identity without trusting its filename.

A kernel core_pattern ``%e`` expands to the crashing *thread's* comm, so a
KDockW crash on QQuickPixmapReader produces ``core.QQuickPixmapRea.<pid>``
instead of ``core.kdockw.<pid>``.  The filename is therefore only a fallback;
the authoritative PID and executable come from ELF NT_PRPSINFO and from a
matching test process manifest.
"""

from __future__ import annotations

import json
import os
import shutil
import struct
import sys
from pathlib import Path

NT_PRPSINFO = 3
PT_NOTE = 4


def _cstring(raw: bytes) -> str:
    return raw.split(b"\0", 1)[0].decode("utf-8", "replace")


def read_core_identity(path: Path) -> dict[str, object]:
    data = path.read_bytes()
    if len(data) < 64 or data[:4] != b"\x7fELF":
        raise ValueError("not an ELF file")
    elf_class = data[4]
    if data[5] == 1:
        endian = "<"
    elif data[5] == 2:
        endian = ">"
    else:
        raise ValueError("unsupported ELF byte order")

    if elf_class == 2:
        if len(data) < 64:
            raise ValueError("truncated ELF64 header")
        e_phoff = struct.unpack_from(endian + "Q", data, 0x20)[0]
        e_phentsize = struct.unpack_from(endian + "H", data, 0x36)[0]
        e_phnum = struct.unpack_from(endian + "H", data, 0x38)[0]
        ph_fmt = endian + "IIQQQQQQ"
        ph_offset_index = 2
        ph_filesz_index = 5
    elif elf_class == 1:
        if len(data) < 52:
            raise ValueError("truncated ELF32 header")
        e_phoff = struct.unpack_from(endian + "I", data, 0x1C)[0]
        e_phentsize = struct.unpack_from(endian + "H", data, 0x2A)[0]
        e_phnum = struct.unpack_from(endian + "H", data, 0x2C)[0]
        ph_fmt = endian + "IIIIIIII"
        ph_offset_index = 1
        ph_filesz_index = 4
    else:
        raise ValueError("unsupported ELF class")

    result: dict[str, object] = {"pid": None, "fname": "", "psargs": "", "executable": ""}
    for index in range(e_phnum):
        offset = e_phoff + index * e_phentsize
        if offset + struct.calcsize(ph_fmt) > len(data):
            break
        header = struct.unpack_from(ph_fmt, data, offset)
        if header[0] != PT_NOTE:
            continue
        note_offset = header[ph_offset_index]
        note_size = header[ph_filesz_index]
        note_end = min(note_offset + note_size, len(data))
        cursor = note_offset
        while cursor + 12 <= note_end:
            namesz, descsz, note_type = struct.unpack_from(endian + "III", data, cursor)
            cursor += 12
            name = data[cursor : cursor + namesz]
            cursor += (namesz + 3) & ~3
            desc = data[cursor : cursor + descsz]
            cursor += (descsz + 3) & ~3
            if note_type != NT_PRPSINFO or len(desc) < 56:
                continue
            # Linux elf_prpsinfo on 64-bit: pid at 24, fname at 40,
            # psargs at 56.  The 32-bit layout is four bytes shorter for
            # each pointer-sized field: pid at 16, fname at 32, psargs at 48.
            pid_offset, fname_offset, psargs_offset = (24, 40, 56) if elf_class == 2 else (16, 32, 48)
            if len(desc) < psargs_offset + 1:
                continue
            result["pid"] = struct.unpack_from(endian + "i", desc, pid_offset)[0]
            result["fname"] = _cstring(desc[fname_offset:fname_offset + 16])
            result["psargs"] = _cstring(desc[psargs_offset:])
            break
        if result["pid"] is not None:
            break

    psargs = str(result["psargs"])
    if psargs.startswith("/") or psargs.startswith("./"):
        result["executable"] = psargs.split(None, 1)[0]
    elif result["fname"]:
        result["executable"] = str(result["fname"])
    return result


def _manifest_for_pid(artifacts: Path, pid: int | None) -> tuple[Path | None, dict]:
    if pid is None:
        return None, {}
    for manifest_path in artifacts.rglob("*.process.json"):
        try:
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        if manifest.get("pid") == pid:
            return manifest_path, manifest
    return None, {}


def resolve_core_identity(core: Path, artifacts: Path) -> dict[str, object]:
    info = read_core_identity(core)
    pid = info.get("pid")
    if not isinstance(pid, int):
        pid = None
    manifest_path, manifest = _manifest_for_pid(artifacts, pid)
    executable = str(manifest.get("executable") or "")
    if executable and os.path.exists(executable):
        info["executable"] = executable
    elif not os.path.exists(str(info.get("executable") or "")):
        fallback = shutil.which(str(info.get("fname") or ""))
        if fallback:
            info["executable"] = fallback
    info["pid"] = pid
    info["metadata"] = str(manifest_path) if manifest_path else ""
    return info


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        print("usage: core_metadata.py <core> [artifacts-dir]", file=sys.stderr)
        return 64
    core = Path(argv[1])
    artifacts = Path(argv[2]) if len(argv) > 2 else Path("/artifacts")
    try:
        info = resolve_core_identity(core, artifacts)
    except (OSError, ValueError, struct.error) as exc:
        print(f"core_metadata_error={exc}", file=sys.stderr)
        return 1
    for key in ("pid", "fname", "psargs", "executable", "metadata"):
        value = info.get(key, "")
        print(f"{key}={value}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))