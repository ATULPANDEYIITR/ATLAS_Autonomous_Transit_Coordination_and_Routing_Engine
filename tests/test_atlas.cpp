#include "atlas/network.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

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
    try { function(); check(false, name); }
    catch (const std::exception&) { check(true, name); }
}
}

int main() {
    const auto network = atlas::sample_network();
    const auto fastest = network.plan("Central", "Airport");
    check(fastest.total_travel_minutes == 31, "fastest sample journey");
    check(fastest.transfers == 1, "line-change count");
    check(fastest.legs.size() == 3, "journey leg reconstruction");

    atlas::RouteOptions excluded;
    excluded.avoided_lines.insert("Blue Metro");
    const auto alternative = network.plan("Central", "Airport", excluded);
    check(alternative.legs.front().line == "Route 12 Bus", "avoided-line constraint");

    atlas::RouteOptions no_transfers;
    no_transfers.max_transfers = 0;
    const auto direct = network.plan("Central", "Market", no_transfers);
    check(direct.transfers == 0, "maximum transfer constraint");
    check(network.plan("Central", "Central").legs.empty(), "same-stop journey");

    check_throws([&] { network.plan("Unknown", "Airport"); }, "unknown origin validation");
    check_throws([&] { network.plan("Central", "Unknown"); }, "unknown destination validation");
    check_throws([&] {
        atlas::RouteOptions invalid;
        invalid.passengers = 0;
        network.plan("Central", "Airport", invalid);
    }, "zero passenger validation");

    check_throws([&] {
        atlas::RouteOptions insufficient;
        insufficient.passengers = 35;
        network.plan("Central", "Harbor", insufficient);
    }, "capacity constraint");
    check_throws([&] {
        atlas::TransitNetwork empty;
        empty.add_stop("   ");
    }, "blank stop validation");

    atlas::TransitNetwork validation;
    validation.add_stop("A");
    validation.add_stop("B");
    check_throws([&] { validation.add_connection("A", "B", "Line", 0, 10); },
                 "zero travel time validation");
    check_throws([&] { validation.add_connection("A", "B", "Line", 5, 0); },
                 "zero capacity validation");

    auto closed = atlas::sample_network();
    closed.set_line_active("Blue Metro", false);
    atlas::RouteOptions constrained;
    constrained.max_transfers = 0;
    check_throws([&] { closed.plan("Central", "Airport", constrained); },
                 "no route under impossible constraints");
    check_throws([&] { closed.set_line_active("Missing Line", false); },
                 "unknown line validation");

    if (failures != 0) {
        std::cerr << failures << " test(s) failed.\n";
        return EXIT_FAILURE;
    }
    std::cout << "All ATLAS tests passed.\n";
    return EXIT_SUCCESS;
}
