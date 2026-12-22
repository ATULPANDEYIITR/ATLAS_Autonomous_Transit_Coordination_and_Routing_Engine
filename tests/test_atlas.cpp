#include "atlas/network.hpp"
#include "atlas/gtfs.hpp"
#include "atlas/gtfs_realtime.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {
int failures = 0;

void check(bool condition, const std::string& name) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << '\n';
    } else {
        std::cout << "PASS: " << name << '\n';
    }
}

template <typename Function>
void check_throws(Function function, const std::string& name) {
    try {
        function();
        check(false, name);
    } catch (const std::exception&) {
        check(true, name);
    }
}

void varint(std::vector<std::uint8_t>& out, std::uint64_t value) {
    while (value > 0x7FU) {
        out.push_back(static_cast<std::uint8_t>((value & 0x7FU) | 0x80U));
        value >>= 7U;
    }
    out.push_back(static_cast<std::uint8_t>(value));
}

void field_varint(std::vector<std::uint8_t>& out, std::uint32_t number, std::uint64_t value) {
    varint(out, static_cast<std::uint64_t>(number) << 3U);
    varint(out, value);
}

void field_bytes(std::vector<std::uint8_t>& out, std::uint32_t number,
                 const std::vector<std::uint8_t>& bytes) {
    varint(out, (static_cast<std::uint64_t>(number) << 3U) | 2U);
    varint(out, bytes.size());
    out.insert(out.end(), bytes.begin(), bytes.end());
}

void field_string(std::vector<std::uint8_t>& out, std::uint32_t number,
                  const std::string& value) {
    field_bytes(out, number, std::vector<std::uint8_t>(value.begin(), value.end()));
}

std::vector<std::uint8_t> realtime_feed(const std::string& trip_id,
                                        bool cancelled,
                                        std::uint32_t sequence = 0,
                                        int delay = 0,
                                        int trip_relationship = -1,
                                        int stop_relationship = -1,
                                        bool include_start_date = true) {
    std::vector<std::uint8_t> header;
    field_string(header, 1, "2.0");
    field_varint(header, 2, 0);
    field_varint(header, 3, 1797940000);

    std::vector<std::uint8_t> descriptor;
    field_string(descriptor, 1, trip_id);
    if (include_start_date) field_string(descriptor, 3, "20261222");
    if (cancelled) field_varint(descriptor, 4, 3);
    else if (trip_relationship >= 0)
        field_varint(descriptor, 4, static_cast<std::uint64_t>(trip_relationship));

    std::vector<std::uint8_t> trip_update;
    field_bytes(trip_update, 1, descriptor);
    if (sequence != 0) {
        std::vector<std::uint8_t> event;
        field_varint(event, 1, static_cast<std::uint32_t>(delay));
        std::vector<std::uint8_t> stop_update;
        field_varint(stop_update, 1, sequence);
        if (stop_relationship >= 0)
            field_varint(stop_update, 5, static_cast<std::uint64_t>(stop_relationship));
        field_bytes(stop_update, 3, event);
        field_bytes(trip_update, 2, stop_update);
    }

    std::vector<std::uint8_t> entity;
    field_string(entity, 1, "entity-1");
    field_bytes(entity, 3, trip_update);

    std::vector<std::uint8_t> feed;
    field_bytes(feed, 1, header);
    field_bytes(feed, 2, entity);
    return feed;
}

std::vector<std::uint8_t> realtime_trip_delay_feed(const std::string& trip_id, int delay) {
    std::vector<std::uint8_t> header;
    field_string(header, 1, "2.0");
    field_varint(header, 2, 0);
    field_varint(header, 3, 1797940000);

    std::vector<std::uint8_t> descriptor;
    field_string(descriptor, 1, trip_id);
    field_string(descriptor, 3, "20261222");

    std::vector<std::uint8_t> trip_update;
    field_bytes(trip_update, 1, descriptor);
    field_varint(trip_update, 5, static_cast<std::uint32_t>(delay));

    std::vector<std::uint8_t> entity;
    field_string(entity, 1, "trip-delay-only");
    field_bytes(entity, 3, trip_update);

    std::vector<std::uint8_t> feed;
    field_bytes(feed, 1, header);
    field_bytes(feed, 2, entity);
    return feed;
}

