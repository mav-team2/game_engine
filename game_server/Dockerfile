# ── Build Stage ────────────────────────────────────────────────────────
FROM ubuntu:22.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y \
    build-essential cmake git \
    libssl-dev zlib1g-dev \
    libprotobuf-dev protobuf-compiler libprotoc-dev \
    && rm -rf /var/lib/apt/lists/*

# Build hiredis
RUN git clone --depth 1 -b v1.2.0 https://github.com/redis/hiredis.git /tmp/hiredis && \
    cd /tmp/hiredis && \
    make -j$(nproc) && make install && ldconfig

# Build redis-plus-plus
RUN git clone --depth 1 -b 1.3.12 https://github.com/sewenew/redis-plus-plus.git /tmp/redis-pp && \
    cd /tmp/redis-pp && mkdir build && cd build && \
    cmake -DCMAKE_BUILD_TYPE=Release \
          -DREDIS_PLUS_PLUS_BUILD_TEST=OFF \
          -DREDIS_PLUS_PLUS_BUILD_STATIC=ON \
          -DREDIS_PLUS_PLUS_BUILD_SHARED=OFF \
          .. && \
    make -j$(nproc) && make install && ldconfig

# Copy game server source
COPY . /build/game_server
WORKDIR /build/game_server

# Configure and build
RUN cmake -B build -DCMAKE_BUILD_TYPE=Release && \
    cmake --build build -j$(nproc)

# ── Runtime Stage ─────────────────────────────────────────────────────
FROM ubuntu:22.04

RUN apt-get update && apt-get install -y \
    libssl3 zlib1g \
    libprotobuf-lite23 libprotobuf23 \
    && rm -rf /var/lib/apt/lists/*

COPY --from=builder /build/game_server/build/game_server /usr/local/bin/game_server
# COPY --from=builder /usr/local/lib/libhiredis* /usr/local/lib/
# COPY --from=builder /usr/local/lib/libredis* /usr/local/lib/

COPY --from=builder /usr/local/lib/libhiredis.so* /usr/lib/x86_64-linux-gnu/
COPY --from=builder /usr/local/lib/libredis*      /usr/lib/x86_64-linux-gnu/


# RUN echo "/usr/local/lib" > /etc/ld.so.conf.d/usr-local.conf && ldconfig

RUN ldconfig

EXPOSE 9001

CMD ["game_server"]
