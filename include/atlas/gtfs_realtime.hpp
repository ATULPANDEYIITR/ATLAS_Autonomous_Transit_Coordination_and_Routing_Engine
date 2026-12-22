#pragma once

#include "atlas/gtfs.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace atlas {

struct GtfsRealtimeStopUpdate {
    std::uint32_t stop_sequence{};
    std::string stop_id;
    bool has_delay_update{false};
    std::optional<int> arrival_delay_seconds;
    std::optional<int> departure_delay_seconds;
    bool clear_delay{false};
    bool skipped{false};
    bool supported{true};
};

struct GtfsRealtimeTripUpdate {
    std::string trip_id;
    std::string route_id;
    std::string start_date;
    bool cancelled{false};
    bool supported{true};
    std::optional<int> trip_delay_seconds;
    std::vector<GtfsRealtimeStopUpdate> stop_updates;
};

struct GtfsRealtimeFeed {
    std::string version;
    std::uint64_t timestamp{};
    std::size_t ignored_entities{};
    std::size_t unsupported_absolute_time_events{};
    std::size_t unsupported_trip_descriptors{};
    std::size_t unsupported_stop_updates{};
    std::size_t no_service_alerts{};
    std::size_t unsupported_alerts{};
    std::size_t unsupported_time_bounded_alerts{};
    std::set<std::string> no_service_route_ids;
    std::set<std::string> no_service_stop_ids;
    std::vector<std::pair<std::string, std::string>> no_service_trip_instances;
    std::vector<GtfsRealtimeTripUpdate> trip_updates;
};

namespace gtfs_realtime_detail {

struct Field {
    std::uint32_t number{};
    std::uint8_t wire_type{};
    std::uint64_t integer{};
    std::vector<std::uint8_t> bytes;
};

inline std::uint64_t read_varint(const std::vector<std::uint8_t>& input,
                                 std::size_t& offset) {
    std::uint64_t value = 0;
    unsigned shift = 0;
    while (offset < input.size() && shift < 64) {
        const auto byte = input[offset++];
        if (shift == 63 && byte > 1)
            throw std::runtime_error("Malformed GTFS-Realtime protobuf varint overflow.");
        value |= static_cast<std::uint64_t>(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0) return value;
        shift += 7;
    }
    throw std::runtime_error("Truncated or oversized GTFS-Realtime protobuf varint.");
}

inline std::vector<Field> parse_fields(const std::vector<std::uint8_t>& input) {
    std::vector<Field> fields;
    std::size_t offset = 0;
    while (offset < input.size()) {
        const auto tag = read_varint(input, offset);
        const auto number = static_cast<std::uint32_t>(tag >> 3U);
        const auto wire = static_cast<std::uint8_t>(tag & 0x07U);
        if (number == 0) throw std::runtime_error("Invalid GTFS-Realtime protobuf field number 0.");
        Field field;
        field.number = number;
        field.wire_type = wire;
        if (wire == 0) {
            field.integer = read_varint(input, offset);
        } else if (wire == 1) {
            if (input.size() - offset < 8)
                throw std::runtime_error("Truncated fixed64 in GTFS-Realtime protobuf.");
            offset += 8;
        } else if (wire == 2) {
            const auto length = read_varint(input, offset);
            if (length > input.size() - offset)
                throw std::runtime_error("Invalid length-delimited GTFS-Realtime protobuf field.");
            field.bytes.assign(input.begin() + static_cast<std::ptrdiff_t>(offset),
                               input.begin() + static_cast<std::ptrdiff_t>(offset + length));
            offset += static_cast<std::size_t>(length);
        } else if (wire == 5) {
            if (input.size() - offset < 4)
                throw std::runtime_error("Truncated fixed32 in GTFS-Realtime protobuf.");
            offset += 4;
        } else {
            throw std::runtime_error("Unsupported protobuf wire type in GTFS-Realtime feed.");
        }
        fields.push_back(std::move(field));
    }
    return fields;
}

inline const Field* first_field(const std::vector<Field>& fields, std::uint32_t number) {
    for (const auto& field : fields) {
        if (field.number == number) return &field;
    }
    return nullptr;
}

inline std::vector<const Field*> repeated_fields(const std::vector<Field>& fields,
                                                  std::uint32_t number) {
    std::vector<const Field*> result;
    for (const auto& field : fields) {
        if (field.number == number) result.push_back(&field);
    }
    return result;
}

inline std::string string_value(const Field* field, const std::string& context,
                                bool required = false) {
    if (!field) {
        if (required) throw std::runtime_error("Missing " + context + " in GTFS-Realtime feed.");
        return {};
    }
    if (field->wire_type != 2)
        throw std::runtime_error("Wrong protobuf wire type for " + context + ".");
    return std::string(field->bytes.begin(), field->bytes.end());
}

inline std::optional<std::uint64_t> integer_value(const Field* field,
                                                  const std::string& context) {
    if (!field) return std::nullopt;
    if (field->wire_type != 0)
        throw std::runtime_error("Wrong protobuf wire type for " + context + ".");
    return field->integer;
}

inline int int32_value(std::uint64_t raw) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(raw));
}

