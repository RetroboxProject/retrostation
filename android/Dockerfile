# The APK of Android: see build.sh
FROM debian:bookworm AS build
SHELL ["/bin/bash", "-c"]
ENV ANDROID_HOME=/opt/android-sdk
WORKDIR /src
COPY packaging/install-android-deps.sh packaging/
COPY android/app/build.gradle.kts android/app/
COPY android/gradle/wrapper android/gradle/wrapper
RUN packaging/install-android-deps.sh
COPY . .
ARG PKG_VERSION VERSION_CODE ABI
# (Gradle keeps there what it downloads: its JDK and the libraries)
RUN --mount=type=secret,id=env --mount=type=secret,id=keystore --mount=type=cache,target=/root/.gradle \
    . /run/secrets/env && packaging/build-apk.sh "${ABI}" /dist

FROM scratch
COPY --from=build /dist /
