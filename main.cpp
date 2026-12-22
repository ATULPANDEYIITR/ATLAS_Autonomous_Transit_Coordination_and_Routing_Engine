#include "atlas/network.hpp"
#include "atlas/gtfs.hpp"
#include "atlas/gtfs_realtime.hpp"

#include <charconv>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <system_error>

namespace {

void usage(std::ostream& out) {
    out << "ATLAS - Autonomous Transit Coordination and Routing Engine\n\n"
        << "Commands:\n"
        << "  atlas demo\n"
        << "  atlas stops\n"
        << "  atlas route --from STOP --to STOP [options]\n"
        << "  atlas gtfs-check --feed DIRECTORY\n"
        << "  atlas gtfs-route --feed DIRECTORY --from STOP_ID --to STOP_ID\n"
        << "                  --date YYYYMMDD --at HH:MM:SS [options]\n\n"
        << "Sample-network options:\n"
        << "  --passengers N         Required capacity (default: 1)\n"
        << "  --max-transfers N      Maximum line changes (default: 3)\n"
        << "  --transfer-penalty N   Added minutes per line change (default: 4)\n"
        << "  --avoid-line NAME      Exclude a line; repeatable\n\n"
        << "GTFS options:\n"
        << "  --feed DIRECTORY       Unpacked GTFS Schedule feed directory\n"
        << "  --date YYYYMMDD        GTFS service date\n"
        << "  --at HH:MM:SS          Departure time in the agency service-day clock\n"
        << "  --realtime FILE        GTFS-Realtime Protocol Buffers feed file\n"
        << "  --max-realtime-age N   Maximum realtime feed age in seconds (default: 300)\n"
        << "  --allow-untimestamped-realtime  Permit a feed without a header timestamp\n"
        << "  --allow-undated-trip-updates   Permit updates without a TripDescriptor start_date\n"
        << "  --max-transfers N      Maximum vehicle changes (default: 3)\n"
        << "  --min-transfer-seconds N  Minimum interchange time (default: 120)\n"
        << "  --avoid-route ID       Exclude a GTFS route_id; repeatable\n"
        << "  --block-stop ID        Exclude a stop_id; repeatable\n"
        << "  --wheelchair-accessible  Require confirmed accessible stops and trips\n"
        << "  --max-search-states N  Bound route-search work (default: 1000000)\n"
        << "  -h, --help             Show this help\n";
}

unsigned number(const std::string& value, const std::string& flag) {
    unsigned parsed = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (value.empty() || result.ec != std::errc{} ||
        result.ptr != value.data() + value.size())
        throw std::invalid_argument("Invalid non-negative integer for " + flag + ": " + value);
    return parsed;
}

void print_stops(const atlas::TransitNetwork& network) {
    const auto all = network.stops();
    std::cout << "Registered stops (" << all.size() << "):\n";
    for (const auto& stop : all) std::cout << "  - " << stop << '\n';
}

void print_sample_journey(const atlas::Journey& journey) {
    if (journey.legs.empty()) {
        std::cout << "Origin and destination are the same. No travel is required.\n";
        return;
    }
    std::cout << "Planned journey:\n";
    for (std::size_t i = 0; i < journey.legs.size(); ++i) {
        const auto& leg = journey.legs[i];
        std::cout << "  " << (i + 1) << ". " << leg.from << " -> " << leg.to
                  << " | " << leg.line << " | " << leg.travel_minutes
                  << " min | capacity " << leg.capacity << '\n';
    }
    std::cout << "Total in-vehicle time: " << journey.total_travel_minutes << " min\n"
              << "Transfers: " << journey.transfers << '\n'
              << "Generalized routing cost: " << journey.generalized_cost_minutes << " min\n";
}

atlas::RouteOptions parse_sample_options(int argc, char** argv,
                                          std::string& from, std::string& to) {
    atlas::RouteOptions options;
    for (int i = 2; i < argc; ++i) {
        const std::string flag = argv[i];
        if (flag == "--from" || flag == "--to" || flag == "--passengers" ||
            flag == "--max-transfers" || flag == "--transfer-penalty" ||
            flag == "--avoid-line") {
            if (i + 1 >= argc) throw std::invalid_argument("Missing value for " + flag);
            const std::string value = argv[++i];
            if (value.empty()) throw std::invalid_argument("Value for " + flag + " must not be empty.");
            if (flag == "--from") from = value;
            else if (flag == "--to") to = value;
            else if (flag == "--passengers") options.passengers = number(value, flag);
            else if (flag == "--max-transfers") options.max_transfers = number(value, flag);
            else if (flag == "--transfer-penalty") options.transfer_penalty_minutes = number(value, flag);
            else options.avoided_lines.insert(value);
        } else if (flag == "-h" || flag == "--help") {
            usage(std::cout);
            std::exit(0);
        } else {
            throw std::invalid_argument("Unknown option: " + flag);
        }
    }
    if (from.empty() || to.empty())
        throw std::invalid_argument("Both --from and --to are required.");
    return options;
}

struct GtfsCliOptions {
    std::filesystem::path feed_directory;
    std::filesystem::path realtime_file;
    std::string from;
    std::string to;
    std::string date;
    std::string at;
    unsigned max_transfers{3};
    unsigned min_transfer_seconds{120};
    unsigned max_realtime_age{300};
    std::size_t max_search_states{1000000};
    bool allow_untimestamped_realtime{false};
    bool allow_undated_trip_updates{false};
    bool wheelchair_accessible{false};
    std::set<std::string> avoided_routes;
    std::set<std::string> blocked_stops;
};

GtfsCliOptions parse_gtfs_options(int argc, char** argv, int start) {
    GtfsCliOptions options;
    for (int i = start; i < argc; ++i) {
        const std::string flag = argv[i];
        if (flag == "--allow-untimestamped-realtime") {
            options.allow_untimestamped_realtime = true;
            continue;
        }
        if (flag == "--allow-undated-trip-updates") {
            options.allow_undated_trip_updates = true;
            continue;
        }
        if (flag == "--wheelchair-accessible") {
            options.wheelchair_accessible = true;
            continue;
        }
        if (flag == "--feed" || flag == "--from" || flag == "--to" ||
            flag == "--date" || flag == "--at" || flag == "--realtime" ||
            flag == "--max-transfers" || flag == "--min-transfer-seconds" ||
            flag == "--max-realtime-age" || flag == "--max-search-states" ||
            flag == "--avoid-route" || flag == "--block-stop") {
            if (i + 1 >= argc) throw std::invalid_argument("Missing value for " + flag);
            const std::string value = argv[++i];
            if (value.empty()) throw std::invalid_argument("Value for " + flag + " must not be empty.");
            if (flag == "--feed") options.feed_directory = value;
            else if (flag == "--from") options.from = value;
            else if (flag == "--to") options.to = value;
            else if (flag == "--date") options.date = value;
            else if (flag == "--at") options.at = value;
            else if (flag == "--realtime") options.realtime_file = value;
            else if (flag == "--max-transfers") options.max_transfers = number(value, flag);
            else if (flag == "--min-transfer-seconds") options.min_transfer_seconds = number(value, flag);
            else if (flag == "--max-realtime-age") options.max_realtime_age = number(value, flag);
            else if (flag == "--max-search-states") options.max_search_states = number(value, flag);
            else if (flag == "--avoid-route") options.avoided_routes.insert(value);
            else if (flag == "--block-stop") options.blocked_stops.insert(value);
        } else if (flag == "-h" || flag == "--help") {
            usage(std::cout);
            std::exit(0);
        } else {
            throw std::invalid_argument("Unknown GTFS option: " + flag);
        }
    }
    if (options.feed_directory.empty())
        throw std::invalid_argument("--feed is required.");
    return options;
}

void print_gtfs_journey(const atlas::GtfsJourney& journey) {
    if (journey.legs.empty()) {
        std::cout << "Origin and destination are the same. No travel is required.\n";
        return;
    }
    std::cout << "Earliest-arrival journey:\n";
    for (std::size_t i = 0; i < journey.legs.size(); ++i) {
        const auto& leg = journey.legs[i];
        std::cout << "  " << (i + 1) << ". " << leg.from_stop_name
                  << " [" << leg.from_stop_id << "] -> " << leg.to_stop_name
                  << " [" << leg.to_stop_id << "]"
                  << " | route " << leg.route_id;
        if (!leg.route_name.empty()) std::cout << " (" << leg.route_name << ")";
        std::cout << " | trip " << leg.trip_id
                  << " | depart " << atlas::gtfs_detail::format_gtfs_time(leg.departure_seconds)
                  << " | arrive " << atlas::gtfs_detail::format_gtfs_time(leg.arrival_seconds)
                  << '\n';
    }
    std::cout << "Departure: " << atlas::gtfs_detail::format_gtfs_time(journey.departure_seconds) << '\n'
              << "Arrival: " << atlas::gtfs_detail::format_gtfs_time(journey.arrival_seconds) << '\n'
              << "Elapsed journey time (including waiting): " << journey.elapsed_seconds() / 60
              << " min " << journey.elapsed_seconds() % 60 << " sec\n"
              << "Transfers: " << journey.transfers << '\n';
}

void run_gtfs_check(const GtfsCliOptions& options) {
    const auto feed = atlas::GtfsFeed::load(options.feed_directory);
    const auto stats = feed.stats();
    std::cout << "GTFS Schedule feed loaded successfully.\n"
              << "Stops: " << stats.stops << '\n'
              << "Routes: " << stats.routes << '\n'
              << "Trips: " << stats.trips << '\n'
              << "Stop-time records: " << stats.stop_times << '\n'
              << "Services: " << stats.services << '\n'
              << "Agency timezone: " << stats.agency_timezone << '\n';
}

void run_gtfs_route(const GtfsCliOptions& cli) {
    if (cli.from.empty() || cli.to.empty() || cli.date.empty() || cli.at.empty())
        throw std::invalid_argument("GTFS route requires --from, --to, --date, and --at.");
    auto feed = atlas::GtfsFeed::load(cli.feed_directory);
    atlas::GtfsRouteOptions options;
    options.service_date = cli.date;
    options.departure_seconds = atlas::gtfs_detail::parse_gtfs_time(cli.at, "--at");
    options.max_transfers = cli.max_transfers;
    options.minimum_transfer_seconds = cli.min_transfer_seconds;
    options.avoided_route_ids = cli.avoided_routes;
    options.blocked_stop_ids = cli.blocked_stops;
    options.maximum_search_states = cli.max_search_states;
    options.require_wheelchair_accessible = cli.wheelchair_accessible;

    if (!cli.realtime_file.empty()) {
        const auto realtime = atlas::parse_gtfs_realtime(cli.realtime_file);
        if (realtime.timestamp == 0) {
            if (!cli.allow_untimestamped_realtime)
                throw std::runtime_error(
                    "GTFS-Realtime header timestamp is missing. Refusing unverified live data. "
                    "Use --allow-untimestamped-realtime only when the feed producer documents freshness.");
            std::cerr << "Warning: applying GTFS-Realtime feed without a verifiable timestamp.\n";
        } else {
            const auto now = static_cast<std::uint64_t>(std::time(nullptr));
            if (realtime.timestamp > now + 60)
                throw std::runtime_error("GTFS-Realtime feed timestamp is more than 60 seconds in the future.");
            if (now > realtime.timestamp && now - realtime.timestamp > cli.max_realtime_age)
                throw std::runtime_error("GTFS-Realtime feed is stale; maximum allowed age is " +
                                         std::to_string(cli.max_realtime_age) + " seconds.");
        }
        const auto applied = atlas::apply_gtfs_realtime(
            feed, realtime, cli.date, cli.allow_undated_trip_updates);
        if (cli.allow_undated_trip_updates)
            std::cerr << "Warning: applying realtime trip updates that do not identify a service start_date.\n";
        options.avoided_route_ids.insert(
            realtime.no_service_route_ids.begin(), realtime.no_service_route_ids.end());
        options.blocked_stop_ids.insert(
            realtime.no_service_stop_ids.begin(), realtime.no_service_stop_ids.end());
        for (const auto& trip : realtime.no_service_trip_instances) {
            if (trip.second == cli.date)
                options.blocked_trip_ids.insert(trip.first);
        }
        std::cout << "GTFS-Realtime version: " << realtime.version << '\n'
                  << "Trip updates applied: " << applied.applied_trips << '\n'
                  << "Trips cancelled: " << applied.cancelled_trips << '\n'
                  << "Stop delays applied: " << applied.delayed_stops << '\n'
                  << "Skipped stops applied: " << applied.skipped_stops << '\n'
                  << "Ignored trip updates: " << applied.ignored_updates << '\n'
                  << "Undated trip updates ignored: " << applied.undated_updates_ignored << '\n'
                  << "Unsupported trip descriptors: " << realtime.unsupported_trip_descriptors << '\n'
                  << "Unsupported stop updates: " << realtime.unsupported_stop_updates << '\n'
                  << "NO_SERVICE alerts applied: " << realtime.no_service_alerts << '\n'
                  << "Unsupported alerts: " << realtime.unsupported_alerts << '\n'
                  << "Time-bounded alerts not applied: " << realtime.unsupported_time_bounded_alerts << '\n'
                  << "Absolute-time events not applied: "
                  << realtime.unsupported_absolute_time_events << '\n'
                  << "Non-trip entities ignored: " << realtime.ignored_entities << '\n';
    }

    std::cout << "Agency timezone: " << feed.agency_timezone()
              << " (departure time is interpreted in this timezone)\n";
    print_gtfs_journey(feed.plan(cli.from, cli.to, options));
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2 || std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") {
            usage(std::cout);
            return argc < 2 ? 2 : 0;
        }

