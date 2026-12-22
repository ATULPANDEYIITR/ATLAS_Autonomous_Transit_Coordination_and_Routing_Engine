#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace atlas {

struct GtfsStop {
    std::string id;
    std::string name;
    double latitude{};
    double longitude{};
    int location_type{};
    int wheelchair_boarding{};
};

struct GtfsRoute {
    std::string id;
    std::string short_name;
    std::string long_name;
    int route_type{};
};

struct GtfsStopTime {
    std::string stop_id;
    std::uint32_t sequence{};
    int arrival_seconds{};
    int departure_seconds{};
    int pickup_type{};
    int drop_off_type{};
};

struct GtfsStopDelay {
    std::optional<int> arrival_seconds;
    std::optional<int> departure_seconds;
    bool no_data{false};
};

struct GtfsTrip {
    std::string id;
    std::string route_id;
    std::string service_id;
    std::string headsign;
    int wheelchair_accessible{};
    std::vector<GtfsStopTime> stop_times;
    bool realtime_cancelled{false};
    std::optional<int> realtime_trip_delay;
    std::map<std::uint32_t, GtfsStopDelay> realtime_delay_updates;
    std::set<std::uint32_t> realtime_skipped_sequences;
};

struct GtfsRouteOptions {
    std::string service_date;
    int departure_seconds{};
    unsigned max_transfers{3};
    unsigned minimum_transfer_seconds{120};
    std::set<std::string> avoided_route_ids;
    std::set<std::string> blocked_stop_ids;
    std::set<std::string> blocked_trip_ids;
    std::size_t maximum_search_states{1000000};
    bool require_wheelchair_accessible{false};
};

struct GtfsJourneyLeg {
    std::string route_id;
    std::string route_name;
    std::string trip_id;
    std::string from_stop_id;
    std::string from_stop_name;
    std::string to_stop_id;
    std::string to_stop_name;
    int departure_seconds{};
    int arrival_seconds{};
};

struct GtfsJourney {
    std::vector<GtfsJourneyLeg> legs;
    int departure_seconds{};
    int arrival_seconds{};
    unsigned transfers{};
    unsigned elapsed_seconds() const noexcept {
        return arrival_seconds >= departure_seconds
            ? static_cast<unsigned>(arrival_seconds - departure_seconds) : 0U;
    }
};

struct GtfsFeedStats {
    std::size_t stops{};
    std::size_t routes{};
    std::size_t trips{};
    std::size_t stop_times{};
    std::size_t services{};
    std::string agency_timezone;
};

