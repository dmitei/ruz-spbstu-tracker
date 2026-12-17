FROM debian:trixie-slim AS builder
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    build-essential \
    cmake \
    ninja-build \
    git \
    pkg-config \
    libssl-dev \
    libpq-dev \
    nlohmann-json3-dev \
    libgtest-dev \
    && update-ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /ruz-tracker
COPY . .
# Use the project's FTXUI version. Debian's FTXUI 5 drops tasks posted before Loop().
RUN cmake --preset release && cmake --build --preset release -j

FROM debian:trixie-slim AS server
RUN apt-get update && apt-get install -y --no-install-recommends \
    libpq5 \
    libssl3 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*
COPY --from=builder /ruz-tracker/build/release/src/server/server /usr/local/bin/server
EXPOSE 8080
ENTRYPOINT ["server"]

FROM debian:trixie-slim AS client
RUN apt-get update && apt-get install -y --no-install-recommends \
    libssl3 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=builder /ruz-tracker/build/release/src/client/client /usr/local/bin/client
ENTRYPOINT ["client"]
