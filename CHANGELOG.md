# Changelog

All notable project changes are recorded here.

## [1.2.0] - Unreleased

### Added
- Read-only GTFS preflight audit CLI with human-readable and versioned JSON reports.
- Cross-table checks for duplicate identifiers and stop, route, trip, and service references.
- Coordinate bounds, calendar values/date exceptions, stop-time sequence, and journey-time chronology checks.
- Explicit warnings for non-empty transfers.txt and frequencies.txt, which the current routing loader does not support.
- Resource limits for audit input tables and row counts.
- Nine isolated Python regression tests for valid/invalid feeds, structured output, strict mode, extended service-day times, and non-mutation.

### Changed
- CI syntax validation now includes the feed audit tool.
- CMake project version advanced to 1.2.0.

## [1.1.0] - 2026-12-22

### Added
- Unpacked GTFS Schedule loading for stops, routes, trips, stop times, agency timezone, weekly calendars, and date exceptions.
- Service-date-aware earliest-arrival timetable planning.
- GTFS extended service-day times above 24:00:00.
- Transfer-time and maximum-transfer constraints, route/stop exclusions, and wheelchair-accessibility filtering.
- GTFS-Realtime Protocol Buffers parsing for FULL_DATASET trip updates, scheduled-trip cancellations, relative delays, and skipped stops.
- Realtime timestamp freshness checks and explicit refusal of stale or untimestamped feeds by default.
- Undated TripUpdate instances are ignored by default to prevent cross-service-date application, with an explicit provider-trust override.
- HTTPS-only feed downloader for Schedule ZIP and Realtime Protocol Buffers files, with same-origin HTTPS redirect enforcement, bounded download sizes, optional SHA-256 pinning, safe Schedule ZIP extraction, and refusal to overwrite existing files.
- Self-contained GTFS fixture and routing/realtime test cases.
- Python unit tests for HTTPS URL validation, Schedule ZIP validation, root-level GTFS table requirements, safe extraction, non-overwrite behavior, and redirect policy.
- Data-source and licence review documenting why no third-party operator feed is bundled.
- Installation of public C++ headers through CMake.

### Changed
- CMake project version updated to 1.1.0.
- README, implementation plan, and CI documentation expanded to cover real feed usage and current limitations.

### Limitations
- Non-empty transfers.txt and frequencies.txt are rejected until their semantics are implemented.
- Trip updates without start_date are ignored by default; callers must explicitly trust the publisher before overriding.
- Trip-level delay-only updates are supported; malformed trip dates are ignored.
- Time-bounded and complex-selector alerts, absolute-time realtime updates, vehicle positions, occupancy updates, differential feeds, and added/replacement trips are not applied.
- No real agency feed or live web service is bundled.

## [1.0.0] - 2026-12-22

### Added
- C++17 transit graph and multi-line route planner.
- Capacity-aware route filtering, transfer limits and penalties, avoided lines, and service activation controls.
- CLI commands for route planning, stop listing, and a working demonstration.
- Native unit tests and CMake build, test, and install targets.
- Optional Python launcher.
- Linux and Windows GitHub Actions workflow.
- Initial documentation and multi-stage Dockerfile.
