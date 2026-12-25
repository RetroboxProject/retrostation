#!/usr/bin/env bash
# The secret of ScreenScraper is masked as a whole by GitHub: its two values are masked too, in case a compiler error
# prints the command line with the login in it.
set -euo pipefail

[[ -n "${SCREENSCRAPER_DEV_LOGIN:-}" ]] || exit 0
IFS='&' read -ra parts <<<"${SCREENSCRAPER_DEV_LOGIN}"
for part in "${parts[@]}"; do
    echo "::add-mask::${part#*=}"
done