inline std::vector<std::uint8_t> bytes(const Field* field, const std::string& context) {
    if (!field || field->wire_type != 2)
        throw std::runtime_error("Missing or invalid nested protobuf message: " + context);
    return field->bytes;
}

inline std::optional<int> parse_event_delay(const std::vector<std::uint8_t>& data,
                                            bool& has_absolute_time) {
    const auto fields = parse_fields(data);
    const auto delay = integer_value(first_field(fields, 1), "StopTimeEvent.delay");
    const auto time = integer_value(first_field(fields, 2), "StopTimeEvent.time");
    if (time) {
        has_absolute_time = true;
        return std::nullopt;
    }
    if (delay) return int32_value(*delay);
    return std::nullopt;
}

inline bool parse_no_service_alert(
    const std::vector<std::uint8_t>& data, GtfsRealtimeFeed& feed) {
    const auto fields = parse_fields(data);
    const auto effect = integer_value(first_field(fields, 7), "Alert.effect");
    if (!effect || *effect != 1) {
        ++feed.unsupported_alerts;
        return false;
    }
    if (!repeated_fields(fields, 1).empty()) {
        ++feed.unsupported_time_bounded_alerts;
        return false;
    }

    bool applied = false;
    const auto selectors = repeated_fields(fields, 5);
    for (const auto* selector : selectors) {
        if (selector->wire_type != 2) {
            ++feed.unsupported_alerts;
            continue;
        }
        const auto selector_fields = parse_fields(selector->bytes);
        const auto agency_id = string_value(first_field(selector_fields, 1), "EntitySelector.agency_id");
        const auto route_id = string_value(first_field(selector_fields, 2), "EntitySelector.route_id");
        const auto route_type = integer_value(first_field(selector_fields, 3), "EntitySelector.route_type");
        const auto* trip_field = first_field(selector_fields, 4);
        const auto stop_id = string_value(first_field(selector_fields, 5), "EntitySelector.stop_id");
        const auto direction_id = integer_value(first_field(selector_fields, 6), "EntitySelector.direction_id");
        unsigned selector_count = 0;
        if (!agency_id.empty()) ++selector_count;
        if (!route_id.empty()) ++selector_count;
        if (route_type) ++selector_count;
        if (trip_field) ++selector_count;
        if (!stop_id.empty()) ++selector_count;
        if (direction_id) ++selector_count;
        if (selector_count != 1) {
            ++feed.unsupported_alerts;
            continue;
        }

        if (!route_id.empty()) {
            feed.no_service_route_ids.insert(route_id);
            applied = true;
        } else if (!stop_id.empty()) {
            feed.no_service_stop_ids.insert(stop_id);
            applied = true;
        } else if (trip_field) {
            if (trip_field->wire_type != 2) {
                ++feed.unsupported_alerts;
                continue;
            }
            const auto trip_fields = parse_fields(trip_field->bytes);
            const auto trip_id = string_value(first_field(trip_fields, 1), "Alert.EntitySelector.trip.trip_id");
            const auto start_time = string_value(first_field(trip_fields, 2), "Alert.EntitySelector.trip.start_time");
            const auto start_date = string_value(first_field(trip_fields, 3), "Alert.EntitySelector.trip.start_date");
            if (trip_id.empty() || !start_time.empty() ||
                !gtfs_detail::valid_date(start_date)) {
                ++feed.unsupported_alerts;
                continue;
            }
            feed.no_service_trip_instances.emplace_back(trip_id, start_date);
            applied = true;
        } else {
            // Agency, route-type, and direction-wide selectors need additional
            // static GTFS mapping. Do not broaden their scope incorrectly.
            (void)agency_id;
            (void)route_type;
            (void)direction_id;
            ++feed.unsupported_alerts;
        }
    }
    if (applied) ++feed.no_service_alerts;
    else ++feed.unsupported_alerts;
    return applied;
}

