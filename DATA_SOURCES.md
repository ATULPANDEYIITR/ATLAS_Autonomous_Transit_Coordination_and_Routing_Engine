# Transit data sources and provenance

**Review date:** 2026-12-22

ATLAS does not bundle or automatically download a real transit operator feed. The repository contains only a synthetic test fixture. A third-party feed can be technically valid GTFS and still have unclear reuse rights, stale schedule information, or no operational endorsement. Verify the publisher, applicable terms, attribution, update cadence, and intended use before using a feed with passengers or a public service.

## Sources reviewed

### Lucknow City Transport Services Limited

The [official Lucknow City Bus timetable page](https://citybus.upgov.net/time-table) publishes route-wise departure windows and headways. It identifies Lucknow City Transport Services Limited as the operator. The page reviewed for this project is a human-readable timetable page; it did not provide a direct GTFS Schedule ZIP or a public GTFS-Realtime endpoint. ATLAS therefore does not scrape it or infer a complete stop-time dataset from the displayed timetable.

### Mobility Database

The [Mobility Database FAQ](https://mobilitydatabase.org/faq) describes a catalog of GTFS, GTFS-Realtime, and GBFS sources, with feed updates checked daily. Its FAQ says users can browse/download feeds, while use of the API requires an account. The existence of a catalog entry does not grant a blanket licence to every underlying feed; source-specific terms must be checked.

### Community India GTFS catalogue

The [reclaimchennai/India_GTFS catalogue](https://github.com/reclaimchennai/India_GTFS) lists a Lucknow bus feed described as derived from Chalo's public scheduler, with the catalogue recording **no licence stated**. It lists a Lucknow Metro feed built from operator timetable/headway information and OpenStreetMap station/track data, with ODbL identified for the OpenStreetMap-derived geometry. The catalogue itself instructs users to check each source before commercial use where no licence is stated.

These are useful discovery leads, not operator-published endorsements or blanket permissions to redistribute, modify, or use the data operationally. The Lucknow bus feed is not copied into this repository because its listed licence is not stated. The Lucknow Metro feed is not copied into this repository because its derivation and ODbL attribution/share-alike implications need to be evaluated against the repository's existing no-license-change constraint and the intended data distribution.

## Acceptance checklist before adding a real feed

- Obtain the actual feed from the transit operator or a source whose distribution rights are documented.
- Record the original publisher, feed URL, retrieval date, checksum, licence, attribution requirements, and modification history.
- Confirm whether commercial/public redistribution and schedule-derived transformations are permitted.
- Run a current GTFS validator and review all warnings, not just ATLAS's core loader checks.
- Confirm service dates, time zone, calendars, stops, routes, and IDs with the operator.
- Confirm the GTFS-Realtime endpoint, authentication, publication cadence, timestamp semantics, and allowed retention.
- Keep credentials in a protected secret store or process environment, never in source control.
- Do not use an inferred or stale feed for passenger-facing decisions until an operator validates it.

## Operational boundary

ATLAS is an advisory journey planner. Feed loading does not establish service availability, actual vehicle position, capacity, accessibility pathways, or permission to issue dispatch instructions. Vehicle control remains outside the project.
