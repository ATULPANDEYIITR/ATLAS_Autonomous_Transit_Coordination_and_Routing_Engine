FROM gcc:14-bookworm AS build

RUN apt-get update \
    && apt-get install -y --no-install-recommends cmake \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .
RUN cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build /build --config Release --parallel

FROM debian:bookworm-slim
COPY --from=build /build/atlas /usr/local/bin/atlas
ENTRYPOINT ["atlas"]
CMD ["demo"]