inline GtfsRealtimeTripUpdate parse_trip_update(
    const std::vector<std::uint8_t>& data,
    std::size_t& absolute_time_events) {
    const auto fields = parse_fields(data);
    const auto trip_bytes = bytes(first_field(fields, 1), "TripUpdate.trip");
    const auto trip_fields = parse_fields(trip_bytes);

    GtfsRealtimeTripUpdate update;
    update.trip_id = string_value(first_field(trip_fields, 1), "TripDescriptor.trip_id", true);
    update.route_id = string_value(first_field(trip_fields, 5), "TripDescriptor.route_id");
    update.start_date = string_value(first_field(trip_fields, 3), "TripDescriptor.start_date");
    if (!update.start_date.empty() && !gtfs_detail::valid_date(update.start_date)) update.supported = false;
    const auto relationship = integer_value(
        first_field(trip_fields, 4), "TripDescriptor.schedule_relationship");
    update.cancelled = relationship && *relationship == 3;
    // This adapter only overlays scheduled trips; frequency-based and other
    // TripDescriptor relationships require separate instance resolution.
    if (first_field(trip_fields, 2) || (relationship && *relationship != 0 && *relationship != 3))
        update.supported = false;

    const auto trip_delay = integer_value(first_field(fields, 5), "TripUpdate.delay");
    if (trip_delay) update.trip_delay_seconds = int32_value(*trip_delay);

    for (const auto* stop_field : repeated_fields(fields, 2)) {
        if (stop_field->wire_type != 2)
            throw std::runtime_error("Wrong protobuf wire type for TripUpdate.stop_time_update.");
        const auto stop_fields = parse_fields(stop_field->bytes);
        GtfsRealtimeStopUpdate stop;
        const auto sequence = integer_value(first_field(stop_fields, 1), "StopTimeUpdate.stop_sequence");
        if (sequence) {
            if (*sequence > std::numeric_limits<std::uint32_t>::max())
                throw std::runtime_error("GTFS-Realtime stop_sequence is too large.");
            stop.stop_sequence = static_cast<std::uint32_t>(*sequence);
        }
        stop.stop_id = string_value(first_field(stop_fields, 4), "StopTimeUpdate.stop_id");
        if (!sequence && stop.stop_id.empty())
            throw std::runtime_error("GTFS-Realtime StopTimeUpdate requires stop_sequence or stop_id.");

        const auto schedule_relationship = integer_value(
            first_field(stop_fields, 5), "StopTimeUpdate.schedule_relationship");
        stop.skipped = schedule_relationship && *schedule_relationship == 1;
        const bool no_data = schedule_relationship && *schedule_relationship == 2;
        if (schedule_relationship && *schedule_relationship != 0 &&
            *schedule_relationship != 1 && *schedule_relationship != 2)
            stop.supported = false;

        bool absolute_time = false;
        std::optional<int> arrival_delay;
        std::optional<int> departure_delay;
        const auto* arrival = first_field(stop_fields, 2);
        const auto* departure = first_field(stop_fields, 3);
        if (arrival) {
            arrival_delay = parse_event_delay(bytes(arrival, "StopTimeUpdate.arrival"), absolute_time);
        }
        if (departure) {
            departure_delay = parse_event_delay(bytes(departure, "StopTimeUpdate.departure"), absolute_time);
        }
        if (no_data && (arrival || departure)) stop.supported = false;
        if (!no_data && !arrival && !departure && !stop.skipped) stop.supported = false;
        if (absolute_time) {
            ++absolute_time_events;
            stop.supported = false;
        } else if (arrival_delay || departure_delay) {
            stop.has_delay_update = true;
            stop.arrival_delay_seconds = arrival_delay;
            stop.departure_delay_seconds = departure_delay;
        } else if (no_data) {
            stop.has_delay_update = true;
            stop.clear_delay = true;
        }
        update.stop_updates.push_back(std::move(stop));
    }
    return update;
}

}  // namespace gtfs_realtime_detail

