FROM ubuntu:26.04 AS runtime-base
RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --system --uid 10001 --home-dir /data --shell /usr/sbin/nologin deepsuki \
    && mkdir -p /data /opt/deepsuki \
    && chown deepsuki:deepsuki /data
ENV HOME=/data \
    CLICOLOR_FORCE=1
COPY deploy/qqnt/entrypoint.sh /usr/local/bin/deepsuki-qqnt-entrypoint
COPY LICENSE /usr/share/licenses/deepsuki/LICENSE
RUN chmod 755 /usr/local/bin/deepsuki-qqnt-entrypoint
WORKDIR /data
EXPOSE 5700
ENTRYPOINT ["/usr/local/bin/deepsuki-qqnt-entrypoint"]
CMD ["--config", "/data/config.json"]

FROM ubuntu:26.04 AS build
WORKDIR /src
RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl git patchelf python3 unzip xz-utils \
    && rm -rf /var/lib/apt/lists/*
COPY scripts/install_mcpp.sh scripts/mcpp_binary.py ./scripts/
RUN sh scripts/install_mcpp.sh /opt/mcpp
ENV PATH="/opt/mcpp/bin:${PATH}" \
    MCPP_TOOLCHAIN=llvm@latest \
    MCPP_SYSROOT=glibc@system \
    DEEPSUKI_MCPP_DISTRIBUTE=1
COPY mcpp.toml build.mcpp ./
COPY qqnt ./qqnt
# OpenSSL, zlib, c-ares, Trantor, and SKP_Silk_SDK (silk_codec) are managed by mcpp.toml.
RUN python3 scripts/mcpp_binary.py /out/qqnt_onebot

# Ultra-slim OpenKal runtime stage (build with: --target runtime-openkal).
# Requires compat.trantor OpenKal support (KQueue.cc <sys/event.h> fix in mcpplibs/mwrap).
FROM build AS build-openkal
ARG OPENKAL_TARGET=x86_64-openkal
RUN mcpp pack --target "${OPENKAL_TARGET}" --pkg-format okb -o /out-openkal/

FROM runtime-base AS runtime-openkal
COPY --from=build-openkal /out-openkal/qqnt_onebot.okb /opt/deepsuki/qqnt_onebot.okb
# Supply okrun from openkal-tools at build time or package step.
COPY --from=build-openkal /opt/mcpp/bin/okrun /usr/local/bin/okrun
RUN chmod 755 /usr/local/bin/okrun

# Default native mcpp runtime stage (works immediately while compat.trantor OpenKal fix lands).
FROM runtime-base AS runtime
COPY --from=build /out/qqnt_onebot /usr/local/bin/qqnt_onebot
RUN chmod 755 /usr/local/bin/qqnt_onebot \
    && /usr/local/bin/qqnt_onebot --help >/dev/null
