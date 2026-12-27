# The AppImage of Linux: see build.sh
FROM debian:bookworm AS build
SHELL ["/bin/bash", "-c"]
WORKDIR /src
COPY packaging/install-build-deps.sh packaging/
RUN packaging/install-build-deps.sh
COPY . .
ARG PKG_VERSION GITHUB_SHA
RUN --mount=type=secret,id=env \
    . /run/secrets/env && packaging/build.sh && packaging/build-appimage.sh . /dist

FROM scratch
COPY --from=build /dist /
