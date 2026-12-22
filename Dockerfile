FROM gcc:14-bookworm AS build

RUN apt-get update \
    && apt-get install -y --no-install-recommends cmake \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .
RUN cmake -S . -B /build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build /build --config Release --parallel \
    && mkdir -p /runtime-libs \
    && cp "$(g++ -print-file-name=libstdc++.so.6)" /runtime-libs/ \
    && cp "$(gcc -print-file-name=libgcc_s.so.1)" /runtime-libs/

FROM debian:bookworm-slim
COPY --from=build /build/atlas /usr/local/bin/atlas
COPY --from=build /runtime-libs/ /usr/local/lib/atlas/
ENV LD_LIBRARY_PATH=/usr/local/lib/atlas
ENTRYPOINT ["atlas"]
CMD ["demo"]