namespace gtfs_detail {

inline std::string trim(const std::string& value) {
    const auto first = std::find_if_not(value.begin(), value.end(),
        [](unsigned char ch) { return std::isspace(ch) != 0; });
    const auto last = std::find_if_not(value.rbegin(), value.rend(),
        [](unsigned char ch) { return std::isspace(ch) != 0; }).base();
    return first >= last ? std::string{} : std::string(first, last);
}

inline unsigned parse_unsigned(const std::string& value, const std::string& context) {
    const auto clean = trim(value);
    if (clean.empty()) throw std::runtime_error("Missing unsigned integer in " + context + ".");
    std::size_t consumed = 0;
    unsigned long parsed = 0;
    try {
        parsed = std::stoul(clean, &consumed);
    } catch (...) {
        throw std::runtime_error("Invalid unsigned integer '" + clean + "' in " + context + ".");
    }
    if (consumed != clean.size() || parsed > std::numeric_limits<unsigned>::max())
        throw std::runtime_error("Invalid unsigned integer '" + clean + "' in " + context + ".");
    return static_cast<unsigned>(parsed);
}

inline double parse_double(const std::string& value, const std::string& context) {
    const auto clean = trim(value);
    if (clean.empty()) throw std::runtime_error("Missing numeric value in " + context + ".");
    std::size_t consumed = 0;
    double parsed = 0.0;
    try {
        parsed = std::stod(clean, &consumed);
    } catch (...) {
        throw std::runtime_error("Invalid numeric value '" + clean + "' in " + context + ".");
    }
    if (consumed != clean.size() || !std::isfinite(parsed))
        throw std::runtime_error("Invalid numeric value '" + clean + "' in " + context + ".");
    return parsed;
}

inline int parse_int(const std::string& value, const std::string& context) {
    const auto clean = trim(value);
    if (clean.empty()) throw std::runtime_error("Missing integer in " + context + ".");
    std::size_t consumed = 0;
    long parsed = 0;
    try {
        parsed = std::stol(clean, &consumed);
    } catch (...) {
        throw std::runtime_error("Invalid integer '" + clean + "' in " + context + ".");
    }
    if (consumed != clean.size() || parsed < std::numeric_limits<int>::min() ||
        parsed > std::numeric_limits<int>::max())
        throw std::runtime_error("Invalid integer '" + clean + "' in " + context + ".");
    return static_cast<int>(parsed);
}

inline int parse_gtfs_time(const std::string& value, const std::string& context) {
    const auto clean = trim(value);
    const auto first = clean.find(':');
    const auto second = first == std::string::npos ? first : clean.find(':', first + 1);
    if (first == std::string::npos || second == std::string::npos ||
        clean.find(':', second + 1) != std::string::npos)
        throw std::runtime_error("Invalid GTFS time '" + clean + "' in " + context + ".");
    const int hour = parse_int(clean.substr(0, first), context);
    const int minute = parse_int(clean.substr(first + 1, second - first - 1), context);
    const int second_value = parse_int(clean.substr(second + 1), context);
    if (hour < 0 || hour > 99 || minute < 0 || minute > 59 ||
        second_value < 0 || second_value > 59)
        throw std::runtime_error("Out-of-range GTFS time '" + clean + "' in " + context + ".");
    return hour * 3600 + minute * 60 + second_value;
}

inline std::string format_gtfs_time(int seconds) {
    if (seconds < 0) seconds = 0;
    const int hour = seconds / 3600;
    const int minute = (seconds % 3600) / 60;
    const int second = seconds % 60;
    std::ostringstream out;
    out << (hour < 10 ? "0" : "") << hour << ':'
        << (minute < 10 ? "0" : "") << minute << ':'
        << (second < 10 ? "0" : "") << second;
    return out.str();
}

inline bool valid_date(const std::string& date) {
    if (date.size() != 8 || !std::all_of(date.begin(), date.end(),
        [](unsigned char ch) { return std::isdigit(ch) != 0; })) return false;
    const int year = std::stoi(date.substr(0, 4));
    const int month = std::stoi(date.substr(4, 2));
    const int day = std::stoi(date.substr(6, 2));
    if (year < 1900 || month < 1 || month > 12 || day < 1) return false;
    static const std::array<int, 12> month_days{
        31,28,31,30,31,30,31,31,30,31,30,31
    };
    int maximum = month_days[static_cast<std::size_t>(month - 1)];
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    if (month == 2 && leap) maximum = 29;
    return day <= maximum;
}

// Gregorian civil date -> days since 1970-01-01. Monday is weekday zero.
inline std::int64_t days_from_civil(int year, unsigned month, unsigned day) {
    year -= month <= 2U ? 1 : 0;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = (153U * (month + (month > 2U ? static_cast<unsigned>(-3) : 9U)) + 2U) / 5U + day - 1U;
    const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return static_cast<std::int64_t>(era) * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

inline unsigned weekday_monday_zero(const std::string& date) {
    const int year = std::stoi(date.substr(0, 4));
    const unsigned month = static_cast<unsigned>(std::stoi(date.substr(4, 2)));
    const unsigned day = static_cast<unsigned>(std::stoi(date.substr(6, 2)));
    const auto days = days_from_civil(year, month, day);
    auto weekday = (days + 3) % 7;
    if (weekday < 0) weekday += 7;
    return static_cast<unsigned>(weekday);
}

struct CsvTable {
    std::vector<std::string> headers;
    std::map<std::string, std::size_t> index;
    std::vector<std::vector<std::string>> rows;

    std::string value(const std::vector<std::string>& row,
                      const std::string& column,
                      bool required = false) const {
        const auto found = index.find(column);
        if (found == index.end()) {
            if (required) throw std::runtime_error("Required GTFS column is missing: " + column);
            return {};
        }
        if (found->second >= row.size()) return {};
        const auto result = trim(row[found->second]);
        if (required && result.empty())
            throw std::runtime_error("Required GTFS value is empty: " + column);
        return result;
    }
};

inline CsvTable read_csv(const std::filesystem::path& path) {
    constexpr std::uintmax_t maximum_table_size = 256U * 1024U * 1024U;
    const auto file_size = std::filesystem::file_size(path);
    if (file_size == 0 || file_size > maximum_table_size)
        throw std::runtime_error("GTFS table must be between 1 byte and 256 MiB: " + path.string());
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Unable to open GTFS file: " + path.string());
    const std::string data((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
    if (data.empty()) throw std::runtime_error("GTFS file is empty: " + path.string());

    std::vector<std::vector<std::string>> records;
    std::vector<std::string> row;
    std::string field;
    bool quoted = false;
    bool field_started = false;
    for (std::size_t i = 0; i < data.size(); ++i) {
        const char ch = data[i];
        if (quoted) {
            if (ch == '"') {
                if (i + 1 < data.size() && data[i + 1] == '"') {
                    field.push_back('"');
                    ++i;
                } else {
                    quoted = false;
                }
            } else {
                field.push_back(ch);
            }
            continue;
        }
        if (ch == '"' && !field_started && field.empty()) {
            quoted = true;
            field_started = true;
        } else if (ch == ',') {
            row.push_back(field);
            field.clear();
            field_started = false;
        } else if (ch == '\n' || ch == '\r') {
            if (ch == '\r' && i + 1 < data.size() && data[i + 1] == '\n') ++i;
            row.push_back(field);
            field.clear();
            field_started = false;
            const bool blank = row.size() == 1 && trim(row.front()).empty();
            if (!blank) records.push_back(row);
            row.clear();
        } else {
            if (ch == '"' && field_started)
                throw std::runtime_error("Unexpected quote in unquoted CSV field: " + path.string());
            field.push_back(ch);
            field_started = true;
        }
    }
    if (quoted) throw std::runtime_error("Unterminated quoted CSV field: " + path.string());
    if (!field.empty() || !row.empty()) {
        row.push_back(field);
        records.push_back(row);
    }
    if (records.empty()) throw std::runtime_error("GTFS file has no header: " + path.string());

    CsvTable table;
    table.headers = records.front();
    if (!table.headers.empty() && table.headers.front().size() >= 3 &&
        static_cast<unsigned char>(table.headers.front()[0]) == 0xEF &&
        static_cast<unsigned char>(table.headers.front()[1]) == 0xBB &&
        static_cast<unsigned char>(table.headers.front()[2]) == 0xBF) {
        table.headers.front().erase(0, 3);
    }
    for (std::size_t i = 0; i < table.headers.size(); ++i) {
        const auto header = trim(table.headers[i]);
        if (header.empty()) throw std::runtime_error("GTFS file contains an empty column name: " + path.string());
        if (!table.index.emplace(header, i).second)
            throw std::runtime_error("GTFS file contains a duplicate column: " + header);
    }
    table.rows.assign(records.begin() + 1, records.end());
    for (auto& data_row : table.rows) {
        if (data_row.size() > table.headers.size())
            throw std::runtime_error("GTFS row has more values than headers: " + path.string());
        data_row.resize(table.headers.size());
    }
    return table;
}

inline void require_columns(const CsvTable& table, const std::vector<std::string>& columns,
                            const std::string& file) {
    for (const auto& column : columns) {
        if (table.index.find(column) == table.index.end())
            throw std::runtime_error(file + " is missing required column: " + column);
    }
}

}  // namespace gtfs_detail

class GtfsFeed {
public:
    static GtfsFeed load(const std::filesystem::path& directory) {
        if (!std::filesystem::is_directory(directory))
            throw std::runtime_error("GTFS feed path is not a directory: " + directory.string());
        GtfsFeed feed;
        feed.validate_optional_files(directory);
        feed.load_agencies(directory);
        feed.load_stops(directory);
        feed.load_routes(directory);
        feed.load_trips(directory);
        feed.load_calendars(directory);
        feed.load_stop_times(directory);
        feed.build_indexes();
        feed.validate_references();
        return feed;
    }

    GtfsFeedStats stats() const {
        std::set<std::string> services;
        for (const auto& item : calendars_) services.insert(item.first);
        for (const auto& item : calendar_exceptions_) services.insert(item.first.first);
        return {stops_.size(), routes_.size(), trips_.size(), stop_time_count_,
                services.size(), agency_timezone_};
    }

    const std::map<std::string, GtfsStop>& stops() const noexcept { return stops_; }
    const std::map<std::string, GtfsRoute>& routes() const noexcept { return routes_; }
    const std::vector<GtfsTrip>& trips() const noexcept { return trips_; }
    const std::string& agency_timezone() const noexcept { return agency_timezone_; }

    bool service_active(const std::string& service_id, const std::string& date) const {
        if (!gtfs_detail::valid_date(date))
            throw std::invalid_argument("Service date must be a valid YYYYMMDD date.");
        const auto exception = calendar_exceptions_.find({service_id, date});
        if (exception != calendar_exceptions_.end()) return exception->second == 1;
        const auto calendar = calendars_.find(service_id);
        if (calendar == calendars_.end()) return false;
        if (date < calendar->second.start_date || date > calendar->second.end_date)
            return false;
        return calendar->second.weekdays.at(gtfs_detail::weekday_monday_zero(date));
    }

    void cancel_trip(const std::string& trip_id) {
        const auto found = trip_index_.find(trip_id);
        if (found == trip_index_.end()) throw std::invalid_argument("Unknown GTFS trip: " + trip_id);
        trips_[found->second].realtime_cancelled = true;
    }

    void apply_trip_delay(const std::string& trip_id, int delay_seconds) {
        const auto found = trip_index_.find(trip_id);
        if (found == trip_index_.end()) throw std::invalid_argument("Unknown GTFS trip: " + trip_id);
        if (delay_seconds < -86400 || delay_seconds > 86400)
            throw std::invalid_argument("GTFS-RT delay is outside the supported +/-24 hour range.");
        trips_[found->second].realtime_trip_delay = delay_seconds;
    }

    void apply_stop_delay(const std::string& trip_id, std::uint32_t stop_sequence,
                          std::optional<int> arrival_delay,
                          std::optional<int> departure_delay,
                          bool no_data) {
        const auto found = trip_index_.find(trip_id);
        if (found == trip_index_.end()) throw std::invalid_argument("Unknown GTFS trip: " + trip_id);
        const auto valid_delay = [](const std::optional<int>& delay) {
            return !delay || (*delay >= -86400 && *delay <= 86400);
        };
        if (!valid_delay(arrival_delay) || !valid_delay(departure_delay))
            throw std::invalid_argument("GTFS-RT stop delay is outside the supported +/-24 hour range.");
        auto& trip = trips_[found->second];
        const auto exists = std::find_if(trip.stop_times.begin(), trip.stop_times.end(),
            [stop_sequence](const GtfsStopTime& stop) { return stop.sequence == stop_sequence; });
        if (exists == trip.stop_times.end())
            throw std::invalid_argument("GTFS-RT update references unknown stop_sequence for trip " + trip_id);
        trip.realtime_delay_updates[stop_sequence] =
            GtfsStopDelay{arrival_delay, departure_delay, no_data};
    }

    void skip_stop(const std::string& trip_id, std::uint32_t stop_sequence) {
        const auto found = trip_index_.find(trip_id);
        if (found == trip_index_.end()) throw std::invalid_argument("Unknown GTFS trip: " + trip_id);
        auto& trip = trips_[found->second];
        const auto exists = std::find_if(trip.stop_times.begin(), trip.stop_times.end(),
            [stop_sequence](const GtfsStopTime& stop) { return stop.sequence == stop_sequence; });
        if (exists == trip.stop_times.end())
            throw std::invalid_argument("GTFS-RT skipped stop references unknown stop_sequence for trip " + trip_id);
        trip.realtime_skipped_sequences.insert(stop_sequence);
    }

    GtfsJourney plan(const std::string& from_stop_id, const std::string& to_stop_id,
                     const GtfsRouteOptions& options) const {
        if (options.service_date.empty() || !gtfs_detail::valid_date(options.service_date))
            throw std::invalid_argument("A valid --date YYYYMMDD service date is required.");
        if (options.departure_seconds < 0 || options.departure_seconds > 99 * 3600 + 3599)
            throw std::invalid_argument("Departure time must be between 00:00:00 and 99:59:59.");
        if (options.maximum_search_states == 0)
            throw std::invalid_argument("Maximum search states must be greater than zero.");
        const auto origin = gtfs_detail::trim(from_stop_id);
        const auto destination = gtfs_detail::trim(to_stop_id);
        if (stops_.find(origin) == stops_.end())
            throw std::invalid_argument("Unknown GTFS origin stop_id: " + origin);
        if (stops_.find(destination) == stops_.end())
            throw std::invalid_argument("Unknown GTFS destination stop_id: " + destination);
        if (options.blocked_stop_ids.count(origin) || options.blocked_stop_ids.count(destination))
            throw std::runtime_error("Origin or destination is blocked by the supplied constraints.");
        if (options.require_wheelchair_accessible &&
            (stops_.at(origin).wheelchair_boarding != 1 || stops_.at(destination).wheelchair_boarding != 1))
            throw std::runtime_error("Origin or destination is not confirmed wheelchair accessible in GTFS.");
        if (origin == destination) {
            return GtfsJourney{{}, options.departure_seconds, options.departure_seconds, 0};
        }

        using State = std::tuple<std::string, std::string, unsigned>;
        struct QueueItem {
            int arrival{};
            State state;
            bool operator>(const QueueItem& other) const {
                return std::tie(arrival, state) > std::tie(other.arrival, other.state);
            }
        };
        struct Parent {
            State previous;
            GtfsJourneyLeg leg;
        };

        const State start{origin, "", 0};
        std::map<State, int> best;
        std::map<State, Parent> parent;
        std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> queue;
        best.emplace(start, options.departure_seconds);
        queue.push({options.departure_seconds, start});
        std::size_t expanded = 0;
        std::optional<State> finish;
        int finish_arrival = std::numeric_limits<int>::max();

        while (!queue.empty()) {
            const auto current = queue.top();
            queue.pop();
            const auto known = best.find(current.state);
            if (known == best.end() || known->second != current.arrival) continue;
            if (++expanded > options.maximum_search_states)
                throw std::runtime_error("GTFS route search exceeded the configured state limit.");
            const auto& current_stop = std::get<0>(current.state);
            if (current_stop == destination) {
                finish = current.state;
                finish_arrival = current.arrival;
                break;
            }
            const auto departure_list = departures_by_stop_.find(current_stop);
            if (departure_list == departures_by_stop_.end()) continue;

            const auto& last_trip = std::get<1>(current.state);
            const unsigned transfers_so_far = std::get<2>(current.state);
            for (const auto& departure : departure_list->second) {
                const auto& trip = trips_.at(departure.trip_index);
                const auto route_it = routes_.find(trip.route_id);
                if (trip.realtime_cancelled || options.blocked_trip_ids.count(trip.id) != 0 ||
                    route_it == routes_.end() ||
                    options.avoided_route_ids.count(trip.route_id) != 0 ||
                    (options.require_wheelchair_accessible && trip.wheelchair_accessible != 1) ||
                    !service_active(trip.service_id, options.service_date)) continue;
                const auto& board = trip.stop_times.at(departure.stop_index);
                if (board.pickup_type != 0 ||
                    trip.realtime_skipped_sequences.count(board.sequence) != 0 ||
                    options.blocked_stop_ids.count(board.stop_id) != 0) continue;

                const bool transfer = !last_trip.empty() && last_trip != trip.id;
                const unsigned next_transfers = transfers_so_far + (transfer ? 1U : 0U);
                if (next_transfers > options.max_transfers) continue;
                const int board_delay = effective_delay(trip, departure.stop_index, true);
                const int actual_departure = board.departure_seconds + board_delay;
                const int ready_time = current.arrival +
                    (transfer ? static_cast<int>(options.minimum_transfer_seconds) : 0);
                if (actual_departure < ready_time) continue;

                for (std::size_t alight_index = departure.stop_index + 1;
                     alight_index < trip.stop_times.size(); ++alight_index) {
                    const auto& alight = trip.stop_times[alight_index];
                    if (alight.drop_off_type != 0 ||
                        trip.realtime_skipped_sequences.count(alight.sequence) != 0 ||
                        options.blocked_stop_ids.count(alight.stop_id) != 0) continue;
                    const int alight_delay = effective_delay(trip, alight_index, false);
                    const int actual_arrival = alight.arrival_seconds + alight_delay;
                    if (actual_arrival < actual_departure) continue;

                    const State next{alight.stop_id, trip.id, next_transfers};
                    const auto previous = best.find(next);
                    if (previous != best.end() && previous->second <= actual_arrival) continue;
                    best[next] = actual_arrival;
                    const auto route_name = route_it->second.short_name.empty()
                        ? route_it->second.long_name : route_it->second.short_name;
                    GtfsJourneyLeg leg{
                        trip.route_id, route_name, trip.id,
                        board.stop_id, stop_name(board.stop_id),
                        alight.stop_id, stop_name(alight.stop_id),
                        actual_departure, actual_arrival
                    };
                    parent[next] = Parent{current.state, std::move(leg)};
                    queue.push({actual_arrival, next});
                }
            }
        }

        if (!finish)
            throw std::runtime_error("No feasible scheduled journey exists for the requested date and constraints.");

        std::vector<GtfsJourneyLeg> legs;
        auto cursor = *finish;
        while (cursor != start) {
            const auto step = parent.find(cursor);
            if (step == parent.end()) throw std::logic_error("GTFS journey reconstruction failed.");
            legs.push_back(step->second.leg);
            cursor = step->second.previous;
        }
        std::reverse(legs.begin(), legs.end());
        return GtfsJourney{
            std::move(legs), options.departure_seconds, finish_arrival,
            std::get<2>(*finish)
        };
    }

private:
    struct Calendar {
        std::array<bool, 7> weekdays{};
        std::string start_date;
        std::string end_date;
    };
    struct DepartureRef {
        std::size_t trip_index{};
        std::size_t stop_index{};
        int scheduled_departure{};
    };

    void validate_optional_files(const std::filesystem::path& directory) const {
        for (const auto& file : {"frequencies.txt", "transfers.txt"}) {
            if (!exists(directory, file)) continue;
            const auto table = gtfs_detail::read_csv(directory / file);
            if (!table.rows.empty()) {
                throw std::runtime_error(
                    std::string("This ATLAS release does not yet interpret non-empty ") + file +
                    "; refusing to route while ignoring its scheduling/transfer rules.");
            }
        }
    }

    static bool exists(const std::filesystem::path& directory, const std::string& file) {
        return std::filesystem::is_regular_file(directory / file);
    }

    void load_agencies(const std::filesystem::path& directory) {
        const auto path = directory / "agency.txt";
        if (!exists(directory, "agency.txt"))
            throw std::runtime_error("GTFS Schedule feed is missing required agency.txt.");
        const auto table = gtfs_detail::read_csv(path);
        gtfs_detail::require_columns(table, {"agency_timezone"}, "agency.txt");
        if (table.rows.empty()) throw std::runtime_error("agency.txt contains no agencies.");
        for (const auto& row : table.rows) {
            const auto zone = table.value(row, "agency_timezone", true);
            if (agency_timezone_.empty()) agency_timezone_ = zone;
            else if (agency_timezone_ != zone)
                throw std::runtime_error("This ATLAS release requires all agencies in a feed to share one agency_timezone.");
        }
    }

    void load_stops(const std::filesystem::path& directory) {
        const auto table = gtfs_detail::read_csv(directory / "stops.txt");
        gtfs_detail::require_columns(table, {"stop_id"}, "stops.txt");
        for (const auto& row : table.rows) {
            GtfsStop stop;
            stop.id = table.value(row, "stop_id", true);
            stop.name = table.value(row, "stop_name");
            if (stop.name.empty()) stop.name = stop.id;
            const auto location = table.value(row, "location_type");
            stop.location_type = location.empty() ? 0 : gtfs_detail::parse_int(location, "stops.txt location_type");
            const auto wheelchair = table.value(row, "wheelchair_boarding");
            stop.wheelchair_boarding = wheelchair.empty() ? 0 : gtfs_detail::parse_int(wheelchair, "stops.txt wheelchair_boarding");
            if (stop.wheelchair_boarding < 0 || stop.wheelchair_boarding > 2)
                throw std::runtime_error("Invalid wheelchair_boarding value in stops.txt.");
            if (stop.location_type < 0 || stop.location_type > 4)
                throw std::runtime_error("Invalid location_type in stops.txt.");
            const auto latitude = table.value(row, "stop_lat");
            const auto longitude = table.value(row, "stop_lon");
            if (latitude.empty() != longitude.empty())
                throw std::runtime_error("stops.txt must provide both stop_lat and stop_lon or neither.");
            if (!latitude.empty()) {
                stop.latitude = gtfs_detail::parse_double(latitude, "stops.txt stop_lat");
                stop.longitude = gtfs_detail::parse_double(longitude, "stops.txt stop_lon");
                if (stop.latitude < -90.0 || stop.latitude > 90.0 ||
                    stop.longitude < -180.0 || stop.longitude > 180.0)
                    throw std::runtime_error("Stop coordinates are outside valid latitude/longitude ranges.");
            }
            if (!stops_.emplace(stop.id, std::move(stop)).second)
                throw std::runtime_error("Duplicate stop_id in stops.txt.");
        }
        if (stops_.empty()) throw std::runtime_error("stops.txt contains no stops.");
    }

    void load_routes(const std::filesystem::path& directory) {
        const auto table = gtfs_detail::read_csv(directory / "routes.txt");
        gtfs_detail::require_columns(table, {"route_id", "route_type"}, "routes.txt");
        for (const auto& row : table.rows) {
            GtfsRoute route;
            route.id = table.value(row, "route_id", true);
            route.short_name = table.value(row, "route_short_name");
            route.long_name = table.value(row, "route_long_name");
            route.route_type = gtfs_detail::parse_int(table.value(row, "route_type", true), "routes.txt route_type");
            if (!routes_.emplace(route.id, std::move(route)).second)
                throw std::runtime_error("Duplicate route_id in routes.txt.");
        }
        if (routes_.empty()) throw std::runtime_error("routes.txt contains no routes.");
    }

    void load_trips(const std::filesystem::path& directory) {
        const auto table = gtfs_detail::read_csv(directory / "trips.txt");
        gtfs_detail::require_columns(table, {"route_id", "service_id", "trip_id"}, "trips.txt");
        for (const auto& row : table.rows) {
            GtfsTrip trip;
            trip.route_id = table.value(row, "route_id", true);
            trip.service_id = table.value(row, "service_id", true);
            trip.id = table.value(row, "trip_id", true);
            trip.headsign = table.value(row, "trip_headsign");
            const auto wheelchair = table.value(row, "wheelchair_accessible");
            trip.wheelchair_accessible = wheelchair.empty() ? 0 : gtfs_detail::parse_int(wheelchair, "trips.txt wheelchair_accessible");
            if (trip.wheelchair_accessible < 0 || trip.wheelchair_accessible > 2)
                throw std::runtime_error("Invalid wheelchair_accessible value in trips.txt.");
            if (!trip_index_.emplace(trip.id, trips_.size()).second)
                throw std::runtime_error("Duplicate trip_id in trips.txt.");
            trips_.push_back(std::move(trip));
        }
        if (trips_.empty()) throw std::runtime_error("trips.txt contains no trips.");
    }

    void load_calendars(const std::filesystem::path& directory) {
        const bool has_calendar = exists(directory, "calendar.txt");
        const bool has_exceptions = exists(directory, "calendar_dates.txt");
        if (!has_calendar && !has_exceptions)
            throw std::runtime_error("GTFS feed requires calendar.txt, calendar_dates.txt, or both.");
        if (has_calendar) {
            const auto table = gtfs_detail::read_csv(directory / "calendar.txt");
            gtfs_detail::require_columns(table,
                {"service_id", "monday", "tuesday", "wednesday", "thursday",
                 "friday", "saturday", "sunday", "start_date", "end_date"},
                "calendar.txt");
            const std::array<std::string, 7> names{
                "monday", "tuesday", "wednesday", "thursday",
                "friday", "saturday", "sunday"
            };
            for (const auto& row : table.rows) {
                Calendar calendar;
                const auto service = table.value(row, "service_id", true);
                calendar.start_date = table.value(row, "start_date", true);
                calendar.end_date = table.value(row, "end_date", true);
                if (!gtfs_detail::valid_date(calendar.start_date) ||
                    !gtfs_detail::valid_date(calendar.end_date) ||
                    calendar.start_date > calendar.end_date)
                    throw std::runtime_error("Invalid calendar date range for service " + service + ".");
                for (std::size_t i = 0; i < names.size(); ++i) {
                    const int active = gtfs_detail::parse_int(table.value(row, names[i], true), "calendar.txt " + names[i]);
                    if (active != 0 && active != 1)
                        throw std::runtime_error("Calendar weekday flags must be 0 or 1.");
                    calendar.weekdays[i] = active == 1;
                }
                if (!calendars_.emplace(service, calendar).second)
                    throw std::runtime_error("Duplicate service_id in calendar.txt.");
            }
        }
        if (has_exceptions) {
            const auto table = gtfs_detail::read_csv(directory / "calendar_dates.txt");
            gtfs_detail::require_columns(table, {"service_id", "date", "exception_type"}, "calendar_dates.txt");
            for (const auto& row : table.rows) {
                const auto service = table.value(row, "service_id", true);
                const auto date = table.value(row, "date", true);
                const int exception = gtfs_detail::parse_int(
                    table.value(row, "exception_type", true), "calendar_dates.txt exception_type");
                if (!gtfs_detail::valid_date(date) || (exception != 1 && exception != 2))
                    throw std::runtime_error("Invalid calendar_dates.txt exception.");
                if (!calendar_exceptions_.emplace(std::make_pair(service, date), exception).second)
                    throw std::runtime_error("Duplicate service_id/date pair in calendar_dates.txt.");
            }
        }
    }

    void load_stop_times(const std::filesystem::path& directory) {
        const auto table = gtfs_detail::read_csv(directory / "stop_times.txt");
        gtfs_detail::require_columns(table,
            {"trip_id", "arrival_time", "departure_time", "stop_id", "stop_sequence"},
            "stop_times.txt");
        for (const auto& row : table.rows) {
            const auto trip_id = table.value(row, "trip_id", true);
            const auto found = trip_index_.find(trip_id);
            if (found == trip_index_.end())
                throw std::runtime_error("stop_times.txt references an unknown trip_id: " + trip_id);
            const auto stop_id = table.value(row, "stop_id", true);
            if (stops_.find(stop_id) == stops_.end())
                throw std::runtime_error("stop_times.txt references an unknown stop_id: " + stop_id);
            const auto arrival_text = table.value(row, "arrival_time");
            const auto departure_text = table.value(row, "departure_time");
            if (arrival_text.empty() && departure_text.empty())
                throw std::runtime_error("stop_times.txt row has neither arrival_time nor departure_time.");
            const int arrival = gtfs_detail::parse_gtfs_time(
                arrival_text.empty() ? departure_text : arrival_text, "stop_times.txt arrival_time");
            const int departure = gtfs_detail::parse_gtfs_time(
                departure_text.empty() ? arrival_text : departure_text, "stop_times.txt departure_time");
            const auto sequence = gtfs_detail::parse_unsigned(
                table.value(row, "stop_sequence", true), "stop_times.txt stop_sequence");
            const auto pickup_text = table.value(row, "pickup_type");
            const auto drop_text = table.value(row, "drop_off_type");
            const int pickup = pickup_text.empty() ? 0 : gtfs_detail::parse_int(pickup_text, "pickup_type");
            const int drop = drop_text.empty() ? 0 : gtfs_detail::parse_int(drop_text, "drop_off_type");
            if (pickup < 0 || pickup > 3 || drop < 0 || drop > 3)
                throw std::runtime_error("Unsupported pickup_type or drop_off_type in stop_times.txt.");
            trips_[found->second].stop_times.push_back(
                {stop_id, sequence, arrival, departure, pickup, drop});
            ++stop_time_count_;
        }
        for (auto& trip : trips_) {
            std::sort(trip.stop_times.begin(), trip.stop_times.end(),
                [](const GtfsStopTime& left, const GtfsStopTime& right) {
                    return left.sequence < right.sequence;
                });
            if (trip.stop_times.size() < 2)
                throw std::runtime_error("Trip " + trip.id + " has fewer than two stop_times rows.");
            for (std::size_t i = 0; i < trip.stop_times.size(); ++i) {
                if (i > 0) {
                    const auto& previous = trip.stop_times[i - 1];
                    const auto& current = trip.stop_times[i];
                    if (previous.sequence >= current.sequence ||
                        previous.departure_seconds > current.arrival_seconds)
                        throw std::runtime_error("Stop sequence or times are not increasing for trip " + trip.id + ".");
                }
                if (trip.stop_times[i].arrival_seconds > trip.stop_times[i].departure_seconds)
                    throw std::runtime_error("Arrival is later than departure for trip " + trip.id + ".");
            }
        }
    }

    void build_indexes() {
        for (std::size_t trip_index = 0; trip_index < trips_.size(); ++trip_index) {
            const auto& trip = trips_[trip_index];
            for (std::size_t stop_index = 0; stop_index < trip.stop_times.size(); ++stop_index) {
                const auto& stop_time = trip.stop_times[stop_index];
                departures_by_stop_[stop_time.stop_id].push_back(
                    {trip_index, stop_index, stop_time.departure_seconds});
            }
        }
        for (auto& entry : departures_by_stop_) {
            std::sort(entry.second.begin(), entry.second.end(),
                [](const DepartureRef& left, const DepartureRef& right) {
                    return std::tie(left.scheduled_departure, left.trip_index, left.stop_index) <
                           std::tie(right.scheduled_departure, right.trip_index, right.stop_index);
                });
        }
    }

    void validate_references() const {
        for (const auto& trip : trips_) {
            if (routes_.find(trip.route_id) == routes_.end())
                throw std::runtime_error("Trip " + trip.id + " references an unknown route_id.");
            if (calendars_.find(trip.service_id) == calendars_.end()) {
                bool has_exception = false;
                for (const auto& exception : calendar_exceptions_) {
                    if (exception.first.first == trip.service_id && exception.second == 1) {
                        has_exception = true;
                        break;
                    }
                }
                if (!has_exception)
                    throw std::runtime_error("Trip " + trip.id + " references a service_id with no calendar.");
            }
        }
    }

    std::string stop_name(const std::string& stop_id) const {
        const auto found = stops_.find(stop_id);
        return found == stops_.end() ? stop_id : found->second.name;
    }

    static int effective_delay(const GtfsTrip& trip, std::size_t stop_index,
                               bool for_departure) {
        int delay_seconds = trip.realtime_trip_delay.value_or(0);
        bool has_delay = trip.realtime_trip_delay.has_value();
        for (std::size_t i = 0; i <= stop_index; ++i) {
            const auto update = trip.realtime_delay_updates.find(trip.stop_times[i].sequence);
            if (update == trip.realtime_delay_updates.end()) continue;
            const auto& prediction = update->second;
            if (prediction.no_data) {
                delay_seconds = 0;
                has_delay = false;
                continue;
            }
            const std::optional<int>* selected = nullptr;
            if (i == stop_index && !for_departure) {
                if (prediction.arrival_seconds) selected = &prediction.arrival_seconds;
            } else if (i == stop_index) {
                if (prediction.departure_seconds) selected = &prediction.departure_seconds;
                else if (prediction.arrival_seconds) selected = &prediction.arrival_seconds;
            } else if (prediction.departure_seconds) {
                selected = &prediction.departure_seconds;
            } else if (prediction.arrival_seconds) {
                selected = &prediction.arrival_seconds;
            }
            if (selected) {
                delay_seconds = **selected;
                has_delay = true;
            }
        }
        return has_delay ? delay_seconds : 0;
    }

    std::map<std::string, GtfsStop> stops_;
    std::map<std::string, GtfsRoute> routes_;
    std::vector<GtfsTrip> trips_;
    std::map<std::string, std::size_t> trip_index_;
    std::map<std::string, Calendar> calendars_;
    std::map<std::pair<std::string, std::string>, int> calendar_exceptions_;
    std::map<std::string, std::vector<DepartureRef>> departures_by_stop_;
    std::size_t stop_time_count_{};
    std::string agency_timezone_;
};

}  // namespace atlas
