FROM ubuntu:26.04 AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates libssl3t64 libstdc++6 zlib1g libcares2 \
    && rm -rf /var/lib/apt/lists/*

FROM runtime AS dependencies
# Select the newest native compiler pair, not cross or multilib packages.
RUN apt-get update \
    && cxx="$(apt-cache pkgnames | grep -E '^g[+][+]-[0-9]+$' | sort -V | tail -n 1)" \
    && test -n "$cxx" \
    && apt-get install -y --no-install-recommends \
        "$cxx" ninja-build curl python3-venv \
        libssl-dev zlib1g-dev nlohmann-json3-dev libc-ares-dev \
    && ln -s "/usr/bin/gcc-${cxx#g++-}" /usr/local/bin/gcc \
    && ln -s "/usr/bin/$cxx" /usr/local/bin/g++ \
    && rm -rf /var/lib/apt/lists/*
ENV CC=gcc CXX=g++
# Ubuntu's CMake predates non-experimental import std support.
ENV PATH="/opt/cmake/bin:${PATH}" CMAKE_BUILD_PARALLEL_LEVEL=4
RUN python3 -m venv /opt/cmake \
    && pip install --no-cache-dir --only-binary=:all: 'cmake>=4.5'

# Match the source archive verified by scripts/build_release.py.
ARG TRANTOR_TAG=v1.5.28
ARG TRANTOR_SHA256=8e3e493427a1704ee0d8cacb65e61b544d4b3a7159f5a4e55517272e1fb25c8f
RUN curl -fsSL -o /tmp/trantor.tar.gz \
        "https://github.com/an-tao/trantor/archive/refs/tags/${TRANTOR_TAG}.tar.gz" \
    && echo "${TRANTOR_SHA256}  /tmp/trantor.tar.gz" | sha256sum -c - \
    && tar -xzf /tmp/trantor.tar.gz -C /tmp \
    && cmake -S "/tmp/trantor-${TRANTOR_TAG#v}" -B /tmp/trantor-build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DBUILD_SHARED_LIBS=OFF \
    && cmake --build /tmp/trantor-build \
    && cmake --install /tmp/trantor-build \
    && rm -rf /tmp/trantor.tar.gz /tmp/trantor-build "/tmp/trantor-${TRANTOR_TAG#v}"

ARG SILK_COMMIT=a14c7b07aa4a313238a6d9fd7cef4e11e74ec206
ARG SILK_SHA256=354737b6cca4c8357b3d09a8b8ca6a2294ae6281dbb5f471aa7c72caa0d1c8ce
COPY scripts/build_silk.py /tmp/build_silk.py
RUN curl -fsSL -o /tmp/silk-codec.tar.gz \
        "https://github.com/foyoux/silk-codec/archive/${SILK_COMMIT}.tar.gz" \
    && echo "${SILK_SHA256}  /tmp/silk-codec.tar.gz" | sha256sum -c - \
    && tar -xzf /tmp/silk-codec.tar.gz -C /tmp \
    && python3 -c "import pathlib, sys; sys.path.insert(0, '/tmp'); import build_silk; pathlib.Path('/tmp/silk-codec-${SILK_COMMIT}/CMakeLists.txt').write_text(build_silk.SILK_CMAKE)" \
    && cmake -S "/tmp/silk-codec-${SILK_COMMIT}" -B /tmp/silk-build -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local -DCMAKE_INSTALL_LIBDIR=lib \
    && cmake --build /tmp/silk-build \
    && cmake --install /tmp/silk-build \
    && rm -rf /tmp/silk-codec.tar.gz /tmp/silk-build "/tmp/silk-codec-${SILK_COMMIT}" /tmp/build_silk.py

FROM dependencies AS build
WORKDIR /src
COPY scripts/install_mcpp.sh scripts/mcpp_binary.py ./scripts/
RUN apt-get update \
    && apt-get install -y --no-install-recommends git patchelf unzip xz-utils \
    && rm -rf /var/lib/apt/lists/* \
    && sh scripts/install_mcpp.sh /opt/mcpp
ENV PATH="/opt/mcpp/bin:${PATH}"
COPY mcpp.toml build.mcpp ./
COPY qqnt ./qqnt
RUN python3 scripts/mcpp_binary.py /out/qqnt_onebot

FROM runtime
RUN useradd --system --uid 10001 --home-dir /data --shell /usr/sbin/nologin deepsuki \
    && mkdir -p /data && chown deepsuki:deepsuki /data
ENV HOME=/data \
    CLICOLOR_FORCE=1
COPY --from=build /out/qqnt_onebot /usr/local/bin/qqnt_onebot
COPY deploy/qqnt/entrypoint.sh /usr/local/bin/deepsuki-qqnt-entrypoint
COPY LICENSE /usr/share/licenses/deepsuki/LICENSE
RUN chmod 755 /usr/local/bin/qqnt_onebot /usr/local/bin/deepsuki-qqnt-entrypoint
RUN /usr/local/bin/qqnt_onebot --help >/dev/null
WORKDIR /data
EXPOSE 5700
ENTRYPOINT ["/usr/local/bin/deepsuki-qqnt-entrypoint"]
CMD ["--config", "/data/config.json"]
