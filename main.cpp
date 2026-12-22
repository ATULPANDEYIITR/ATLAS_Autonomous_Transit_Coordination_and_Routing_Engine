#include "atlas/network.hpp"

#include <charconv>
#include <cstdlib>
#include <iostream>
#include <string>
#include <system_error>

namespace {
void usage(std::ostream& out) {
    out << "ATLAS - Autonomous Transit Coordination and Routing Engine\n\n"
        << "Usage:\n  atlas demo\n  atlas stops\n"
        << "  atlas route --from STOP --to STOP [options]\n\n"
        << "Options:\n"
        << "  --passengers N         Required capacity (default: 1)\n"
        << "  --max-transfers N      Maximum line changes (default: 3)\n"
        << "  --transfer-penalty N   Added minutes per line change (default: 4)\n"
        << "  --avoid-line NAME      Exclude a line; repeatable\n"
        << "  -h, --help             Show this help\n";
}

unsigned number(const std::string& value, const std::string& flag) {
    unsigned parsed = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (value.empty() || result.ec != std::errc{} || result.ptr != value.data() + value.size())
        throw std::invalid_argument("Invalid non-negative integer for " + flag + ": " + value);
    return parsed;
}

void print_stops(const atlas::TransitNetwork& network) {
    const auto all = network.stops();
    std::cout << "Registered stops (" << all.size() << "):\n";
    for (const auto& stop : all) std::cout << "  - " << stop << '\n';
}

void print_journey(const atlas::Journey& journey) {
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

atlas::RouteOptions parse_options(int argc, char** argv, std::string& from, std::string& to) {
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
}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2 || std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") {
            usage(std::cout);
            return argc < 2 ? 2 : 0;
        }
        const std::string command = argv[1];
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
            print_journey(network.plan("Central", "Airport"));
            return 0;
        }
        if (command == "route") {
            std::string from, to;
            const auto options = parse_options(argc, argv, from, to);
            print_journey(network.plan(from, to, options));
            return 0;
        }
        if (command == "help") {
            usage(std::cout);
            return 0;
        }
        throw std::invalid_argument("Unknown command: " + command);
    } catch (const std::runtime_error& error) {
        std::cerr << "Routing error: " << error.what() << '\n';
        return 3;
    } catch (const std::exception& error) {
        std::cerr << "Input error: " << error.what() << '\n';
        usage(std::cerr);
        return 2;
    }
}