inline GtfsRealtimeFeed parse_gtfs_realtime(const std::filesystem::path& path) {
    const auto file_size = std::filesystem::file_size(path);
    constexpr std::uintmax_t maximum_feed_size = 256U * 1024U * 1024U;
    if (file_size == 0 || file_size > maximum_feed_size)
        throw std::runtime_error("GTFS-Realtime feed must be between 1 byte and 256 MiB.");
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Unable to open GTFS-Realtime feed: " + path.string());
    const std::vector<std::uint8_t> data(
        (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    const auto fields = gtfs_realtime_detail::parse_fields(data);

    GtfsRealtimeFeed feed;
    const auto header_data = gtfs_realtime_detail::bytes(
        gtfs_realtime_detail::first_field(fields, 1), "FeedMessage.header");
    const auto header_fields = gtfs_realtime_detail::parse_fields(header_data);
    feed.version = gtfs_realtime_detail::string_value(
        gtfs_realtime_detail::first_field(header_fields, 1),
        "FeedHeader.gtfs_realtime_version", true);
    if (feed.version != "1.0" && feed.version != "2.0")
        throw std::runtime_error("Unsupported GTFS-Realtime version: " + feed.version);
    const auto incrementality = gtfs_realtime_detail::integer_value(
        gtfs_realtime_detail::first_field(header_fields, 2), "FeedHeader.incrementality");
    if (incrementality && *incrementality != 0)
        throw std::runtime_error("GTFS-Realtime DIFFERENTIAL feeds are not supported; provide FULL_DATASET.");
    const auto timestamp = gtfs_realtime_detail::integer_value(
        gtfs_realtime_detail::first_field(header_fields, 3), "FeedHeader.timestamp");
    feed.timestamp = timestamp.value_or(0);

    for (const auto* entity_field : gtfs_realtime_detail::repeated_fields(fields, 2)) {
        if (entity_field->wire_type != 2)
            throw std::runtime_error("Wrong protobuf wire type for FeedMessage.entity.");
        const auto entity_fields = gtfs_realtime_detail::parse_fields(entity_field->bytes);
        const auto deleted = gtfs_realtime_detail::integer_value(
            gtfs_realtime_detail::first_field(entity_fields, 2), "FeedEntity.is_deleted");
        if (deleted && *deleted != 0) {
            ++feed.ignored_entities;
            continue;
        }
        const auto* trip_update_field = gtfs_realtime_detail::first_field(entity_fields, 3);
        const auto* alert_field = gtfs_realtime_detail::first_field(entity_fields, 5);
        if (trip_update_field) {
            if (trip_update_field->wire_type != 2)
                throw std::runtime_error("Wrong protobuf wire type for FeedEntity.trip_update.");
            auto update = gtfs_realtime_detail::parse_trip_update(
                trip_update_field->bytes, feed.unsupported_absolute_time_events);
            if (!update.cancelled && update.stop_updates.empty() && !update.trip_delay_seconds) update.supported = false;
            if (!update.supported) ++feed.unsupported_trip_descriptors;
            for (const auto& stop : update.stop_updates) {
                if (!stop.supported) ++feed.unsupported_stop_updates;
            }
            feed.trip_updates.push_back(std::move(update));
        } else if (alert_field) {
            if (alert_field->wire_type != 2)
                throw std::runtime_error("Wrong protobuf wire type for FeedEntity.alert.");
            gtfs_realtime_detail::parse_no_service_alert(alert_field->bytes, feed);
        } else {
            ++feed.ignored_entities;
        }
    }
    return feed;
}

struct GtfsRealtimeApplyResult {
    std::size_t applied_trips{};
    std::size_t cancelled_trips{};
    std::size_t delayed_stops{};
    std::size_t skipped_stops{};
    std::size_t ignored_updates{};
    std::size_t undated_updates_ignored{};
};

inline GtfsRealtimeApplyResult apply_gtfs_realtime(
    GtfsFeed& static_feed, const GtfsRealtimeFeed& realtime,
    const std::string& service_date, bool allow_undated_updates = false) {
    GtfsRealtimeApplyResult result;
    for (const auto& update : realtime.trip_updates) {
        if (!update.supported) {
            ++result.ignored_updates;
            continue;
        }
        if (update.start_date.empty() && !allow_undated_updates) {
            ++result.ignored_updates;
            ++result.undated_updates_ignored;
            continue;
        }
        if (!update.start_date.empty() && update.start_date != service_date) {
            ++result.ignored_updates;
            continue;
        }
        const auto trip_it = std::find_if(static_feed.trips().begin(), static_feed.trips().end(),
            [&](const GtfsTrip& trip) { return trip.id == update.trip_id; });
        if (trip_it == static_feed.trips().end() ||
            (!update.route_id.empty() && trip_it->route_id != update.route_id) ||
            (update.trip_delay_seconds &&
             (*update.trip_delay_seconds < -86400 || *update.trip_delay_seconds > 86400))) {
            ++result.ignored_updates;
            continue;
        }

        // Validate all stop references before applying anything so one malformed
        // stop update cannot leave a partially modified trip in the feed.
        std::vector<std::pair<std::uint32_t, const GtfsRealtimeStopUpdate*>> resolved;
        bool valid_update = true;
        for (const auto& stop : update.stop_updates) {
            std::uint32_t sequence = stop.stop_sequence;
            if (sequence == 0 && !stop.stop_id.empty()) {
                std::vector<std::uint32_t> matches;
                for (const auto& static_stop : trip_it->stop_times) {
                    if (static_stop.stop_id == stop.stop_id)
                        matches.push_back(static_stop.sequence);
                }
                if (matches.size() != 1) {
                    valid_update = false;
                    break;
                }
                sequence = matches.front();
            }
            const auto static_stop = std::find_if(trip_it->stop_times.begin(), trip_it->stop_times.end(),
                [sequence](const GtfsStopTime& candidate) { return candidate.sequence == sequence; });
            if (!stop.supported || sequence == 0 || static_stop == trip_it->stop_times.end() ||
                (!stop.stop_id.empty() && static_stop != trip_it->stop_times.end() &&
                 static_stop->stop_id != stop.stop_id) ||
                (stop.arrival_delay_seconds &&
                 (*stop.arrival_delay_seconds < -86400 || *stop.arrival_delay_seconds > 86400)) ||
                (stop.departure_delay_seconds &&
                 (*stop.departure_delay_seconds < -86400 || *stop.departure_delay_seconds > 86400))) {
                valid_update = false;
                break;
            }
            resolved.emplace_back(sequence, &stop);
        }
        if (!valid_update) {
            ++result.ignored_updates;
            continue;
        }

        if (update.cancelled) {
            static_feed.cancel_trip(update.trip_id);
            ++result.cancelled_trips;
            ++result.applied_trips;
            continue;
        }
        if (update.trip_delay_seconds)
            static_feed.apply_trip_delay(update.trip_id, *update.trip_delay_seconds);
        for (const auto& item : resolved) {
            const auto sequence = item.first;
            const auto& stop = *item.second;
            if (stop.has_delay_update) {
                static_feed.apply_stop_delay(update.trip_id, sequence,
                    stop.arrival_delay_seconds, stop.departure_delay_seconds, stop.clear_delay);
                if (stop.arrival_delay_seconds || stop.departure_delay_seconds)
                    ++result.delayed_stops;
            }
            if (stop.skipped) {
                static_feed.skip_stop(update.trip_id, sequence);
                ++result.skipped_stops;
            }
        }
        ++result.applied_trips;
    }
    return result;
}
}  // namespace atlas
