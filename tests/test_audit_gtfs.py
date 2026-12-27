from __future__ import annotations

import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

from tools.audit_gtfs import audit_feed, main

FEED_TABLES = {
    "agency.txt": (
        "agency_name,agency_url,agency_timezone\n"
        "Demo Transit,https://transit.example,Asia/Kolkata\n"
    ),
    "stops.txt": (
        "stop_id,stop_name,stop_lat,stop_lon\n"
        "S1,Central,26.8467,80.9462\n"
        "S2,Terminal,26.8500,80.9500\n"
    ),
    "routes.txt": (
        "route_id,route_type,route_short_name\n"
        "R1,3,City Bus\n"
    ),
    "trips.txt": (
        "route_id,service_id,trip_id\n"
        "R1,WK,T1\n"
    ),
    "stop_times.txt": (
        "trip_id,arrival_time,departure_time,stop_id,stop_sequence\n"
        "T1,08:00:00,08:00:00,S1,1\n"
        "T1,08:20:00,08:20:00,S2,2\n"
    ),
    "calendar.txt": (
        "service_id,monday,tuesday,wednesday,thursday,friday,saturday,sunday,start_date,end_date\n"
        "WK,1,1,1,1,1,0,0,20260101,20271231\n"
    ),
}


class GtfsAuditTests(unittest.TestCase):
    def make_feed(self, directory: Path, updates: dict[str, str] | None = None) -> Path:
        content = dict(FEED_TABLES)
        content.update(updates or {})
        for filename, body in content.items():
            (directory / filename).write_text(body, encoding="utf-8")
        return directory

    def test_valid_feed_passes_and_does_not_modify_files(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = self.make_feed(Path(temporary))
            before = {item.name: item.read_bytes() for item in root.iterdir()}
            report = audit_feed(root)
            after = {item.name: item.read_bytes() for item in root.iterdir()}
            self.assertEqual(report["status"], "pass")
            self.assertEqual(report["summary"]["errors"], 0)
            self.assertEqual(report["counts"]["trips"], 1)
            self.assertEqual(before, after)

    def test_missing_table_is_an_error(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = self.make_feed(Path(temporary))
            (root / "routes.txt").unlink()
            report = audit_feed(root)
            codes = {item["code"] for item in report["findings"]}
            self.assertEqual(report["status"], "fail")
            self.assertIn("missing_required_table", codes)

    def test_duplicate_identifier_and_bad_reference_are_reported(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = self.make_feed(Path(temporary), {
                "routes.txt": (
                    "route_id,route_type,route_short_name\n"
                    "R1,3,City Bus\nR1,3,Duplicate\n"
                ),
                "trips.txt": "route_id,service_id,trip_id\nUNKNOWN,WK,T1\n",
            })
            report = audit_feed(root)
            codes = {item["code"] for item in report["findings"]}
            self.assertIn("duplicate_identifier", codes)
            self.assertIn("unknown_route_reference", codes)

    def test_stop_time_sequence_and_chronology_are_checked(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = self.make_feed(Path(temporary), {
                "stop_times.txt": (
                    "trip_id,arrival_time,departure_time,stop_id,stop_sequence\n"
                    "T1,08:00:00,08:05:00,S1,2\n"
                    "T1,08:04:00,08:10:00,S2,1\n"
                )
            })
            report = audit_feed(root)
            codes = {item["code"] for item in report["findings"]}
            self.assertIn("unordered_stop_sequence", codes)
            self.assertIn("non_monotonic_trip_time", codes)

    def test_extended_gtfs_service_day_time_is_accepted(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = self.make_feed(Path(temporary), {
                "stop_times.txt": (
                    "trip_id,arrival_time,departure_time,stop_id,stop_sequence\n"
                    "T1,25:00:00,25:00:00,S1,1\n"
                    "T1,25:20:00,25:20:00,S2,2\n"
                )
            })
            report = audit_feed(root)
            self.assertEqual(report["status"], "pass")

    def test_invalid_coordinate_is_an_error(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = self.make_feed(Path(temporary), {
                "stops.txt": (
                    "stop_id,stop_name,stop_lat,stop_lon\n"
                    "S1,Central,126.0,80.0\n"
                )
            })
            report = audit_feed(root)
            self.assertIn(
                "invalid_stop_coordinate",
                {item["code"] for item in report["findings"]}
            )

    def test_non_empty_frequency_table_is_a_runtime_warning(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = self.make_feed(Path(temporary), {
                "frequencies.txt": (
                    "trip_id,start_time,end_time,headway_secs\n"
                    "T1,06:00:00,22:00:00,600\n"
                )
            })
            report = audit_feed(root)
            self.assertEqual(report["status"], "warn")
            self.assertIn(
                "unsupported_runtime_table",
                {item["code"] for item in report["findings"]}
            )

    def test_json_cli_and_strict_exit_code(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = self.make_feed(Path(temporary), {
                "transfers.txt": "from_stop_id,to_stop_id,transfer_type\nS1,S2,0\n"
            })
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                exit_code = main(["--feed", str(root), "--json", "--strict"])
            parsed = json.loads(output.getvalue())
            self.assertEqual(exit_code, 1)
            self.assertEqual(parsed["status"], "warn")

    def test_nonexistent_feed_returns_structured_error(self):
        with tempfile.TemporaryDirectory() as temporary:
            report = audit_feed(Path(temporary) / "missing")
            self.assertEqual(report["status"], "fail")
            self.assertEqual(report["summary"]["errors"], 1)


if __name__ == "__main__":
    unittest.main()
