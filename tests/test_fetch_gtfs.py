import tempfile
import unittest
import zipfile
from pathlib import Path

from tools.fetch_gtfs import (
    SafeRedirectHandler,
    safe_extract_schedule,
    validate_https_url,
    validate_schedule_zip,
)


class GtfsFetchTests(unittest.TestCase):
    def test_https_url_required(self):
        validate_https_url("https://transit.example/gtfs.zip")
        with self.assertRaises(ValueError):
            validate_https_url("http://transit.example/gtfs.zip")
        with self.assertRaises(ValueError):
            validate_https_url("https://user:secret@transit.example/feed")

    def test_schedule_zip_core_files(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "feed.zip"
            with zipfile.ZipFile(path, "w") as archive:
                for name in (
                    "agency.txt", "stops.txt", "routes.txt", "trips.txt",
                    "stop_times.txt", "calendar.txt",
                ):
                    archive.writestr(name, "header\n")
            validate_schedule_zip(path)

    def test_schedule_zip_missing_core_file(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "feed.zip"
            with zipfile.ZipFile(path, "w") as archive:
                for name in ("agency.txt", "stops.txt", "routes.txt", "trips.txt", "calendar.txt"):
                    archive.writestr(name, "header\n")
            with self.assertRaises(ValueError):
                validate_schedule_zip(path)

    def test_safe_extract_schedule(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path = root / "feed.zip"
            target = root / "feed"
            with zipfile.ZipFile(archive_path, "w") as archive:
                for name in (
                    "agency.txt", "stops.txt", "routes.txt", "trips.txt",
                    "stop_times.txt", "calendar.txt",
                ):
                    archive.writestr(name, "header\n")
            safe_extract_schedule(archive_path, target)
            self.assertTrue((target / "agency.txt").is_file())

    def test_path_traversal_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path = root / "bad.zip"
            target = root / "extract"
            with zipfile.ZipFile(archive_path, "w") as archive:
                for name in (
                    "agency.txt", "stops.txt", "routes.txt", "trips.txt",
                    "stop_times.txt", "calendar.txt",
                ):
                    archive.writestr(name, "header\n")
                archive.writestr("../outside.txt", "unsafe")
            with self.assertRaises(ValueError):
                safe_extract_schedule(archive_path, target)
            self.assertFalse((root / "outside.txt").exists())

    def test_extract_requires_empty_destination(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path = root / "feed.zip"
            target = root / "feed"
            target.mkdir()
            (target / "existing.txt").write_text("keep", encoding="utf-8")
            with zipfile.ZipFile(archive_path, "w") as archive:
                for name in (
                    "agency.txt", "stops.txt", "routes.txt", "trips.txt",
                    "stop_times.txt", "calendar.txt",
                ):
                    archive.writestr(name, "header\n")
            with self.assertRaises(ValueError):
                safe_extract_schedule(archive_path, target)

    def test_calendar_table_must_be_at_archive_root(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "no-root-calendar.zip"
            with zipfile.ZipFile(path, "w") as archive:
                for name in (
                    "agency.txt", "stops.txt", "routes.txt", "trips.txt",
                    "stop_times.txt",
                ):
                    archive.writestr(name, "header\n")
                archive.writestr("extra/calendar.txt", "header\n")
            with self.assertRaises(ValueError):
                validate_schedule_zip(path)

    def test_nested_schedule_tables_are_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "nested.zip"
            with zipfile.ZipFile(path, "w") as archive:
                for name in (
                    "agency.txt", "stops.txt", "routes.txt", "trips.txt",
                    "stop_times.txt", "calendar.txt",
                ):
                    archive.writestr("feed/" + name, "header\n")
            with self.assertRaises(ValueError):
                validate_schedule_zip(path)

    def test_existing_download_target_is_not_overwritten(self):
        from tools.fetch_gtfs import download

        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "existing.pb"
            path.write_bytes(b"preserve me")
            with self.assertRaises(ValueError):
                download("https://agency.example/feed.pb", path, "realtime", 1024, 5, None)
            self.assertEqual(path.read_bytes(), b"preserve me")

    def test_redirects_must_remain_same_host_and_https(self):
        handler = SafeRedirectHandler()
        request = __import__("urllib.request").request.Request(
            "https://transit.example/feed"
        )
        with self.assertRaises(Exception):
            handler.redirect_request(
                request, None, 302, "Found", {}, "http://transit.example/redirect"
            )
        with self.assertRaises(Exception):
            handler.redirect_request(
                request, None, 302, "Found", {}, "https://other.example/redirect"
            )
        with self.assertRaises(Exception):
            handler.redirect_request(
                request, None, 302, "Found", {}, "https://transit.example:8443/redirect"
            )


if __name__ == "__main__":
    unittest.main()
