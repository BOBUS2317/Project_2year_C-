FROM debian:trixie-slim AS build

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        ca-certificates cmake g++ git ninja-build \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY CMakeLists.txt ./
COPY cmake/ cmake/
COPY include/ include/
COPY src/ src/
COPY apps/ apps/

RUN cmake -S . -B /build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DPARTICLES_BUILD_TESTS=OFF \
        -DPARTICLES_BUILD_BENCH=OFF \
        -DPARTICLES_NATIVE=OFF \
    && cmake --build /build --target particles_cli --parallel 2

FROM debian:trixie-slim AS runtime

RUN apt-get update \
    && apt-get install -y --no-install-recommends libstdc++6 \
    && rm -rf /var/lib/apt/lists/*

COPY --from=build /build/particles_cli /usr/local/bin/particles_cli
COPY LICENSE /usr/share/doc/particles/LICENSE

# На обычной Linux-установке это первый пользователь. Compose позволяет
# задать другие UID/GID, чтобы выходные файлы оставались доступны владельцу.
USER 1000:1000
WORKDIR /workspace
ENTRYPOINT ["particles_cli"]
CMD ["demo"]
