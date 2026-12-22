#!/usr/bin/env bash
# One shot: keystore + the four signing secrets + (optional) the ScreenScraper ones, set on GitHub.
#
#   scripts/set-android-secrets.sh [options]
#
#   --repo OWNER/NAME     repository to set the secrets on (default: the one gh sees from the cwd)
#   --keystore PATH       where the .jks lives (default: ~/.config/retrostation/retrostation.jks)
#   --alias NAME          key alias (default: retrostation)
#   --scraper LOGIN       also set SCREENSCRAPER_DEV_LOGIN, e.g. 'devid=1234&devpassword=abcd'
#   --softname NAME       also set SCREENSCRAPER_SOFTNAME (default: Retrobox-Emulationstation)
#   --dry-run             do everything except talk to GitHub (prints what would be set)
#   --force               rotate: make a brand new keystore even if one exists (the APKs signed with
#                         the old one will not install over the new one: the app must be reinstalled)
#
# The password is never an argument: it comes from RS_KEY_PASSWORD or is asked once, with no echo,
# and reaches keytool through -storepass:env and gh through a pipe.
#
# Needs: keytool (java-17-openjdk-headless) and gh (logged in with write access to the repository).
set -euo pipefail

say()  { printf '%s\n' "$*" >&2; }
die()  { printf 'error: %s\n' "$*" >&2; exit 1; }

REPO=""; KEYSTORE="${HOME}/.config/retrostation/retrostation.jks"; ALIAS="retrostation"
SCRAPER="${SCREENSCRAPER_DEV_LOGIN:-}"; SOFTNAME="${SCREENSCRAPER_SOFTNAME:-Retrobox-Emulationstation}"
DRY_RUN=0; FORCE=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --repo)      REPO="${2:?--repo needs OWNER/NAME}"; shift 2 ;;
        --keystore)  KEYSTORE="${2:?--keystore needs a path}"; shift 2 ;;
        --alias)     ALIAS="${2:?--alias needs a name}"; shift 2 ;;
        --scraper)   SCRAPER="${2:?--scraper needs devid=..&devpassword=..}"; shift 2 ;;
        --softname)  SOFTNAME="${2:?--softname needs a name}"; shift 2 ;;
        --dry-run)   DRY_RUN=1; shift ;;
        --force)     FORCE=1; shift ;;
        -h|--help)   sed -n '2,22p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *)           die "unknown option: $1 (try --help)" ;;
    esac
done

command -v keytool >/dev/null || die "keytool not found: sudo dnf install java-17-openjdk-headless"
if [[ ${DRY_RUN} -eq 0 ]]; then
    command -v gh >/dev/null || die "gh not found: sudo dnf install gh  (then: gh auth login)"
fi

# --- which repository ---------------------------------------------------------------------------
if [[ -z "${REPO}" && ${DRY_RUN} -eq 0 ]]; then
    REPO="$(gh repo view --json nameWithOwner -q .nameWithOwner 2>/dev/null || true)"
    [[ -n "${REPO}" ]] || die "not inside a git checkout with a GitHub remote; pass --repo OWNER/NAME"
fi
[[ -n "${REPO}" ]] || REPO="OWNER/NAME"
say "Repository: ${REPO}"

if [[ ${DRY_RUN} -eq 0 ]]; then
    gh auth status >/dev/null 2>&1 || die "gh is not logged in: gh auth login  (the token needs write access to secrets)"
fi

# --- password -----------------------------------------------------------------------------------
PASS="${RS_KEY_PASSWORD:-}"
if [[ -z "${PASS}" ]]; then
    say ""
    say "Password for the keystore (it will be ANDROID_KEYSTORE_PASSWORD and ANDROID_KEY_PASSWORD)."
    say "It is not shown, not logged and not stored anywhere outside the keystore."
    read -rsp "Password: " PASS; echo >&2
    [[ -n "${PASS}" ]] || die "no password given"
fi
export RS_KEY_PASSWORD="${PASS}"

# --- keystore -----------------------------------------------------------------------------------
mkdir -p -m 700 "$(dirname "${KEYSTORE}")"
if [[ -f "${KEYSTORE}" && ${FORCE} -eq 1 ]]; then
    mv -f "${KEYSTORE}" "${KEYSTORE}.old-$(date +%Y%m%d-%H%M%S)"
    say "Previous keystore kept as ${KEYSTORE}.old-*"
