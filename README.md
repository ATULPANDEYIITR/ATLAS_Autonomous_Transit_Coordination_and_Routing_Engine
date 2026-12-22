# ATLAS: Autonomous Transit Coordination and Routing Engine

ATLAS is a dependency-free C++17 transit route-planning engine with a command-line interface. It plans journeys across a sample multi-line transit network while enforcing passenger-capacity, transfer-count, service-availability, and avoided-line constraints.

> **Operational boundary:** the included network is synthetic demonstration data. ATLAS is an advisory route-planning core, not a live transit control system. It does not ingest real-time vehicle feeds, issue vehicle commands, sell tickets, or guarantee passenger capacity on a real service. Do not use the sample network for operational dispatch decisions.

## Features

- Multi-line shortest-path planning using a Dijkstra-style search over stop, previous-line, and transfer-count states.
- Transfer penalties to balance in-vehicle time against line changes.
- Passenger-capacity filtering, maximum-transfer constraints, and line exclusions.
- Service-line activation/deactivation through the C++ API.
- Input validation and explicit errors for unknown stops, invalid capacities, and infeasible journeys.
- C++17 implementation with no third-party runtime dependencies.
- CMake build, native unit tests, GitHub Actions CI, and an optional container image.

## Requirements

- CMake 3.20 or newer.
- A C++17 compiler (GCC 10+, Clang 10+, or a current MSVC toolchain).
- Python 3.10+ only when using the optional Python launcher.

## Build

From the repository root:

\`\`\`sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
\`\`\`

The executable is build/atlas on Linux/macOS and typically build/Release/atlas.exe on Windows.

## Usage

List sample stops:

\`\`\`sh
./build/atlas stops
\`\`\`

Run the built-in journey demonstration:

\`\`\`sh
./build/atlas demo
\`\`\`

Plan a route:

\`\`\`sh
./build/atlas route --from Central --to Airport
\`\`\`

Apply passenger and transfer constraints:

\`\`\`sh
./build/atlas route --from Central --to Airport --passengers 40 --max-transfers 1
\`\`\`

Avoid transit lines:

\`\`\`sh
./build/atlas route --from Central --to Airport --avoid-line "Blue Metro" --avoid-line Tram
\`\`\`

Show help:

\`\`\`sh
./build/atlas --help
\`\`\`

The optional Python launcher forwards arguments to the CMake-built executable:

\`\`\`sh
python main.py demo
python main.py route --from Central --to Airport --passengers 20
\`\`\`

Build the executable before using the launcher.

## Sample network

The demonstration graph contains six stops: Central, Museum, University, Market, Airport, and Harbor. It includes Blue Metro, Route 12 Bus, Airport Express, and Tram connections. Bidirectional links are created by default in the sample data.

The default Central-to-Airport plan uses Blue Metro to University and Airport Express to the destination. Its sample in-vehicle time is 31 minutes with one line change. Results are deterministic for the bundled graph and default options.

## Routing model

The planner searches states represented by (stop, previous line, transfers). Each connection contributes its travel time. Changing lines adds the configured transfer penalty to the generalized routing cost. A connection is eligible only when it is active, is not excluded, and has enough configured capacity for the requested passenger count.

The selected route minimizes generalized cost, then in-vehicle time, then transfer count. The reported in-vehicle time excludes the transfer penalty; generalized routing cost includes it.

## C++ API

The reusable network interface is in include/atlas/network.hpp:

- TransitNetwork::add_stop(...)
- TransitNetwork::add_connection(...)
- TransitNetwork::set_line_active(...)
- TransitNetwork::plan(origin, destination, options)
- TransitNetwork::stops()

RouteOptions controls passenger count, maximum transfers, transfer penalty, and excluded lines. The library validates inputs and throws standard C++ exceptions for invalid or infeasible requests.

## Tests

Build and run the native unit tests:

\`\`\`sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
\`\`\`

Tests cover shortest-path selection, transfer counting, line exclusions, transfer limits, capacity filtering, identical endpoints, invalid stops, invalid connection data, inactive lines, and infeasible journeys.

## Configuration

No environment variables, API keys, or external services are required by the current sample implementation. .env.example is intentionally documentation-only. Add configuration only when a real data adapter or service integration is introduced; do not commit credentials.

## Architecture

- include/atlas/network.hpp: network model, validation, route options, path search, and sample graph.
- main.cpp: command parsing and human-readable output.
- tests/test_atlas.cpp: native unit tests.
- main.py: optional launcher for the CMake-built binary.
- CMakeLists.txt: build, test, and install targets.
- .github/workflows/ci.yml: Linux and Windows build/test pipeline.

## Container build

An optional multi-stage Dockerfile packages the CLI:

\`\`\`sh
docker build -t atlas:local .
docker run --rm atlas:local demo
docker run --rm atlas:local route --from Central --to Airport --passengers 2
\`\`\`

The container is a distribution format for the command-line program. It does not expose a network service.

## Troubleshooting

- **CMake is too old:** install CMake 3.20 or newer, then rerun the configure command.
- **Compiler not found:** install a C++17 compiler and ensure CMake can discover it.
- **No route found:** check stop spelling, passenger capacity, excluded lines, and the maximum-transfer setting.
- **Launcher cannot find ATLAS:** configure and build the project first; the launcher searches common single- and multi-configuration CMake output paths.
- **Tests are missing:** configure with -DBUILD_TESTING=ON and rebuild.
- **Docker command unavailable:** Docker is optional; use the native CMake build instead.

## Scope and next integration boundary

The current repository supplies a tested routing core and sample graph. Before operational use, integrate validated transit-feed data, real-time service status, schedule and accessibility constraints, authenticated data ingestion, observability, and domain-specific safety review. Keep vehicle actuation and operational dispatch behind separately authorized, audited systems.
