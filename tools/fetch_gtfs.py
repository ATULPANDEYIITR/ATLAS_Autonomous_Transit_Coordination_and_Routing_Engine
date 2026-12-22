#!/usr/bin/env python3
"""Download public GTFS Schedule or GTFS-Realtime files over HTTPS safely."""

from __future__ import annotations

import argparse
import hashlib
import os
import re
import shutil
import stat
import sys
import tempfile
import urllib.error
import urllib.request
import zipfile
from pathlib import Path, PurePosixPath
from urllib.parse import urlsplit

MAX_DOWNLOAD_BYTES = 256 * 1024 * 1024
MAX_EXTRACTED_BYTES = 1024 * 1024 * 1024
CHUNK_SIZE = 64 * 1024
CORE_GTFS_FILES = {
    "agency.txt",
    "stops.txt",
    "routes.txt",
    "trips.txt",
    "stop_times.txt",
}


class SafeRedirectHandler(urllib.request.HTTPRedirectHandler):
    """Allow HTTPS redirects only when they remain on the same host."""

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        old = urlsplit(req.full_url)
        new = urlsplit(newurl)
        if (new.scheme.lower() != "https" or new.netloc.lower() != old.netloc.lower() or new.username or new.password):
            raise urllib.error.HTTPError(
                req.full_url,
                code,
                "Feed redirect must remain HTTPS on the original host.",
                headers,
                fp,
            )
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def validate_https_url(url: str) -> None:
    parsed = urlsplit(url)
    if parsed.scheme.lower() != "https" or not parsed.hostname:
        raise ValueError("Feed URL must be an absolute HTTPS URL.")
    if parsed.username or parsed.password:
        raise ValueError("Do not put credentials in the feed URL; use the environment variable.")


def validate_schedule_zip(path: Path) -> None:
    if not zipfile.is_zipfile(path):
        raise ValueError("Downloaded schedule file is not a valid ZIP archive.")
    try:
        with zipfile.ZipFile(path) as archive:
            root_names = {PurePosixPath(item.filename).name for item in archive.infolist()
                          if PurePosixPath(item.filename).parent == PurePosixPath(".")}
            missing = CORE_GTFS_FILES.difference(root_names)
            if missing:
                raise ValueError(
                    "GTFS ZIP must contain required tables at its root; missing: " + ", ".join(sorted(missing))
                )
            if not ({"calendar.txt", "calendar_dates.txt"} & set(names)):
                raise ValueError(
                    "GTFS ZIP requires calendar.txt, calendar_dates.txt, or both."
                )
            for item in archive.infolist():
                member = PurePosixPath(item.filename)
                if (member.is_absolute() or ".." in member.parts or
                        "\\" in item.filename or ":" in item.filename.split("/")[0]):
                    raise ValueError("GTFS ZIP contains an unsafe member path.")
                mode = item.external_attr >> 16
                if stat.S_ISLNK(mode):
                    raise ValueError("GTFS ZIP contains a symbolic link.")
                if item.file_size < 0:
                    raise ValueError("GTFS ZIP contains an invalid member size.")
    except zipfile.BadZipFile as error:
        raise ValueError("Downloaded schedule file is not a valid ZIP archive.") from error


def safe_extract_schedule(zip_path: Path, destination: Path) -> None:
    """Extract a validated archive without path traversal or symlink writes."""
    validate_schedule_zip(zip_path)
    destination.mkdir(parents=True, exist_ok=True)
    root = destination.resolve()
    if any(destination.iterdir()):
        raise ValueError("Extraction destination must be empty; refusing to overwrite existing files.")

    total_size = 0
    with zipfile.ZipFile(zip_path) as archive:
        for item in archive.infolist():
            raw_name = item.filename
            if "\\" in raw_name:
                raise ValueError("GTFS ZIP contains a Windows-style path.")
            relative = PurePosixPath(raw_name)
            if (relative.is_absolute() or ".." in relative.parts or
                    ":" in raw_name.split("/")[0]):
                raise ValueError("GTFS ZIP contains an unsafe member path.")
            mode = item.external_attr >> 16
            if stat.S_ISLNK(mode):
                raise ValueError("GTFS ZIP contains a symbolic link.")

            total_size += item.file_size
            if total_size > MAX_EXTRACTED_BYTES:
                raise ValueError("GTFS ZIP expands beyond the 1 GiB safety limit.")

            target = (root / Path(*relative.parts)).resolve()
            if target != root and root not in target.parents:
                raise ValueError("GTFS ZIP member escapes the extraction destination.")
            if item.is_dir():
                target.mkdir(parents=True, exist_ok=True)
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(item, "r") as source, target.open("xb") as output:
                shutil.copyfileobj(source, output, length=CHUNK_SIZE)


