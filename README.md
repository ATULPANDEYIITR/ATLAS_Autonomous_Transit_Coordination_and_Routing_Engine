# ATLAS: Autonomous Transit Coordination and Routing Engine

ATLAS is a C++17 transit journey-planning engine and command-line application. It supports a built-in demonstration network, standard GTFS Schedule feed directories, and a bounded subset of GTFS-Realtime trip updates.

> **Operational boundary:** ATLAS is an advisory journey planner. It does not control vehicles, dispatch services, sell tickets, guarantee seat availability, or issue safety-critical instructions. A feed being parseable does not establish that it is authoritative or current. Use only agency-approved data and operational procedures.

## Capabilities

### Sample-network mode

- Multi-line route planning with transfer penalties.
- Passenger-capacity filtering and line exclusions.
- Active/inactive service lines.
- Input validation and infeasible-route handling.

### GTFS Schedule mode

- Load an unpacked GTFS Schedule directory.
- Validate required core tables and foreign-key references.
- Read stops, routes, trips, stop times, weekly service calendars, and calendar-date exceptions.
- Plan earliest-arrival journeys from a requested service date and departure time.
- Apply minimum interchange time and maximum vehicle changes.
- Exclude selected route IDs or stops.
- Require stops and trips to be explicitly marked wheelchair-accessible.
- Support GTFS service times later than 24:00:00.

### GTFS-Realtime trip-update mode

- Read a local GTFS-Realtime Protocol Buffers feed file.
- Apply trip cancellations, independent relative arrival/departure delays, skipped-stop updates, and unbounded NO_SERVICE alerts for a single route, stop, or scheduled trip.
- Require a timestamp by default and reject stale or implausibly future-dated feeds.
- Reject differential feeds rather than treating them as full datasets.

The real-time adapter is deliberately limited. Trip updates without a start_date are ignored unless the explicit override is used. Unsupported trip descriptors (including frequency-based, new, added, replacement, duplicated, and deleted trip instances) are reported and ignored. Unsupported stop-time relationships are also ignored. Only NO_SERVICE alerts with a single route, stop, or scheduled-trip selector and no active-period time range are applied. Time-bounded alerts, complex or agency-wide alert selectors, and other alert effects are reported but not applied. Absolute Unix-time stop predictions are reported but not applied because a timezone-safe conversion has not been implemented. Vehicle positions, service alerts, added/replacement trips, trip modifications, occupancy updates, and differential updates are not applied. Non-trip entities are counted as ignored. Do not infer that an ignored entity has no operational impact.

## Requirements

- CMake 3.20 or newer.
- GCC 10+, Clang 10+, or a current MSVC C++17 compiler.
- Python 3.10+ only for the optional launcher.
- An archive utility to extract an agency's GTFS ZIP before loading it.
- Docker is optional.

No third-party C++ runtime packages are required.

## Build

From the repository root:

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

The executable is **build/atlas** on Linux/macOS and typically **build/Release/atlas.exe** on Windows.

## Sample-network usage

~~~sh
./build/atlas demo
./build/atlas stops
./build/atlas route --from Central --to Airport
./build/atlas route --from Central --to Airport --avoid-line "Blue Metro"
~~~

The bundled sample is synthetic and is used only for demonstration and automated tests.

## Load and validate a GTFS Schedule feed

GTFS Schedule feeds are commonly distributed as ZIP archives containing text tables. Choose a new output path that does not already exist. The downloader requires the core GTFS tables to be at the ZIP root; archives that nest them under an extra directory are rejected. Extract the archive into a directory first:

~~~sh
unzip agency-gtfs.zip -d ./data/agency-feed
./build/atlas gtfs-check --feed ./data/agency-feed
~~~

The loader requires **agency.txt**, **stops.txt**, **routes.txt**, **trips.txt**, **stop_times.txt**, and at least one of **calendar.txt** or **calendar_dates.txt**. It validates core identifiers and stop-time ordering before routing.

The implementation currently supports one agency timezone per feed. Query times are interpreted in that agency's local service-day clock. A GTFS time such as **25:10:00** is accepted and means 01:10 on the calendar day after the start of that service day.

## Read-only GTFS feed preflight audit

Run an independent ATLAS-oriented quality audit before loading an agency feed:

~~~sh
python tools/audit_gtfs.py --feed ./data/agency-feed
python tools/audit_gtfs.py --feed ./data/agency-feed --json
python tools/audit_gtfs.py --feed ./data/agency-feed --json --strict > audit-report.json
~~~