std::vector<std::uint8_t> realtime_two_event_feed(const std::string& trip_id,
                                                   std::uint32_t sequence,
                                                   int arrival_delay,
                                                   int departure_delay) {
    std::vector<std::uint8_t> header;
    field_string(header, 1, "2.0");
    field_varint(header, 2, 0);
    field_varint(header, 3, 1797940000);

    std::vector<std::uint8_t> descriptor;
    field_string(descriptor, 1, trip_id);
    field_string(descriptor, 3, "20261222");

    std::vector<std::uint8_t> arrival;
    field_varint(arrival, 1, static_cast<std::uint32_t>(arrival_delay));
    std::vector<std::uint8_t> departure;
    field_varint(departure, 1, static_cast<std::uint32_t>(departure_delay));

    std::vector<std::uint8_t> stop_update;
    field_varint(stop_update, 1, sequence);
    field_bytes(stop_update, 2, arrival);
    field_bytes(stop_update, 3, departure);

    std::vector<std::uint8_t> trip_update;
    field_bytes(trip_update, 1, descriptor);
    field_bytes(trip_update, 2, stop_update);

    std::vector<std::uint8_t> entity;
    field_string(entity, 1, "two-event-update");
    field_bytes(entity, 3, trip_update);

    std::vector<std::uint8_t> feed;
    field_bytes(feed, 1, header);
    field_bytes(feed, 2, entity);
    return feed;
}

std::vector<std::uint8_t> realtime_alert_feed(const std::string& selector_kind,
                                              const std::string& id,
                                              const std::string& date = "",
                                              bool timed = false) {
    std::vector<std::uint8_t> header;
    field_string(header, 1, "2.0");
    field_varint(header, 2, 0);
    field_varint(header, 3, 1797940000);

    std::vector<std::uint8_t> selector;
    if (selector_kind == "route") {
        field_string(selector, 2, id);
    } else if (selector_kind == "stop") {
        field_string(selector, 5, id);
    } else if (selector_kind == "trip") {
        std::vector<std::uint8_t> descriptor;
        field_string(descriptor, 1, id);
        if (!date.empty()) field_string(descriptor, 3, date);
        field_bytes(selector, 4, descriptor);
    }

    std::vector<std::uint8_t> alert;
    if (timed) {
        std::vector<std::uint8_t> period;
        field_varint(period, 1, 1797940000);
        field_varint(period, 2, 1797943600);
        field_bytes(alert, 1, period);
    }
    field_bytes(alert, 5, selector);
    field_varint(alert, 7, 1);

    std::vector<std::uint8_t> entity;
    field_string(entity, 1, "alert-1");
    field_bytes(entity, 5, alert);

    std::vector<std::uint8_t> feed;
    field_bytes(feed, 1, header);
    field_bytes(feed, 2, entity);
    return feed;
}

}  // namespace