def download(url: str, destination: Path, kind: str, max_bytes: int,
             timeout: int, expected_sha256: str | None) -> tuple[int, str]:
    validate_https_url(url)
    if not 1 <= max_bytes <= MAX_DOWNLOAD_BYTES:
        raise ValueError(f"Maximum download size must be between 1 and {MAX_DOWNLOAD_BYTES} bytes.")
    if not 1 <= timeout <= 120:
        raise ValueError("Timeout must be between 1 and 120 seconds.")
    if expected_sha256 and not re.fullmatch(r"[0-9a-fA-F]{64}", expected_sha256):
        raise ValueError("Expected SHA-256 must contain exactly 64 hexadecimal characters.")

    authorization = os.environ.get("ATLAS_GTFS_AUTHORIZATION", "").strip()
    if "\r" in authorization or "\n" in authorization:
        raise ValueError("ATLAS_GTFS_AUTHORIZATION contains invalid line breaks.")
    if len(authorization) > 8192:
        raise ValueError("ATLAS_GTFS_AUTHORIZATION exceeds the 8192-character limit.")

    headers = {
        "User-Agent": "ATLAS-GTFS-Fetcher/1.1",
        "Accept": "application/zip, application/x-protobuf, application/octet-stream",
    }
    if authorization:
        headers["Authorization"] = authorization

    if destination.exists() or destination.is_symlink():
        raise ValueError("Output file already exists; choose a new destination to avoid overwriting data.")
    destination.parent.mkdir(parents=True, exist_ok=True)
    temp_name: str | None = None
    digest = hashlib.sha256()
    received = 0
    request = urllib.request.Request(url, headers=headers, method="GET")
    opener = urllib.request.build_opener(SafeRedirectHandler())

    try:
        with opener.open(request, timeout=timeout) as response:
            final = urlsplit(response.geturl())
            original = urlsplit(url)
            if (final.scheme.lower() != "https" or final.netloc.lower() != original.netloc.lower() or final.username or final.password):
                raise ValueError("Feed server redirected to an untrusted URL.")
            declared = response.headers.get("Content-Length")
            if declared:
                try:
                    declared_size = int(declared)
                except ValueError as error:
                    raise ValueError("Feed server returned an invalid Content-Length.") from error
                if declared_size < 0 or declared_size > max_bytes:
                    raise ValueError("Feed exceeds the configured download-size limit.")

            with tempfile.NamedTemporaryFile(
                mode="wb", prefix=destination.name + ".", suffix=".part",
                dir=destination.parent, delete=False
            ) as output:
                temp_name = output.name
                while True:
                    chunk = response.read(CHUNK_SIZE)
                    if not chunk:
                        break
                    received += len(chunk)
                    if received > max_bytes:
                        raise ValueError("Feed exceeded the configured download-size limit.")
                    digest.update(chunk)
                    output.write(chunk)
                output.flush()
                os.fsync(output.fileno())

        if received == 0:
            raise ValueError("Feed server returned an empty file.")
        actual_sha = digest.hexdigest()
        if expected_sha256 and actual_sha.lower() != expected_sha256.lower():
            raise ValueError("Downloaded file SHA-256 does not match --expected-sha256.")

        if kind == "schedule":
            validate_schedule_zip(Path(temp_name))
        os.replace(temp_name, destination)
        temp_name = None
        return received, actual_sha
    finally:
        if temp_name:
            try:
                os.unlink(temp_name)
            except FileNotFoundError:
                pass


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Download an agency-published GTFS Schedule ZIP or GTFS-Realtime protobuf feed."
    )
    parser.add_argument("--kind", choices=("schedule", "realtime"), required=True)
    parser.add_argument("--url", required=True, help="HTTPS feed URL")
    parser.add_argument("--output", required=True, type=Path, help="Destination file")
    parser.add_argument("--max-bytes", type=int, default=MAX_DOWNLOAD_BYTES)
    parser.add_argument("--timeout", type=int, default=30, help="HTTP timeout in seconds")
    parser.add_argument("--expected-sha256", help="Optional publisher-provided SHA-256 digest")
    parser.add_argument(
        "--extract-to",
        type=Path,
        help="Safely extract a validated Schedule ZIP into an empty directory",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.extract_to and args.kind != "schedule":
        parser.error("--extract-to is only valid with --kind schedule.")
    try:
        size, digest = download(
            args.url, args.output, args.kind, args.max_bytes,
            args.timeout, args.expected_sha256
        )
        print(f"Saved {size} bytes to {args.output}")
        print(f"SHA-256: {digest}")
        if args.extract_to:
            safe_extract_schedule(args.output, args.extract_to)
            print(f"Extracted validated GTFS files to {args.extract_to}")
        return 0
    except (OSError, ValueError, urllib.error.URLError, zipfile.BadZipFile) as error:
        print(f"GTFS download failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
