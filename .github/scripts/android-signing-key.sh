#!/usr/bin/env bash
# The key that the APK is signed with, for the steps after this one (RS_KEYSTORE...): the one of the repository when its
# secrets exist (KEYSTORE_BASE64, KEYSTORE_PASSWORD, KEY_ALIAS, KEY_PASSWORD), else one made now, with a warning.
#
# Every secret is trimmed of the whitespace a copy leaves around it, and piped to base64 -d without passing through a
# command argument; the keystore is then opened once with keytool, so a wrong password or alias stops the run here
# instead of producing an unsigned APK.
set -euo pipefail

keystore="${RUNNER_TEMP}/retrostation.jks"
if [[ -n "${KEYSTORE_BASE64//[[:space:]]/}" ]]; then
    for name in KEYSTORE_PASSWORD KEY_ALIAS KEY_PASSWORD; do
        value="${!name}"
        value="${value#"${value%%[![:space:]]*}"}"
        value="${value%"${value##*[![:space:]]}"}"
        [[ -n "${value}" ]] || { echo "ANDROID_KEYSTORE_BASE64 is set but its ANDROID_${name} is not" >&2; exit 1; }
        printf -v "${name}" '%s' "${value}"
    done
    printf '%s' "${KEYSTORE_BASE64}" | tr -d '[:space:]' | base64 -d > "${keystore}" \
        || { echo "ANDROID_KEYSTORE_BASE64 is not valid base64 (use: base64 -w0 retrostation.jks)" >&2; exit 1; }
    keytool -list -keystore "${keystore}" -storepass "${KEYSTORE_PASSWORD}" -alias "${KEY_ALIAS}" > /dev/null \
        || { echo "The keystore does not open with ANDROID_KEYSTORE_PASSWORD / ANDROID_KEY_ALIAS (see docs/ci.md, Secrets)" >&2; exit 1; }
    # A PKCS12 keystore has one password: keytool ignores -keypass with a warning, so the
    # key password is asked for the same way the APK will be signed with it
    keytool -certreq -keystore "${keystore}" -storepass "${KEYSTORE_PASSWORD}" -keypass "${KEY_PASSWORD}" \
        -alias "${KEY_ALIAS}" > /dev/null 2> "${RUNNER_TEMP}/keytool.err" \
        || { cat "${RUNNER_TEMP}/keytool.err" >&2; echo "ANDROID_KEY_PASSWORD is not the password of the key ${KEY_ALIAS}" >&2; exit 1; }
    echo "Signing key: the repository keystore (alias ${KEY_ALIAS})"
    keytool -list -v -keystore "${keystore}" -storepass "${KEYSTORE_PASSWORD}" -alias "${KEY_ALIAS}" | grep -m1 'SHA256:' || true
else
    KEY_ALIAS=retrostation
    KEYSTORE_PASSWORD="$(openssl rand -hex 16)"
    KEY_PASSWORD="${KEYSTORE_PASSWORD}"
    echo "::add-mask::${KEYSTORE_PASSWORD}"
    keytool -genkeypair -keystore "${keystore}" -storetype PKCS12 -storepass "${KEYSTORE_PASSWORD}" \
        -alias "${KEY_ALIAS}" -keyalg RSA -keysize 4096 -validity 36500 -dname "CN=RetroStation (CI build)"
    echo "::warning title=APK signature::The secrets ANDROID_KEYSTORE_BASE64, ANDROID_KEYSTORE_PASSWORD, ANDROID_KEY_ALIAS and ANDROID_KEY_PASSWORD do not exist: the APK is signed with a key made for this build, and Android will not install it over an APK of another build (see docs/ci.md)."
fi
{
    echo "RS_KEYSTORE=${keystore}"
    echo "RS_KEYSTORE_PASSWORD=${KEYSTORE_PASSWORD}"
    echo "RS_KEY_ALIAS=${KEY_ALIAS}"
    echo "RS_KEY_PASSWORD=${KEY_PASSWORD}"
} >> "${GITHUB_ENV}"