        const std::string command = argv[1];
        if (command == "gtfs-check") {
            run_gtfs_check(parse_gtfs_options(argc, argv, 2));
            return 0;
        }
        if (command == "gtfs-route") {
            run_gtfs_route(parse_gtfs_options(argc, argv, 2));
            return 0;
        }

        const auto network = atlas::sample_network();
        if (command == "stops") {
            if (argc != 2) throw std::invalid_argument("'stops' takes no options.");
            print_stops(network);
            return 0;
        }
        if (command == "demo") {
            if (argc != 2) throw std::invalid_argument("'demo' takes no options.");
            std::cout << "Sample network: " << network.stops().size() << " stops, "
                      << network.connection_count() << " directed connections.\n";
            print_sample_journey(network.plan("Central", "Airport"));
            return 0;
        }
        if (command == "route") {
            std::string from, to;
            const auto options = parse_sample_options(argc, argv, from, to);
            print_sample_journey(network.plan(from, to, options));
            return 0;
        }
        if (command == "help") {
            usage(std::cout);
            return 0;
        }
        throw std::invalid_argument("Unknown command: " + command);
    } catch (const std::runtime_error& error) {
        std::cerr << "Routing or feed error: " << error.what() << '\n';
        return 3;
    } catch (const std::exception& error) {
        std::cerr << "Input error: " << error.what() << '\n';
        usage(std::cerr);
        return 2;
    }
}
