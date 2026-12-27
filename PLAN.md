# ATLAS implementation plan

## Definition of done

- [x] Preserve the original repository state on backup-before-agent.
- [x] Implement a reusable C++17 sample transit graph and route planner.
- [x] Add validation, capacity filters, transfer limits, line exclusions, and service activation.
- [x] Add CLI commands and a Python launcher.
- [x] Add standard GTFS Schedule directory ingestion.
- [x] Validate core GTFS files, table columns, identifiers, service calendars, date exceptions, and stop-time order.
- [x] Add service-date-aware earliest-arrival routing.
- [x] Support minimum transfer times, maximum changes, blocked stops, avoided routes, and conservative wheelchair filtering.
- [x] Support GTFS times beyond 24:00:00.
- [x] Add a bounded GTFS-Realtime Protocol Buffers parser for FULL_DATASET feeds.
- [x] Apply scheduled-trip cancellations, independent arrival/departure delays, skipped stops, and basic unbounded NO_SERVICE route/stop/trip alerts.
- [x] Reject unsupported trip/stop relationships and absolute-time predictions rather than misapplying them.
- [x] Enforce realtime feed timestamp freshness and reject undated trip-instance updates by default.
- [x] Add HTTPS-only Schedule/Realtime feed acquisition with optional SHA-256 pinning, same-origin redirects, root-table checks, safe ZIP extraction, and non-overwrite behavior.
- [x] Review and document candidate Lucknow/India GTFS data sources and their reuse/licence limits.
- [x] Add native and Python tests plus self-contained GTFS and realtime fixtures.
- [x] Add cross-platform CI and a Linux Docker build check.
- [x] Document data limits, feed acquisition, operations, setup, architecture, and troubleshooting.
- [x] Add a read-only GTFS preflight auditor with structured JSON output, referential-integrity checks, coordinate/calendar/time validation, resource limits, and runtime-compatibility warnings.
- [ ] Add standards-complete interpretation of transfers.txt, including inter-stop footpaths, transfer types, and trip-specific rules.
- [ ] Add frequency-based service (frequencies.txt exact_times=0 and exact_times=1) with clearly defined wait-time semantics.
- [ ] Add timezone-safe evaluation of time-bounded alerts and absolute realtime event timestamps.
- [ ] Add broader alert selector mapping, service alert explanations, vehicle positions, occupancy, trip modifications, and added/replacement trips.
- [ ] Add agency-level source provenance, feed polling/scheduling, durable snapshots, metrics, alerting, and monitoring.
- [ ] Add a real agency feed only after source, reuse permission, update cadence, and operational owner are verified.
- [ ] Complete full GTFS Schedule and GTFS-Realtime conformance testing before passenger-facing production use.

## Prioritized milestones

1. **Routing core:** reusable graph, validation, sample route planner.
2. **GTFS timetable:** static feed ingestion, calendars, earliest-arrival routing, and accessibility constraints.
3. **Realtime disruption overlay:** cancellations, independent relative delays, skipped stops, and narrowly scoped NO_SERVICE alerts.
4. **Feed acquisition:** protected HTTPS download, bounded file sizes, integrity checks, safe archive extraction.
5. **Quality gates:** CI, fixture coverage, malformed-input checks, read-only feed audit, container build.
6. **Production boundary:** complete standards coverage, agency-approved feeds, timezone handling, observability, security review, and operational acceptance.

## Decisions

- Retain C++17 and the standard library to avoid adding a runtime dependency.
- Keep feed auditing as a separate, read-only Python standard-library utility; report ATLAS-specific compatibility limits and do not claim full GTFS conformance.
- Require an extracted GTFS directory for routing; the Python acquisition utility can download and safely extract a Schedule ZIP.
- Require all agencies in one loaded feed to share one agency timezone.
- Reject non-empty transfers.txt and frequencies.txt until their full semantics are implemented.
- Apply only relative realtime delays to scheduled trips; preserve arrival and departure delay values separately.
- Apply only unbounded NO_SERVICE alerts with one route, stop, or scheduled-trip selector. Skip time-bounded and complex selectors until they can be evaluated safely.
- Reject differential realtime feeds and unsupported trip relationships.
- Ignore trip updates without start_date unless an explicit provider-trust override is supplied.
- Read optional HTTP Authorization only from the ATLAS_GTFS_AUTHORIZATION environment variable.
- Do not include live vehicle-control or dispatch functions in this advisory route-planning repository.
