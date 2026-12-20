#!/usr/bin/env bash
# Make (or check) the keystore that signs the Android APKs and print the four repository secrets.
#
#   scripts/android-signing-key.sh [KEYSTORE]      (default: retrostation.jks)
#
# The password is taken from RS_KEY_PASSWORD (the same name as the Gradle build reads) so that it
# stays out of the history and out of the process list; without it, keytool asks for it.
#
# Keep the keystore: Android installs an APK over another only when both are signed with the same
# key, and a lost keystore means uninstalling the app before installing the next APK.
set -euo pipefail

KEYSTORE="${1:-retrostation.jks}"
ALIAS="${RS_KEY_ALIAS:-retrostation}"
PASS="${RS_KEY_PASSWORD:-}"

say() { echo "$*" >&2; }

[[ -f "${KEYSTORE}" ]] || {
    say "Making ${KEYSTORE} (alias ${ALIAS}, RSA 4096, valid for 100 years)"
    if [[ -n "${PASS}" ]]; then
        keytool -genkeypair -keystore "${KEYSTORE}" -storetype PKCS12 -alias "${ALIAS}" \
            -keyalg RSA -keysize 4096 -validity 36500 -dname "CN=RetroStation, O=RetroStation" \
            -storepass:env RS_KEY_PASSWORD
    else
        keytool -genkeypair -keystore "${KEYSTORE}" -storetype PKCS12 -alias "${ALIAS}" \
            -keyalg RSA -keysize 4096 -validity 36500 -dname "CN=RetroStation, O=RetroStation"
    fi
}

# The password keytool signed it with: the one given, or asked for now (it is read once, checked
# once, and never printed).
if [[ -z "${PASS}" ]]; then
    read -rsp "Keystore password: " PASS; echo >&2
fi

keytool -list -keystore "${KEYSTORE}" -storepass "${PASS}" -alias "${ALIAS}" > /dev/null 2>&1 \
    || { say "The keystore ${KEYSTORE} does not open with that password / alias ${ALIAS}"; exit 1; }
keytool -certreq -keystore "${KEYSTORE}" -storepass "${PASS}" -keypass "${PASS}" -alias "${ALIAS}" > /dev/null 2>&1 \
    || { say "The key ${ALIAS} of ${KEYSTORE} has another password (a PKCS12 keystore has only one: make it so)"; exit 1; }

say ""
say "Repository secrets (Settings > Secrets and variables > Actions > New repository secret):"
echo "ANDROID_KEYSTORE_BASE64"
base64 -w0 "${KEYSTORE}" | tr -d '\n'; echo
echo "ANDROID_KEYSTORE_PASSWORD"
echo "${PASS}"
echo "ANDROID_KEY_ALIAS"
echo "${ALIAS}"
echo "ANDROID_KEY_PASSWORD"
echo "${PASS}"

say ""
say "Fingerprint of the certificate (apksigner verify --print-certs shows the same SHA-256):"
keytool -list -v -keystore "${KEYSTORE}" -storepass "${PASS}" -alias "${ALIAS}" | grep -m1 'SHA256:' >&2
