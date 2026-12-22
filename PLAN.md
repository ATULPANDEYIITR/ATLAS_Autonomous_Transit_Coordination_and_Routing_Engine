# ATLAS implementation plan

## Definition of done

- [x] Preserve the starting repository state before edits.
- [x] Implement a reusable C++17 transit graph and route planner.
- [x] Validate stop names, connection travel times, capacities, and passenger inputs.
- [x] Support transfer limits, transfer penalties, excluded lines, and inactive services.
- [x] Provide a usable CLI for listing stops, planning routes, and running a demo.
- [x] Add native unit tests for core routing and invalid-input cases.
- [x] Configure CMake install and test targets.
- [x] Add cross-platform CI for build and test.
- [x] Document installation, usage, configuration, architecture, limits, and troubleshooting.
- [x] Add a container build recipe for distribution.
- [ ] Validate the Docker image in an environment with Docker available.
- [ ] Integrate an authoritative real-world transit feed before any operational deployment.
- [ ] Add schedule-aware and real-time routing only after feed contracts and service requirements are defined.

## Prioritized milestones

1. **Core engine:** graph representation, route search, capacity and transfer constraints, service availability.
2. **Developer experience:** CLI, CMake targets, unit tests, Python launcher.
3. **Quality gates:** compiler warnings, CI matrix, input and failure handling.
4. **Documentation and packaging:** README, changelog, environment template, ignore rules, container recipe.
5. **Operational integration (out of current scope):** validated feeds, realtime updates, data governance, monitoring, and separately authorized dispatch interfaces.

## Decisions

- Use standard C++17 and the standard library to avoid new runtime dependencies.
- Optimize generalized journey cost (travel time plus configurable transfer penalties), then travel time and transfer count.
- Use a synthetic network as an explicit demo fixture, not as a representation of a real city.
- Keep the current deliverable as an advisory CLI. No live-service or vehicle-control integration is assumed.
