#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace atlas {

struct Connection {
    std::string from, to, line;
    unsigned travel_minutes{}, capacity{};
    bool active{true};
};

struct RouteOptions {
    unsigned passengers{1}, max_transfers{3}, transfer_penalty_minutes{4};
    std::set<std::string> avoided_lines;
};

struct JourneyLeg {
    std::string from, to, line;
    unsigned travel_minutes{}, capacity{};
};

struct Journey {
    std::vector<JourneyLeg> legs;
    unsigned total_travel_minutes{}, transfers{}, generalized_cost_minutes{};
};

class TransitNetwork {
public:
    void add_stop(const std::string& name) {
        const auto clean = trim(name);
        if (clean.empty()) throw std::invalid_argument("Stop name must not be empty.");
        stops_.insert(clean);
        adjacency_.try_emplace(clean);
    }

    void add_connection(const std::string& from, const std::string& to,
                        const std::string& line, unsigned minutes,
                        unsigned capacity, bool bidirectional = true) {
        const auto clean_line = trim(line);
        if (!has_stop(from) || !has_stop(to))
            throw std::invalid_argument("Both connection endpoints must be registered stops.");
        if (clean_line.empty()) throw std::invalid_argument("Transit line name must not be empty.");
        if (minutes == 0 || minutes > 1440)
            throw std::invalid_argument("Travel time must be between 1 and 1440 minutes.");
        if (capacity == 0) throw std::invalid_argument("Connection capacity must be greater than zero.");
        add_directed_connection(from, to, clean_line, minutes, capacity);
        if (bidirectional && from != to)
            add_directed_connection(to, from, clean_line, minutes, capacity);
    }

    void set_line_active(const std::string& line, bool active) {
        const auto clean = trim(line);
        if (clean.empty()) throw std::invalid_argument("Transit line name must not be empty.");
        bool found = false;
        for (auto& connection : connections_) {
            if (connection.line == clean) {
                connection.active = active;
                found = true;
            }
        }
        if (!found) throw std::invalid_argument("Unknown transit line: " + clean);
    }

    bool has_stop(const std::string& name) const {
        return stops_.find(trim(name)) != stops_.end();
    }

    std::vector<std::string> stops() const { return {stops_.begin(), stops_.end()}; }
    std::size_t connection_count() const noexcept { return connections_.size(); }