fi
if [[ ! -f "${KEYSTORE}" ]]; then
    say ""
    say "Making ${KEYSTORE} (alias ${ALIAS}, RSA 4096, valid 100 years)"
    keytool -genkeypair -keystore "${KEYSTORE}" -storetype PKCS12 -alias "${ALIAS}" \
        -keyalg RSA -keysize 4096 -validity 36500 -dname "CN=RetroStation, O=RetroStation" \
        -storepass:env RS_KEY_PASSWORD >/dev/null
    chmod 600 "${KEYSTORE}"
else
    say ""
    say "Using the existing keystore ${KEYSTORE}"
fi

keytool -list -keystore "${KEYSTORE}" -storepass "${PASS}" -alias "${ALIAS}" >/dev/null 2>&1 \
    || die "the keystore does not open with that password / alias ${ALIAS} (wrong password, or the key is under another alias: --alias NAME). To start over: rm '${KEYSTORE}' (the APK signing identity changes)."
keytool -certreq -keystore "${KEYSTORE}" -storepass "${PASS}" -keypass "${PASS}" -alias "${ALIAS}" >/dev/null 2>&1 \
    || die "alias ${ALIAS} has a different key password than the store (a PKCS12 keystore has only one, so recreate it)"

FINGERPRINT="$(keytool -list -v -keystore "${KEYSTORE}" -storepass "${PASS}" -alias "${ALIAS}" | grep -m1 'SHA256:' | sed 's/^[^:]*SHA256: //')"
say "Certificate SHA256: ${FINGERPRINT}"

# --- values -------------------------------------------------------------------------------------
WORK="$(mktemp -d)"; trap 'rm -rf "${WORK}"' EXIT
chmod 700 "${WORK}"

# one single line, on GNU and BSD/macOS base64 alike (no -w / -b flag)
base64 < "${KEYSTORE}" | tr -d '\r\n' > "${WORK}/keystore.b64"
printf '%s' "${PASS}" > "${WORK}/storepass"
printf '%s' "${ALIAS}" > "${WORK}/alias"
printf '%s' "${PASS}" > "${WORK}/keypass"

set_secret() { # NAME FILE
    local name="$1" file="$2"
    if [[ ${DRY_RUN} -eq 1 ]]; then
        say "  would set ${name} ($(wc -c < "${file}" | tr -d ' ') bytes)"
    else
        gh secret set "${name}" --repo "${REPO}" < "${file}" >/dev/null
        say "  set ${name}"
    fi
}

say ""
if [[ ${DRY_RUN} -eq 1 ]]; then say "Uploading the secrets (dry run, nothing is sent)"; else say "Uploading the secrets"; fi
set_secret ANDROID_KEYSTORE_BASE64   "${WORK}/keystore.b64"
set_secret ANDROID_KEYSTORE_PASSWORD "${WORK}/storepass"
set_secret ANDROID_KEY_ALIAS         "${WORK}/alias"
set_secret ANDROID_KEY_PASSWORD       "${WORK}/keypass"

if [[ -n "${SCRAPER}" ]]; then
    # The Gradle build only accepts exactly devid=..&devpassword=.. (no spaces, no ';', no '#').
    SCRAPER="$(printf '%s' "${SCRAPER}" | tr -d '[:space:]')"
    re='^devid=[^&;]+&devpassword=[^&;]+$'
    [[ "${SCRAPER}" =~ ${re} ]] \
        || die "SCREENSCRAPER_DEV_LOGIN must look like devid=<ID>&devpassword=<PASSWORD> (got something else)"
    printf '%s' "${SCRAPER}" > "${WORK}/scraper"
    printf '%s' "${SOFTNAME}" > "${WORK}/softname"
    say ""
    say "ScreenScraper"
    set_secret SCREENSCRAPER_DEV_LOGIN "${WORK}/scraper"
    set_secret SCREENSCRAPER_SOFTNAME  "${WORK}/softname"
else
    say ""
    say "ScreenScraper: not touched (pass --scraper 'devid=..&devpassword=..' to set those two secrets)"
fi

# --- check --------------------------------------------------------------------------------------
if [[ ${DRY_RUN} -eq 0 ]]; then
    say ""
    say "Secrets now on ${REPO}:"
    gh secret list --repo "${REPO}" | awk '{ printf "  %s\n", $1 }' >&2
fi

cat >&2 <<EOF

Done. Keep these two things, or you cannot sign updates of the app again:
  * the keystore : ${KEYSTORE}
  * its password : (the one you typed; put both in a password manager)

Next:
  * push the branch that has the retrostation-android-screenscraper.patch changes -> the workflow runs
  * in the run, the "Signing key" step must show your certificate's SHA256:
      ${FINGERPRINT}
    (a ::warning about a throwaway key means a secret did not arrive)
  * the first APK signed with this key installs over the old one only after uninstalling the app
EOF