int main() {
    const auto network = atlas::sample_network();
    const auto fastest = network.plan("Central", "Airport");
    check(fastest.total_travel_minutes == 31, "sample network fastest journey");
    check(fastest.transfers == 1, "sample network transfer count");
    check(fastest.legs.size() == 3, "sample network journey reconstruction");

    atlas::RouteOptions excluded;
    excluded.avoided_lines.insert("Blue Metro");
    const auto alternative = network.plan("Central", "Airport", excluded);
    check(alternative.legs.front().line == "Route 12 Bus", "sample network avoided-line constraint");

    atlas::RouteOptions no_transfers;
    no_transfers.max_transfers = 0;
    check(network.plan("Central", "Market", no_transfers).transfers == 0,
          "sample network maximum transfer constraint");
    check(network.plan("Central", "Central").legs.empty(), "sample network same-stop journey");
    check_throws([&] { network.plan("Unknown", "Airport"); }, "sample unknown origin validation");
    check_throws([&] { network.plan("Central", "Unknown"); }, "sample unknown destination validation");

    auto closed = atlas::sample_network();
    closed.set_line_active("Blue Metro", false);
    check_throws([&] { closed.set_line_active("Missing Line", false); }, "sample unknown line validation");

    const std::filesystem::path fixture("tests/fixtures/gtfs_small");
    auto feed = atlas::GtfsFeed::load(fixture);
    const auto stats = feed.stats();
    check(stats.stops == 4 && stats.routes == 2 && stats.trips == 3,
          "GTFS feed statistics");
    check(stats.stop_times == 8 && stats.services == 1,
          "GTFS timetable and service statistics");
    check(stats.agency_timezone == "Asia/Kolkata", "GTFS agency timezone");
    check(feed.service_active("WK", "20261222"), "weekday calendar service");
    check(!feed.service_active("WK", "20261224"), "calendar_dates removes a weekday service");
    check(feed.service_active("WK", "20261226"), "calendar_dates adds a Saturday service");
    check(!feed.service_active("WK", "20261227"), "weekly calendar excludes Sunday");

    atlas::GtfsRouteOptions options;
    options.service_date = "20261222";
    options.departure_seconds = atlas::gtfs_detail::parse_gtfs_time("08:00:00", "test");
    options.minimum_transfer_seconds = 120;
    const auto journey = feed.plan("A", "D", options);
    check(journey.arrival_seconds == 8 * 3600 + 25 * 60,
          "GTFS timetable finds earliest arrival across a transfer");
    check(journey.transfers == 1 && journey.legs.size() == 2,
          "GTFS timetable reconstructs transfer legs");
    check(journey.legs.front().trip_id == "T1" && journey.legs.back().trip_id == "T2",
          "GTFS timetable selects the expected trips");

    auto wheelchair_options = options;
    wheelchair_options.require_wheelchair_accessible = true;
    const auto accessible_journey = feed.plan("A", "D", wheelchair_options);
    check(accessible_journey.arrival_seconds == 8 * 3600 + 25 * 60,
          "GTFS wheelchair filter keeps confirmed accessible trips");

    options.minimum_transfer_seconds = 360;
    const auto missed_connection = feed.plan("A", "D", options);
    check(missed_connection.arrival_seconds == 8 * 3600 + 30 * 60 &&
          missed_connection.transfers == 0,
          "GTFS planner respects minimum connection time");

    options.minimum_transfer_seconds = 120;
    options.service_date = "20261224";
    check_throws([&] { feed.plan("A", "D", options); },
                 "GTFS no-service date returns no journey");
    check_throws([&] {
        auto invalid = options;
        invalid.service_date = "20260230";
        feed.plan("A", "D", invalid);
    }, "GTFS invalid service date rejected");
    check_throws([&] {
        auto invalid = options;
        invalid.departure_seconds = -1;
        invalid.service_date = "20261222";
        feed.plan("A", "D", invalid);
    }, "GTFS negative departure time rejected");

    options.service_date = "20261222";
    check(atlas::gtfs_detail::parse_gtfs_time("25:10:00", "test") == 25 * 3600 + 600,
          "GTFS extended service-day time supports after-midnight service");

    auto cancelled_feed = atlas::GtfsFeed::load(fixture);
    const auto cancelled_bytes = realtime_feed("T2", true);
    const auto cancelled_update = [&]() {
        const auto path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_cancel.pb";
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(cancelled_bytes.data()),
                  static_cast<std::streamsize>(cancelled_bytes.size()));
        out.close();
        return path;
    }();
    const auto cancelled_rt = atlas::parse_gtfs_realtime(cancelled_update);
    const auto cancel_summary = atlas::apply_gtfs_realtime(cancelled_feed, cancelled_rt, "20261222");
    std::filesystem::remove(cancelled_update);
    check(cancel_summary.cancelled_trips == 1, "GTFS-Realtime cancelled trip is applied");

    auto undated_feed = atlas::GtfsFeed::load(fixture);
    const auto undated_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_undated.pb";
    const auto undated_bytes = realtime_feed("T2", true, 0, 0, -1, -1, false);
    {
        std::ofstream out(undated_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(undated_bytes.data()),
                  static_cast<std::streamsize>(undated_bytes.size()));
    }
    const auto undated_rt = atlas::parse_gtfs_realtime(undated_path);
    std::filesystem::remove(undated_path);
    const auto undated_result = atlas::apply_gtfs_realtime(
        undated_feed, undated_rt, "20261222");
    check(undated_result.undated_updates_ignored == 1 &&
          !undated_feed.plan("A", "D", options).legs.empty(),
          "undated trip updates are ignored unless explicitly permitted");

    auto trip_delay_feed = atlas::GtfsFeed::load(fixture);
    const auto trip_delay_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_trip_delay.pb";
    const auto trip_delay_bytes = realtime_trip_delay_feed("T2", 600);
    {
        std::ofstream out(trip_delay_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(trip_delay_bytes.data()),
                  static_cast<std::streamsize>(trip_delay_bytes.size()));
    }
    const auto trip_delay_rt = atlas::parse_gtfs_realtime(trip_delay_path);
    std::filesystem::remove(trip_delay_path);
    const auto trip_delay_summary = atlas::apply_gtfs_realtime(
        trip_delay_feed, trip_delay_rt, "20261222");
    check(trip_delay_summary.applied_trips == 1 &&
          trip_delay_feed.plan("A", "D", options).arrival_seconds == 8 * 3600 + 30 * 60,
          "trip-level realtime delay without stop updates is applied");
    const auto after_cancel = cancelled_feed.plan("A", "D", options);
    check(after_cancel.arrival_seconds == 8 * 3600 + 30 * 60 && after_cancel.transfers == 0,
          "cancelled trip is excluded from journey planning");
    check_throws([&] { cancelled_feed.plan("A", "D", wheelchair_options); },
                 "cancelled service is not used for accessible planning");

    auto unsupported_feed = atlas::GtfsFeed::load(fixture);
    const auto unsupported_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_unsupported.pb";
    const auto unsupported_bytes = realtime_feed("T2", false, 0, 0, 1);
    {
        std::ofstream out(unsupported_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(unsupported_bytes.data()),
                  static_cast<std::streamsize>(unsupported_bytes.size()));
    }
    const auto unsupported_rt = atlas::parse_gtfs_realtime(unsupported_path);
    std::filesystem::remove(unsupported_path);
    const auto unsupported_summary = atlas::apply_gtfs_realtime(
        unsupported_feed, unsupported_rt, "20261222");
    check(unsupported_rt.unsupported_trip_descriptors == 1 &&
          unsupported_summary.ignored_updates == 1,
          "unsupported added/frequency trip descriptors are not misapplied");

    auto unsupported_stop_feed = atlas::GtfsFeed::load(fixture);
    const auto unsupported_stop_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_unscheduled.pb";
    const auto unsupported_stop_bytes = realtime_feed("T2", false, 1, 300, -1, 3);
    {
        std::ofstream out(unsupported_stop_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(unsupported_stop_bytes.data()),
                  static_cast<std::streamsize>(unsupported_stop_bytes.size()));
    }
    const auto unsupported_stop_rt = atlas::parse_gtfs_realtime(unsupported_stop_path);
    std::filesystem::remove(unsupported_stop_path);
    const auto unsupported_stop_summary = atlas::apply_gtfs_realtime(
        unsupported_stop_feed, unsupported_stop_rt, "20261222");
    check(unsupported_stop_rt.unsupported_stop_updates == 1 &&
          unsupported_stop_summary.ignored_updates == 1,
          "unsupported frequency stop relationships are not misapplied");

    const auto route_alert_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_route_alert.pb";
    const auto route_alert_bytes = realtime_alert_feed("route", "R2");
    {
        std::ofstream out(route_alert_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(route_alert_bytes.data()),
                  static_cast<std::streamsize>(route_alert_bytes.size()));
    }
    const auto route_alerts = atlas::parse_gtfs_realtime(route_alert_path);
    std::filesystem::remove(route_alert_path);
    check(route_alerts.no_service_alerts == 1 &&
          route_alerts.no_service_route_ids.count("R2") == 1,
          "GTFS-Realtime NO_SERVICE route alert is parsed");
    auto alert_options = options;
    alert_options.avoided_route_ids.insert(route_alerts.no_service_route_ids.begin(),
                                            route_alerts.no_service_route_ids.end());
    const auto after_route_alert = feed.plan("A", "D", alert_options);
    check(after_route_alert.arrival_seconds == 8 * 3600 + 30 * 60,
          "NO_SERVICE route alert changes the selected journey");

    const auto trip_alert_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_trip_alert.pb";
    const auto trip_alert_bytes = realtime_alert_feed("trip", "T2", "20261222");
    {
        std::ofstream out(trip_alert_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(trip_alert_bytes.data()),
                  static_cast<std::streamsize>(trip_alert_bytes.size()));
    }
    const auto trip_alerts = atlas::parse_gtfs_realtime(trip_alert_path);
    std::filesystem::remove(trip_alert_path);
    auto trip_alert_options = options;
    for (const auto& trip : trip_alerts.no_service_trip_instances) {
        if (trip.second.empty() || trip.second == options.service_date)
            trip_alert_options.blocked_trip_ids.insert(trip.first);
    }
    check(trip_alerts.no_service_trip_instances.size() == 1 &&
          feed.plan("A", "D", trip_alert_options).arrival_seconds == 8 * 3600 + 30 * 60,
          "NO_SERVICE trip alert is applied only to its selected trip");

    const auto stop_alert_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_stop_alert.pb";
    const auto stop_alert_bytes = realtime_alert_feed("stop", "B");
    {
        std::ofstream out(stop_alert_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(stop_alert_bytes.data()),
                  static_cast<std::streamsize>(stop_alert_bytes.size()));
    }
    const auto stop_alerts = atlas::parse_gtfs_realtime(stop_alert_path);
    std::filesystem::remove(stop_alert_path);
    auto stop_alert_options = options;
    stop_alert_options.blocked_stop_ids.insert(stop_alerts.no_service_stop_ids.begin(),
                                                stop_alerts.no_service_stop_ids.end());
    check(stop_alerts.no_service_stop_ids.count("B") == 1 &&
          feed.plan("A", "D", stop_alert_options).arrival_seconds == 8 * 3600 + 30 * 60,
          "NO_SERVICE stop alert blocks the affected stop");

    const auto timed_alert_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_timed_alert.pb";
    const auto timed_alert_bytes = realtime_alert_feed("route", "R2", "", true);
    {
        std::ofstream out(timed_alert_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(timed_alert_bytes.data()),
                  static_cast<std::streamsize>(timed_alert_bytes.size()));
    }
    const auto timed_alerts = atlas::parse_gtfs_realtime(timed_alert_path);
    std::filesystem::remove(timed_alert_path);
    check(timed_alerts.unsupported_time_bounded_alerts == 1 &&
          timed_alerts.no_service_route_ids.empty(),
          "time-bounded alerts are reported but not applied without timezone conversion");

    auto delayed_feed = atlas::GtfsFeed::load(fixture);
    const auto delayed_bytes = realtime_feed("T2", false, 1, 600);
    const auto delayed_update = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_delay.pb";
    {
        std::ofstream out(delayed_update, std::ios::binary);
        out.write(reinterpret_cast<const char*>(delayed_bytes.data()),
                  static_cast<std::streamsize>(delayed_bytes.size()));
    }
    const auto delayed_rt = atlas::parse_gtfs_realtime(delayed_update);
    const auto delay_summary = atlas::apply_gtfs_realtime(delayed_feed, delayed_rt, "20261222");
    std::filesystem::remove(delayed_update);
    check(delay_summary.delayed_stops == 1, "GTFS-Realtime stop delay is applied");
    const auto after_delay = delayed_feed.plan("A", "D", options);

    auto two_event_feed = atlas::GtfsFeed::load(fixture);
    const auto two_event_path = std::filesystem::temp_directory_path() / "atlas_gtfs_rt_two_events.pb";
    const auto two_event_bytes = realtime_two_event_feed("T1", 2, 120, 600);
    {
        std::ofstream out(two_event_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(two_event_bytes.data()),
                  static_cast<std::streamsize>(two_event_bytes.size()));
    }
    const auto two_event_rt = atlas::parse_gtfs_realtime(two_event_path);
    std::filesystem::remove(two_event_path);
    atlas::apply_gtfs_realtime(two_event_feed, two_event_rt, "20261222");
    const auto arrival_prediction = two_event_feed.plan("A", "B", options);
    const auto departure_prediction = two_event_feed.plan("B", "C", options);
    check(arrival_prediction.arrival_seconds == 8 * 3600 + 12 * 60,
          "GTFS-Realtime arrival delay is kept distinct from departure delay");
    check(departure_prediction.legs.front().departure_seconds == 8 * 3600 + 21 * 60 &&
          departure_prediction.arrival_seconds == 8 * 3600 + 30 * 60,
          "GTFS-Realtime departure delay propagates to later stops");
    check(after_delay.arrival_seconds == 8 * 3600 + 30 * 60 && after_delay.transfers == 0,
          "delayed connection changes the selected journey");
    const auto delayed_accessible = delayed_feed.plan("A", "D", wheelchair_options);
    check(delayed_accessible.arrival_seconds == 8 * 3600 + 35 * 60,
          "wheelchair planning uses the delayed accessible trip instead of an inaccessible trip");
    check(feed.stops().at("B").name == "Museum, North",
          "GTFS CSV parser preserves quoted commas in names");

    check_throws([&] {
        const std::vector<std::uint8_t> malformed{0x0A, 0x05, 0x01};
        (void)atlas::gtfs_realtime_detail::parse_fields(malformed);
    }, "malformed GTFS-Realtime protobuf is rejected");

    if (failures != 0) {
        std::cerr << failures << " assertion(s) failed.\n";
        return EXIT_FAILURE;
    }
    std::cout << "All ATLAS tests passed.\n";
    return EXIT_SUCCESS;
}
