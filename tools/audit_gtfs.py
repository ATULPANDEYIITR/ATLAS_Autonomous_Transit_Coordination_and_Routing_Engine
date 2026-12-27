#!/usr/bin/env python3
"""Read-only preflight quality audit for an unpacked ATLAS GTFS Schedule feed.

This is an ATLAS-oriented validation aid, not a complete GTFS conformance validator.
It never changes files in the supplied feed directory.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import sys
from collections import defaultdict
from datetime import date
from pathlib import Path
from typing import Any

MAX_TABLE_BYTES = 256 * 1024 * 1024
MAX_ROWS_PER_TABLE = 2_000_000

REQUIRED_TABLES = {
    "agency.txt": {"agency_name", "agency_url", "agency_timezone"},
    "stops.txt": {"stop_id", "stop_name", "stop_lat", "stop_lon"},
    "routes.txt": {"route_id", "route_type"},
    "trips.txt": {"route_id", "service_id", "trip_id"},
    "stop_times.txt": {
        "trip_id", "arrival_time", "departure_time", "stop_id", "stop_sequence"
    },
}
OPTIONAL_TABLES = {
    "calendar.txt": {
        "service_id", "monday", "tuesday", "wednesday", "thursday",
        "friday", "saturday", "sunday", "start_date", "end_date"
    },
    "calendar_dates.txt": {"service_id", "date", "exception_type"},
}
ID_TABLES = {
    "stops.txt": "stop_id",
    "routes.txt": "route_id",
    "trips.txt": "trip_id",
    "calendar.txt": "service_id",
}


def _clean(value: Any) -> str:
    return str(value or "").strip()


def _valid_date(value: str) -> bool:
    if len(value) != 8 or not value.isdigit():
        return False
    try:
        date(int(value[:4]), int(value[4:6]), int(value[6:8]))
    except ValueError:
        return False
    return True


def _parse_time(value: str) -> int | None:
    """Parse GTFS service-day time, including hours greater than 24."""
    clean = _clean(value)
    if not clean:
        return None
    parts = clean.split(":")
    if len(parts) != 3 or any(not part.isdigit() for part in parts):
        raise ValueError("must use HH:MM:SS")
    hour, minute, second = (int(part) for part in parts)
    if hour > 99 or minute > 59 or second > 59:
        raise ValueError("is outside the supported GTFS time range")
    return hour * 3600 + minute * 60 + second


def _new_finding(
    severity: str, code: str, message: str, file: str | None = None
) -> dict[str, str]:
    finding = {"severity": severity, "code": code, "message": message}
    if file:
        finding["file"] = file
    return finding


def _read_csv(
    path: Path, filename: str, findings: list[dict[str, str]]
) -> tuple[list[str], list[dict[str, str]]]:
    if path.is_symlink():
        findings.append(_new_finding(
            "error", "symlink_table", "GTFS table must not be a symbolic link.", filename
        ))
        return [], []
    try:
        size = path.stat().st_size
    except OSError as error:
        findings.append(_new_finding("error", "table_read_error", str(error), filename))
        return [], []
    if size <= 0:
        findings.append(_new_finding("error", "empty_table", "GTFS table is empty.", filename))
        return [], []
    if size > MAX_TABLE_BYTES:
        findings.append(_new_finding(
            "error", "table_too_large",
            f"Table exceeds the {MAX_TABLE_BYTES // (1024 * 1024)} MiB audit limit.",
            filename
        ))
        return [], []

    rows: list[dict[str, str]] = []
    try:
        with path.open("r", encoding="utf-8-sig", newline="") as source:
            reader = csv.reader(source, strict=True)
            try:
                raw_headers = next(reader)
            except StopIteration:
                findings.append(_new_finding(
                    "error", "missing_header", "GTFS table has no header row.", filename
                ))
                return [], []
            headers = [_clean(value) for value in raw_headers]
            if not headers or any(not header for header in headers):
                findings.append(_new_finding(
                    "error", "invalid_header", "Header names must be non-empty.", filename
                ))
                return [], []
            if len(headers) != len(set(headers)):
                findings.append(_new_finding(
                    "error", "duplicate_columns",
                    "Header contains duplicate column names.", filename
                ))
                return [], []
            for line_number, values in enumerate(reader, start=2):
                if not values or all(not _clean(value) for value in values):
                    continue
                if len(rows) >= MAX_ROWS_PER_TABLE:
                    findings.append(_new_finding(
                        "error", "row_limit_exceeded",
                        f"Table exceeds the {MAX_ROWS_PER_TABLE:,}-row audit limit.",
                        filename
                    ))
                    return headers, rows
                if len(values) != len(headers):
                    findings.append(_new_finding(
                        "error", "column_count_mismatch",
                        f"Row {line_number} has {len(values)} values; expected {len(headers)}.",
                        filename
                    ))
                    if len(values) > len(headers):
                        values = values[:len(headers)]
                    else:
                        values = values + [""] * (len(headers) - len(values))
                rows.append(dict(zip(headers, (_clean(value) for value in values))))
    except (OSError, UnicodeError, csv.Error) as error:
        findings.append(_new_finding(
            "error", "table_parse_error", str(error), filename
        ))
        return [], []
    return headers, rows


def _read_headers(path: Path) -> list[str]:
    try:
        with path.open("r", encoding="utf-8-sig", newline="") as source:
            return [_clean(value) for value in next(csv.reader(source, strict=True))]
    except (OSError, UnicodeError, csv.Error, StopIteration):
        return []


def audit_feed(directory: str | Path) -> dict[str, Any]:
    """Audit core GTFS relationships and values without changing feed files."""
    root = Path(directory).expanduser()
    findings: list[dict[str, str]] = []
    tables: dict[str, list[dict[str, str]]] = {}

    if not root.exists() or not root.is_dir():
        findings.append(_new_finding(
            "error", "invalid_feed_directory",
            "Feed path does not exist or is not a directory."
        ))
    else:
        for filename, required_columns in REQUIRED_TABLES.items():
            path = root / filename
            if not path.is_file():
                findings.append(_new_finding(
                    "error", "missing_required_table",
                    "Required GTFS table is missing.", filename
                ))
                tables[filename] = []
                continue
            headers, rows = _read_csv(path, filename, findings)
            for column in sorted(required_columns.difference(headers)):
                findings.append(_new_finding(
                    "error", "missing_required_column",
                    f"Required column '{column}' is missing.", filename
                ))
            tables[filename] = rows

        for filename, required_columns in OPTIONAL_TABLES.items():
            path = root / filename
            if not path.exists():
                tables[filename] = []
                continue
            if not path.is_file():
                findings.append(_new_finding(
                    "error", "invalid_optional_table",
                    "Optional GTFS table is not a regular file.", filename
                ))
                tables[filename] = []
                continue
            headers, rows = _read_csv(path, filename, findings)
            for column in sorted(required_columns.difference(headers)):
                findings.append(_new_finding(
                    "error", "missing_required_column",
                    f"Required column '{column}' is missing.", filename
                ))
            tables[filename] = rows

        if not tables.get("calendar.txt") and not tables.get("calendar_dates.txt"):
            findings.append(_new_finding(
                "error", "missing_service_calendar",
                "At least one of calendar.txt or calendar_dates.txt must contain service records."
            ))

        id_sets: dict[str, set[str]] = {}
        for filename, column in ID_TABLES.items():
            if filename not in tables:
                continue
            seen: set[str] = set()
            for row_number, row in enumerate(tables[filename], start=2):
                value = _clean(row.get(column))
                if not value:
                    findings.append(_new_finding(
                        "error", "empty_identifier",
                        f"Row {row_number} has an empty {column}.", filename
                    ))
                    continue
                if value in seen:
                    findings.append(_new_finding(
                        "error", "duplicate_identifier",
                        f"Duplicate {column} '{value}' at row {row_number}.", filename
                    ))
                seen.add(value)
            id_sets[filename] = seen

        agency_rows = tables.get("agency.txt", [])
        agency_headers = (
            _read_headers(root / "agency.txt")
            if (root / "agency.txt").is_file() else []
        )
        if len(agency_rows) > 1 and "agency_id" not in agency_headers:
            findings.append(_new_finding(
                "error", "agency_id_required",
                "agency_id is required when agency.txt contains multiple agencies.",
                "agency.txt"
            ))
        if "agency_id" in agency_headers:
            agency_ids: set[str] = set()
            for row_number, row in enumerate(agency_rows, start=2):
                agency_id = _clean(row.get("agency_id"))
                if not agency_id and len(agency_rows) > 1:
                    findings.append(_new_finding(
                        "error", "empty_identifier",
                        f"Row {row_number} has an empty agency_id.", "agency.txt"
                    ))
                elif agency_id and agency_id in agency_ids:
                    findings.append(_new_finding(
                        "error", "duplicate_identifier",
                        f"Duplicate agency_id '{agency_id}' at row {row_number}.",
                        "agency.txt"
                    ))
                elif agency_id:
                    agency_ids.add(agency_id)
        for row_number, row in enumerate(agency_rows, start=2):
            for column in ("agency_name", "agency_url", "agency_timezone"):
                if not _clean(row.get(column)):
                    findings.append(_new_finding(
                        "error", "empty_required_value",
                        f"Row {row_number} has an empty {column}.", "agency.txt"
                    ))
        timezones = {
            _clean(row.get("agency_timezone"))
            for row in agency_rows if _clean(row.get("agency_timezone"))
        }
        if len(timezones) > 1:
            findings.append(_new_finding(
                "error", "multiple_agency_timezones",
                "ATLAS currently supports one agency timezone per feed.", "agency.txt"
            ))

        stop_ids = id_sets.get("stops.txt", set())
        for row_number, row in enumerate(tables.get("stops.txt", []), start=2):
            stop_id = _clean(row.get("stop_id"))
            for column, minimum, maximum in (
                ("stop_lat", -90.0, 90.0), ("stop_lon", -180.0, 180.0)
            ):
                raw = _clean(row.get(column))
                if not raw:
                    findings.append(_new_finding(
                        "warning", "missing_stop_coordinate",
                        f"Stop '{stop_id}' has no {column}; verify its location_type "
                        "and feed completeness.", "stops.txt"
                    ))
                    continue
                try:
                    coordinate = float(raw)
                    if not math.isfinite(coordinate) or not minimum <= coordinate <= maximum:
                        raise ValueError
                except ValueError:
                    findings.append(_new_finding(
                        "error", "invalid_stop_coordinate",
                        f"Row {row_number} has an invalid {column} value '{raw}'.",
                        "stops.txt"
                    ))

        route_ids = id_sets.get("routes.txt", set())
        routes = tables.get("routes.txt", [])
        route_headers = (
            _read_headers(root / "routes.txt")
            if (root / "routes.txt").is_file() else []
        )
        if not ({"route_short_name", "route_long_name"} & set(route_headers)):
            findings.append(_new_finding(
                "error", "missing_route_name_column",
                "routes.txt must contain route_short_name or route_long_name.",
                "routes.txt"
            ))
        for row_number, row in enumerate(routes, start=2):
            if not (_clean(row.get("route_short_name")) or _clean(row.get("route_long_name"))):
                findings.append(_new_finding(
                    "error", "missing_route_name",
                    f"Row {row_number} has neither route_short_name nor route_long_name.",
                    "routes.txt"
                ))
            raw_type = _clean(row.get("route_type"))
            try:
                if int(raw_type) < 0:
                    raise ValueError
            except ValueError:
                findings.append(_new_finding(
                    "error", "invalid_route_type",
                    f"Row {row_number} has invalid route_type '{raw_type}'.",
                    "routes.txt"
                ))

        trip_ids = id_sets.get("trips.txt", set())
        trips = tables.get("trips.txt", [])
        service_ids = {
            _clean(row.get("service_id"))
            for filename in ("calendar.txt", "calendar_dates.txt")
            for row in tables.get(filename, [])
            if _clean(row.get("service_id"))
        }
        for row in trips:
            trip_id = _clean(row.get("trip_id"))
            route_id = _clean(row.get("route_id"))
            service_id = _clean(row.get("service_id"))
            if route_id and route_id not in route_ids:
                findings.append(_new_finding(
                    "error", "unknown_route_reference",
                    f"Trip '{trip_id}' references unknown route_id '{route_id}'.",
                    "trips.txt"
                ))
            if service_id and service_id not in service_ids:
                findings.append(_new_finding(
                    "error", "unknown_service_reference",
                    f"Trip '{trip_id}' references unknown service_id '{service_id}'.",
                    "trips.txt"
                ))

        for row_number, row in enumerate(tables.get("calendar.txt", []), start=2):
            start, end = _clean(row.get("start_date")), _clean(row.get("end_date"))
            if not _valid_date(start) or not _valid_date(end):
                findings.append(_new_finding(
                    "error", "invalid_calendar_date",
                    f"Row {row_number} has an invalid start_date or end_date.",
                    "calendar.txt"
                ))
            elif start > end:
                findings.append(_new_finding(
                    "error", "reversed_calendar_range",
                    f"Row {row_number} start_date is after end_date.", "calendar.txt"
                ))
            for weekday in (
                "monday", "tuesday", "wednesday", "thursday",
                "friday", "saturday", "sunday"
            ):
                if _clean(row.get(weekday)) not in {"0", "1"}:
                    findings.append(_new_finding(
                        "error", "invalid_calendar_weekday",
                        f"Row {row_number} has invalid {weekday} value.",
                        "calendar.txt"
                    ))

        calendar_date_keys: set[tuple[str, str]] = set()
        for row_number, row in enumerate(tables.get("calendar_dates.txt", []), start=2):
            date_key = (_clean(row.get("service_id")), _clean(row.get("date")))
            if date_key in calendar_date_keys:
                findings.append(_new_finding(
                    "error", "duplicate_calendar_exception",
                    f"Duplicate service_id/date exception '{date_key[0]}/{date_key[1]}'.",
                    "calendar_dates.txt"
                ))
            calendar_date_keys.add(date_key)
            if not _valid_date(_clean(row.get("date"))):
                findings.append(_new_finding(
                    "error", "invalid_exception_date",
                    f"Row {row_number} has an invalid date.", "calendar_dates.txt"
                ))
            if _clean(row.get("exception_type")) not in {"1", "2"}:
                findings.append(_new_finding(
                    "error", "invalid_exception_type",
                    f"Row {row_number} exception_type must be 1 or 2.",
                    "calendar_dates.txt"
                ))

        sequence_seen: dict[str, set[int]] = defaultdict(set)
        last_sequence: dict[str, int] = {}
        last_departure: dict[str, int] = {}
        for row_number, row in enumerate(tables.get("stop_times.txt", []), start=2):
            trip_id = _clean(row.get("trip_id"))
            stop_id = _clean(row.get("stop_id"))
            if trip_id and trip_id not in trip_ids:
                findings.append(_new_finding(
                    "error", "unknown_trip_reference",
                    f"Row {row_number} references unknown trip_id '{trip_id}'.",
                    "stop_times.txt"
                ))
            if stop_id and stop_id not in stop_ids:
                findings.append(_new_finding(
                    "error", "unknown_stop_reference",
                    f"Row {row_number} references unknown stop_id '{stop_id}'.",
                    "stop_times.txt"
                ))
            raw_sequence = _clean(row.get("stop_sequence"))
            try:
                sequence = int(raw_sequence)
                if sequence <= 0:
                    raise ValueError
            except ValueError:
                findings.append(_new_finding(
                    "error", "invalid_stop_sequence",
                    f"Row {row_number} has invalid stop_sequence '{raw_sequence}'.",
                    "stop_times.txt"
                ))
                sequence = None
            if sequence is not None and trip_id:
                if sequence in sequence_seen[trip_id]:
                    findings.append(_new_finding(
                        "error", "duplicate_stop_sequence",
                        f"Trip '{trip_id}' repeats stop_sequence {sequence}.",
                        "stop_times.txt"
                    ))
                if trip_id in last_sequence and sequence <= last_sequence[trip_id]:
                    findings.append(_new_finding(
                        "error", "unordered_stop_sequence",
                        f"Trip '{trip_id}' stop_sequence is not strictly increasing.",
                        "stop_times.txt"
                    ))
                sequence_seen[trip_id].add(sequence)
                last_sequence[trip_id] = sequence

            arrival: int | None = None
            departure: int | None = None
            for column, target in (("arrival_time", "arrival"), ("departure_time", "departure")):
                raw_time = _clean(row.get(column))
                try:
                    parsed_time = _parse_time(raw_time)
                except ValueError as error:
                    findings.append(_new_finding(
                        "error", "invalid_stop_time",
                        f"Row {row_number} {column} '{raw_time}' {error}.",
                        "stop_times.txt"
                    ))
                    parsed_time = None
                if target == "arrival":
                    arrival = parsed_time
                else:
                    departure = parsed_time

            if arrival is None and departure is None:
                findings.append(_new_finding(
                    "warning", "missing_stop_time",
                    f"Row {row_number} has neither arrival_time nor departure_time.",
                    "stop_times.txt"
                ))
            if arrival is not None and departure is not None and departure < arrival:
                findings.append(_new_finding(
                    "error", "departure_before_arrival",
                    f"Row {row_number} departure_time is earlier than arrival_time.",
                    "stop_times.txt"
                ))
            current_arrival = arrival if arrival is not None else departure
            current_departure = departure if departure is not None else arrival
            if current_arrival is not None and trip_id:
                if trip_id in last_departure and current_arrival < last_departure[trip_id]:
                    findings.append(_new_finding(
                        "error", "non_monotonic_trip_time",
                        f"Trip '{trip_id}' arrives before its previous stop departure.",
                        "stop_times.txt"
                    ))
                if current_departure is not None:
                    last_departure[trip_id] = current_departure

        for filename in ("transfers.txt", "frequencies.txt"):
            path = root / filename
            if path.exists() and path.is_file():
                _, rows = _read_csv(path, filename, findings)
                if rows:
                    findings.append(_new_finding(
                        "warning", "unsupported_runtime_table",
                        f"{filename} contains {len(rows)} row(s); the current ATLAS GTFS "
                        f"loader rejects non-empty {filename}.",
                        filename
                    ))

    counts = {
        "agencies": len(tables.get("agency.txt", [])),
        "stops": len(tables.get("stops.txt", [])),
        "routes": len(tables.get("routes.txt", [])),
        "trips": len(tables.get("trips.txt", [])),
        "stop_times": len(tables.get("stop_times.txt", [])),
        "calendar_services": len(tables.get("calendar.txt", [])),
        "calendar_date_exceptions": len(tables.get("calendar_dates.txt", [])),
    }
    error_count = sum(item["severity"] == "error" for item in findings)
    warning_count = sum(item["severity"] == "warning" for item in findings)
    status = "fail" if error_count else ("warn" if warning_count else "pass")
    return {
        "schema_version": "1.0",
        "feed_directory": str(root),
        "status": status,
        "summary": {
            "errors": error_count,
            "warnings": warning_count,
            "findings": len(findings),
        },
        "counts": counts,
        "runtime_compatibility": {
            "supports_multiple_agency_timezones": False,
            "supports_non_empty_transfers_txt": False,
            "supports_non_empty_frequencies_txt": False,
        },
        "findings": findings,
    }


def _render_text(report: dict[str, Any]) -> str:
    summary = report["summary"]
    lines = [
        f"ATLAS GTFS preflight audit: {report['status'].upper()}",
        f"Feed: {report['feed_directory']}",
        (
            f"Tables: {report['counts']['stops']} stops, "
            f"{report['counts']['routes']} routes, {report['counts']['trips']} trips, "
            f"{report['counts']['stop_times']} stop times"
        ),
        f"Findings: {summary['errors']} error(s), {summary['warnings']} warning(s)",
    ]
    for finding in report["findings"]:
        location = f" [{finding['file']}]" if finding.get("file") else ""
        lines.append(
            f"{finding['severity'].upper()} {finding['code']}{location}: {finding['message']}"
        )
    lines.append("No feed files were modified.")
    return "\n".join(lines)


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Run a read-only ATLAS-oriented quality audit on an unpacked GTFS Schedule feed."
    )
    parser.add_argument("--feed", required=True, type=Path, help="Unpacked GTFS feed directory")
    parser.add_argument("--json", action="store_true", help="Write the full report as JSON")
    parser.add_argument(
        "--strict", action="store_true",
        help="Return a non-zero status when any warning is present"
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    report = audit_feed(args.feed)
    if args.json:
        print(json.dumps(report, indent=2, sort_keys=True))
    else:
        print(_render_text(report))
    if report["summary"]["errors"]:
        return 2
    if args.strict and report["summary"]["warnings"]:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
