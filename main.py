#!/usr/bin/env python3
"""Convenience launcher for the CMake-built ATLAS executable."""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path


def locate_executable(root: Path) -> Path | None:
    candidates = (
        root / "build" / "atlas",
        root / "build" / "atlas.exe",
        root / "build" / "Debug" / "atlas.exe",
        root / "build" / "Release" / "atlas.exe",
    )
    return next((path for path in candidates if path.is_file()), None)


def main() -> int:
    root = Path(__file__).resolve().parent
    executable = locate_executable(root)
    if executable is None:
        print(
            "ATLAS executable not found. Build it first with:\n"
            "  cmake -S . -B build\n"
            "  cmake --build build --config Release",
            file=sys.stderr,
        )
        return 2
    try:
        return subprocess.run(
            [str(executable), *sys.argv[1:]], cwd=root, check=False
        ).returncode
    except OSError as error:
        print(f"Unable to start ATLAS: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