The audit checks required table and column presence, duplicate identifiers, route/trip/service/stop references, stop coordinates, service-calendar values, calendar-date exceptions, stop-time sequence and chronology, and the runtime compatibility of non-empty `transfers.txt` and `frequencies.txt`. It reports row counts and structured findings without changing the source feed.

Exit codes are **0** when no errors are found, **1** when `--strict` is enabled and warnings remain, and **2** when errors are found. Warnings are allowed by default. The JSON report includes a schema version, status, counts, findings, and explicit ATLAS runtime limitations.

This is a **preflight quality audit**, not a complete GTFS Schedule conformance validator. A passing report does not establish data licensing, publisher authority, freshness, accessibility-pathway correctness, or operational suitability. ATLAS still rejects non-empty `transfers.txt` and `frequencies.txt` until those semantics are implemented.

## Secure feed acquisition

The standard-library Python downloader retrieves an agency-published Schedule ZIP or Realtime Protocol Buffers file over HTTPS. It rejects HTTP URLs, redirects to another host or to HTTP, credentials embedded in URLs, oversized responses, and mismatched optional SHA-256 digests. Schedule ZIP validation checks the required core tables. Optional extraction rejects path traversal and symbolic links and refuses to overwrite a non-empty directory.

Download and safely extract a Schedule feed:

~~~sh
python tools/fetch_gtfs.py \
  --kind schedule \
  --url "https://agency.example/path/to/gtfs.zip" \
  --output ./data/agency-gtfs.zip \
  --extract-to ./data/agency-feed
./build/atlas gtfs-check --feed ./data/agency-feed
~~~

Download a GTFS-Realtime trip-update feed:

~~~sh
python tools/fetch_gtfs.py \
  --kind realtime \
  --url "https://agency.example/path/to/trip-updates.pb" \
  --output ./data/trip-updates.pb
~~~

The downloader does not overwrite an existing output file. It requires same-host, same-port HTTPS redirects and supports publishers that require an HTTP Authorization header through the environment variable `ATLAS_GTFS_AUTHORIZATION`. Set it in the operating system environment or a protected secret store. Do not put credentials in URLs, source code, or command history. A blank example variable is listed in `.env.example`; the script does not read `.env` files automatically. No live agency URL or token is bundled in this repository.

## Plan a scheduled journey

Stop IDs, route IDs, and trip IDs are the identifiers used by GTFS. Use the stop IDs from **stops.txt**, not just the display names.

~~~sh
./build/atlas gtfs-route \
  --feed ./data/agency-feed \
  --from STOP_A \
  --to STOP_B \
  --date 20261222 \
  --at 08:15:00
~~~

Useful constraints:

~~~sh
./build/atlas gtfs-route \
  --feed ./data/agency-feed \
  --from STOP_A \
  --to STOP_B \
  --date 20261222 \
  --at 08:15:00 \
  --max-transfers 2 \
  --min-transfer-seconds 180 \
  --avoid-route ROUTE_9 \
  --block-stop STOP_C
~~~

Require confirmed wheelchair access at both endpoints and on every selected trip:

~~~sh
./build/atlas gtfs-route \
  --feed ./data/agency-feed \
  --from STOP_A \
  --to STOP_B \
  --date 20261222 \
  --at 08:15:00 \
  --wheelchair-accessible
~~~

A value of **1** in **wheelchair_boarding** and **wheelchair_accessible** is required. Missing or unknown accessibility values are not treated as accessible. This is a conservative filter, not a complete station-pathway accessibility calculation.

The planner finds an earliest-arrival itinerary in the selected service date. It includes interchange waiting in elapsed journey time. It does not currently interpret **transfers.txt** or **frequencies.txt**; when either file contains data rows, feed loading stops with an explicit unsupported-feature error rather than silently ignoring those rules. Timetable feeds that require frequency-based trips or agency-specific transfer rules are therefore not yet suitable for ATLAS routing.

## Apply a GTFS-Realtime feed

Save the agency's GTFS-Realtime trip-update feed as a binary Protocol Buffers file, then provide it to **gtfs-route**:

~~~sh
./build/atlas gtfs-route \
  --feed ./data/agency-feed \
  --from STOP_A \
  --to STOP_B \
  --date 20261222 \
  --at 08:15:00 \
  --realtime ./data/trip-updates.pb
~~~

Trip updates that omit `TripDescriptor.start_date` are ignored by default to avoid applying a same-ID update to a different service date. Only override this when the feed publisher documents that the trip identifier unambiguously identifies the service instance:

~~~sh
--allow-undated-trip-updates
~~~

The default maximum feed age is 300 seconds. Change it only to match a documented feed publication interval:

~~~sh
--max-realtime-age 600
~~~

