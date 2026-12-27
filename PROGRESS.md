# ATLAS progress

## Current state

- Repository: ATLAS_Autonomous_Transit_Coordination_and_Routing_Engine
- Target branch: main
- Starting commit: b6c58a2fcceda5527ab21a691d6db9a887002ae3
- Backup branch: backup-before-agent points to the starting commit.
- The connected GitHub account reports admin and push permissions.
- A lightweight backup tag could not be created through the available GitHub connector actions; the exact starting commit is preserved on the backup branch.

## Completed

- Inspected all five starting files, the default branch head, recent commit history, and available issues/PRs.
- Confirmed there were no open issues, pull requests, or existing workflow files.
- Replaced the placeholder with a C++17 graph-routing engine, CLI, and optional Python launcher.
- Added native unit tests and CMake test/install targets.
- Added project plan, documentation, CI workflow, environment template, ignore rules, and Dockerfile.
- Recorded toolchain availability: CMake 3.31.6, GCC 14.2.0, Clang 17.0.0, Python 3.13.5.
- Local network DNS prevented cloning directly from GitHub; Docker is not installed in the execution environment.

## Verification completed

- GCC 14.2.0: CMake configure/build succeeded; CTest passed (15 assertions in the native test executable).
- Clang 17.0.0: CMake configure/build succeeded; CTest passed (15 assertions in the native test executable).
- Python 3.13.5: launcher passed py_compile and successfully ran the demo against the built executable.
- CLI smoke checks: demo and avoided-line route returned the expected plans.
- Secret-pattern scan of source/configuration found no credential-like assignments.
- GitHub Actions run for commit 0a07c1c923f2f33beb8565745b4322ceeded8698: Ubuntu and Windows jobs succeeded. Both checked out the committed branch, configured and built with CMake, passed CTest, and validated Python syntax.
- Docker image build succeeded in the Ubuntu CI job. The Windows job skipped the Linux-only container step.

## Pending verification

- A local fresh clone could not be created because DNS/network access to github.com is blocked in the execution container. The GitHub Actions jobs provided clean checkouts and verified the documented configure/build/test sequence.
- No real-world GTFS/GTFS-RT feed, timetable, or operations integration was present in the starter repository. Those interfaces and their data contracts must be supplied before operational transit use.
- No live web service exists or is deployed: the delivered application is a command-line engine with an optional container image.
- Docker was unavailable locally; the Dockerfile was validated by a successful GitHub Actions image build.
- The available GitHub connector cannot create lightweight tags or releases. The starting state is preserved on backup-before-agent; no release tag was created.
## Latest follow-up work

- Added independent arrival and departure delay storage and propagation for GTFS-Realtime stop events.
- Added basic no-service alert parsing for unbounded single route, stop, or scheduled-trip selectors. Time-bounded and complex selectors are counted and not applied.
- Added a conservative default that ignores trip updates without start_date; the CLI exposes an explicit override when a feed publisher guarantees instance uniqueness.
- Added an HTTPS-only GTFS fetch tool with optional environment-based Authorization, same-host HTTPS redirects, response size limits, SHA-256 pinning, and safe ZIP extraction.
- Added Python tests for URL validation, core GTFS ZIP contents, path traversal, non-empty destination refusal, and redirect behavior.
- Expanded README, PLAN, CHANGELOG, .env.example, .gitignore, and CI to include the new acquisition and realtime behavior.
- Added support for trip-level realtime delay updates without per-stop events, and reject invalid trip start dates.
- Added safe archive root-table checks, same-origin/same-port HTTPS redirect enforcement, and refusal to overwrite existing download targets.
- Added regression tests for these downloader and realtime cases.
- Reviewed candidate India/Lucknow sources and documented provenance/licensing in DATA_SOURCES.md; no third-party feed was copied into the repository because the Lucknow bus listing has no stated licence and the Metro feed's ODbL-derived content requires a separate compatibility review.
- Pending verification: CI compilation and tests for the latest C++ and Python changes.

## Follow-up implementation in progress

- Added a standard GTFS Schedule loader and timetable-aware earliest-arrival planner in include/atlas/gtfs.hpp.
- Added GTFS service-date calendar evaluation and calendar_dates exceptions.
- Added after-midnight GTFS service times, transfer minimums, route/stop filters, and conservative wheelchair-accessibility constraints.
- Added a bounded GTFS-Realtime Protocol Buffers parser for FULL_DATASET trip updates: cancellations, relative delay updates, and skipped stops.
- Added realtime feed timestamp freshness enforcement in the CLI.
- Added a self-contained small GTFS feed fixture with calendar exceptions, accessible/inaccessible trips, quoted CSV values, and realtime test messages.
- Expanded CLI commands to gtfs-check and gtfs-route, and expanded README/PLAN/CHANGELOG for the new data interfaces.
- Pending: compile and execute the new test suite through CI; fix any findings before treating this increment as complete.

## GTFS feed audit milestone

- Added tools/audit_gtfs.py as a read-only preflight utility with human-readable and JSON reports.
- Added checks for required files/columns, duplicate IDs, cross-table references, agency timezones, coordinates, route names/types, calendar dates/exceptions, stop-time sequences, and time monotonicity.
- Added explicit runtime-compatibility warnings for populated transfers.txt and frequencies.txt; the audit does not claim these features are supported by the router.
- Added bounded per-table byte and row limits and confirmed the tool does not modify feed files.
- Added nine Python regression tests; the isolated local test run passed all nine.
- Updated README, PLAN, CHANGELOG, CMake version, and CI syntax validation.
- Pending: cross-platform GitHub Actions run on the feature pull request; native C++ code was not changed in this milestone.

## Scope boundary

The bundled sample graph is synthetic. GTFS Schedule, a bounded GTFS-Realtime trip-update subset, basic unbounded NO_SERVICE alerts, and HTTPS feed acquisition are implemented. Full transfer/frequency semantics, time-bounded alerts, vehicle positions, a real agency feed, and production monitoring remain incomplete. ATLAS is an advisory planner only; do not use it for live dispatch, vehicle control, or safety-critical decisions.