    Journey plan(const std::string& origin, const std::string& destination,
                 const RouteOptions& options = {}) const {
        const auto from = trim(origin);
        const auto to = trim(destination);
        if (from.empty() || to.empty())
            throw std::invalid_argument("Origin and destination must not be empty.");
        if (!has_stop(from)) throw std::invalid_argument("Unknown origin stop: " + from);
        if (!has_stop(to)) throw std::invalid_argument("Unknown destination stop: " + to);
        if (options.passengers == 0)
            throw std::invalid_argument("Passenger count must be greater than zero.");
        if (from == to) return Journey{};

        using State = std::tuple<std::string, std::string, unsigned>;
        struct Label { unsigned score{}, minutes{}; };
        struct QueueItem {
            unsigned score{}, minutes{};
            State state;
            bool operator>(const QueueItem& other) const {
                return std::tie(score, minutes, state) >
                       std::tie(other.score, other.minutes, other.state);
            }
        };

        const State start{from, "", 0};
        std::map<State, Label> best;
        std::map<State, std::pair<State, std::size_t>> parent;
        std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> queue;
        best.emplace(start, Label{});
        queue.push(QueueItem{0, 0, start});

        while (!queue.empty()) {
            const auto current = queue.top();
            queue.pop();
            const auto known = best.find(current.state);
            if (known == best.end() || known->second.score != current.score ||
                known->second.minutes != current.minutes) continue;

            const auto& stop = std::get<0>(current.state);
            const auto& last_line = std::get<1>(current.state);
            const auto transfers = std::get<2>(current.state);
            const auto outgoing = adjacency_.find(stop);
            if (outgoing == adjacency_.end()) continue;

            for (const auto edge_index : outgoing->second) {
                const auto& edge = connections_.at(edge_index);
                if (!edge.active || options.avoided_lines.count(edge.line) != 0 ||
                    edge.capacity < options.passengers) continue;
                const bool transfer = !last_line.empty() && last_line != edge.line;
                const unsigned next_transfers = transfers + (transfer ? 1U : 0U);
                if (next_transfers > options.max_transfers) continue;
                const unsigned next_minutes = current.minutes + edge.travel_minutes;
                const unsigned next_score = current.score + edge.travel_minutes +
                    (transfer ? options.transfer_penalty_minutes : 0U);
                const State next{edge.to, edge.line, next_transfers};
                const Label candidate{next_score, next_minutes};
                const auto previous = best.find(next);
                const bool improves = previous == best.end() ||
                    std::tie(candidate.score, candidate.minutes) <
                    std::tie(previous->second.score, previous->second.minutes);
                if (improves) {
                    best[next] = candidate;
                    parent[next] = {current.state, edge_index};
                    queue.push(QueueItem{next_score, next_minutes, next});
                }
            }
        }

        bool found = false;
        State finish;
        Label finish_label{};
        for (const auto& entry : best) {
            if (std::get<0>(entry.first) != to) continue;
            if (!found || std::tie(entry.second.score, entry.second.minutes,
                                   std::get<2>(entry.first)) <
                          std::tie(finish_label.score, finish_label.minutes,
                                   std::get<2>(finish))) {
                found = true;
                finish = entry.first;
                finish_label = entry.second;
            }
        }
        if (!found)
            throw std::runtime_error("No feasible route is available for the requested constraints.");

        std::vector<std::size_t> path;
        auto cursor = finish;
        while (cursor != start) {
            const auto step = parent.find(cursor);
            if (step == parent.end()) throw std::logic_error("Route reconstruction failed.");
            path.push_back(step->second.second);
            cursor = step->second.first;
        }
        std::reverse(path.begin(), path.end());

        Journey journey;
        journey.total_travel_minutes = finish_label.minutes;
        journey.transfers = std::get<2>(finish);
        journey.generalized_cost_minutes = finish_label.score;
        for (const auto edge_index : path) {
            const auto& edge = connections_.at(edge_index);
            journey.legs.push_back({edge.from, edge.to, edge.line,
                                    edge.travel_minutes, edge.capacity});
        }
        return journey;
    }

private:
    static std::string trim(const std::string& value) {
        const auto first = std::find_if_not(value.begin(), value.end(),
            [](unsigned char ch) { return std::isspace(ch) != 0; });
        const auto last = std::find_if_not(value.rbegin(), value.rend(),
            [](unsigned char ch) { return std::isspace(ch) != 0; }).base();
        return first >= last ? std::string{} : std::string(first, last);
    }

    void add_directed_connection(const std::string& from, const std::string& to,
                                 const std::string& line, unsigned minutes,
                                 unsigned capacity) {
        const auto index = connections_.size();
        connections_.push_back({from, to, line, minutes, capacity, true});
        adjacency_[from].push_back(index);
    }

    std::set<std::string> stops_;
    std::vector<Connection> connections_;
    std::map<std::string, std::vector<std::size_t>> adjacency_;
};

inline TransitNetwork sample_network() {
    TransitNetwork network;
    for (const auto& stop : {"Central", "Museum", "University", "Market", "Airport", "Harbor"})
        network.add_stop(stop);
    network.add_connection("Central", "Museum", "Blue Metro", 5, 80);
    network.add_connection("Museum", "University", "Blue Metro", 8, 80);
    network.add_connection("Central", "Market", "Route 12 Bus", 12, 45);
    network.add_connection("Market", "University", "Route 12 Bus", 10, 45);
    network.add_connection("University", "Airport", "Airport Express", 18, 60);
    network.add_connection("Market", "Airport", "Airport Express", 25, 60);
    network.add_connection("Museum", "Harbor", "Tram", 12, 30);
    network.add_connection("Harbor", "Airport", "Tram", 15, 30);
    return network;
}

}  // namespace atlas