If the provider does not publish **FeedHeader.timestamp**, ATLAS refuses the feed by default. The explicit **--allow-untimestamped-realtime** option is available only for cases where the feed producer documents another trustworthy freshness mechanism.

A stop-time update with an absolute Unix timestamp is not converted to local agency time in this release. The CLI reports how many such events were not applied. If the same event also carries a relative delay, the absolute time takes precedence and the event delay is not applied.

## Python launcher

Build the CMake target first, then:

~~~sh
python main.py demo
python main.py gtfs-check --feed ./data/agency-feed
python main.py gtfs-route --feed ./data/agency-feed --from STOP_A --to STOP_B --date 20261222 --at 08:15:00
~~~

The launcher forwards command-line arguments to the compiled executable.

## Routing and data model

The static timetable planner uses a time-dependent search over stop, previous trip, and transfer-count states. It considers trips active on the selected service date, scheduled departure and arrival times, pickup/drop-off restrictions, route exclusions, blocked stops, and the configured interchange time.

The calendar is evaluated using the weekly schedule and then overridden by **calendar_dates.txt**. GTFS times are interpreted in the agency timezone. The current implementation supports one agency timezone per feed to avoid ambiguous service-clock interpretation.

The real-time adapter supports the **FULL_DATASET** feed incrementality mode and the official GTFS-Realtime trip-update structures for scheduled trips. It does not make network requests; feed acquisition and authentication remain the responsibility of the agency-approved ingestion layer.

## C++ interfaces

- **include/atlas/network.hpp**: sample graph and capacity-aware static route planner.
- **include/atlas/gtfs.hpp**: CSV feed loader, schedule model, service calendars, and timetable route planner.
- **include/atlas/gtfs_realtime.hpp**: bounded Protocol Buffers reader and trip-update overlay.
- **TransitNetwork**: sample-graph API.
- **GtfsFeed**: GTFS Schedule loading, service checks, and route planning.
- **parse_gtfs_realtime(...)** and **apply_gtfs_realtime(...)**: file-based trip-update integration.

## Tests

The native test suite includes the synthetic sample network, a self-contained GTFS feed fixture, calendar exceptions, transfer constraints, accessible-trip filtering, trip cancellation, independent realtime arrival/departure delays, skipped stops, basic NO_SERVICE alerts, quoted CSV values, and malformed protobuf rejection. The Python test suite covers feed URL validation, GTFS ZIP structure, safe extraction, non-overwrite behavior, redirect restrictions, and the read-only GTFS preflight audit (identifiers, references, coordinates, calendars, stop-time integrity, JSON output, and strict exit handling).

~~~sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
~~~

## Container build

~~~sh
docker build -t atlas:local .
docker run --rm atlas:local demo
~~~

The container packages the CLI and does not expose a network service.

## Security and operations

- Keep agency feed files and realtime files in access-controlled locations.
- Validate the publisher and provenance of feeds outside ATLAS before loading them.
- Do not place API tokens or credentials in feed directories or command-line arguments.
- The real-time parser limits feed size to 256 MiB and validates protobuf field lengths.
- The feed downloader enforces HTTPS, same-host redirects, download and extraction size limits, optional SHA-256 verification, and safe ZIP member paths.
- ATLAS does not fetch remote feeds, open listening ports, or actuate transit equipment.
- Before production passenger use, add an authenticated and monitored feed-acquisition service, full GTFS conformance validation, supported transfer/frequency semantics, full GTFS-Realtime alert and vehicle handling, freshness monitoring, accessibility pathways, and operational acceptance tests.

## Troubleshooting

- **Missing required file:** extract the complete GTFS ZIP and check the six required core files.
- **Unknown stop ID:** use exact **stop_id** values from **stops.txt**.
- **No active service:** check **calendar.txt**, **calendar_dates.txt**, the service date, and the feed's agency timezone.
- **No feasible journey:** check pickup/drop-off types, transfer constraints, route exclusions, and blocked stops.
- **Unsupported frequency or transfer data:** this release stops rather than ignoring non-empty **frequencies.txt** or **transfers.txt**.
- **Realtime feed rejected as stale:** obtain a fresh publisher feed or use a max age aligned with its documented update interval.
- **Realtime feed has no timestamp:** verify the provider's publication guarantees before using the explicit untimestamped-feed override.
- **Absolute-time realtime events not applied:** those require a timezone-safe epoch-to-agency-local conversion that is not included yet.
- **Docker command unavailable:** use the native CMake build; Docker is optional.

## Scope boundary

ATLAS now supports static GTFS schedules and a bounded GTFS-Realtime trip-update overlay. It remains an advisory planning component, not a full production transit platform. Do not use it for live dispatch, vehicle control, or safety-critical decisions.
