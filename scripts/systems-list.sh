#!/bin/bash
# Signs the list of installable systems, so phones accept it from the server without an app update.
set -euo pipefail

KEY=${KAOS_LIST_KEY:-$HOME/.config/kaos/systems-list.key}
APP=$(cd "$(dirname "$0")/../apps/phosh-app" && pwd)
LIST=${KAOS_LIST:-$APP/res/raw/distros.json}
PUBLIC=${KAOS_LIST_PUBLIC:-$APP/res/raw/systems_key.txt}
OUT=${KAOS_LIST_OUT:-$HOME/kaos-systems-list}

usage() {
    cat <<USAGE
Usage: $(basename "$0") key|sign|check

  key    Make the signing key, once. The private half stays in $KEY;
         the public half goes into the app, which then needs a new build.
  sign   Sign the app's own list ($LIST).
         Raise its "version" first: phones ignore a list that isn't newer.
  check  Check the signed list in $OUT against the key in the app.
USAGE
    exit 1
}

public_key() { grep -v '^#' "$PUBLIC" || true; }

check() {
    [ -n "$(public_key)" ] || { echo "The app has no public key yet; run: $0 key" >&2; exit 1; }
    openssl dgst -sha256 -verify <(public_key) -signature "$OUT/systems.json.sig" "$OUT/systems.json"
}

case "${1:-}" in
key)
    [ ! -e "$KEY" ] || { echo "$KEY already exists. Phones only trust the key they were built with, so it isn't replaced." >&2; exit 1; }
    mkdir -p "$(dirname "$KEY")"
    (umask 077; openssl ecparam -name prime256v1 -genkey -noout -out "$KEY")
    { grep '^#' "$PUBLIC" || true; openssl ec -in "$KEY" -pubout 2>/dev/null; } > "$PUBLIC.new"
    mv "$PUBLIC.new" "$PUBLIC"
    echo "Private key: $KEY"
    echo "Keep a copy of it somewhere safe and never share it: without it, phones can't get a new list."
    echo "Now build the app again, so it knows the public key."
    ;;
sign)
    [ -r "$KEY" ] || { echo "No key yet; run: $0 key" >&2; exit 1; }
    version=$(python3 -I -c 'import json,sys; d=json.load(open(sys.argv[1])); assert d["systems"]; print(int(d["version"]))' "$LIST")
    mkdir -p "$OUT"
    cp "$LIST" "$OUT/systems.json"
    openssl dgst -sha256 -sign "$KEY" -out "$OUT/systems.json.sig" "$OUT/systems.json"
    check
    echo "Signed version $version. To publish it, copy both files to the server (see docs/PACKAGE-REPO.md):"
    echo "  scp $OUT/systems.json $OUT/systems.json.sig <repo-server>:/var/www/sailfishos/updates/perseus/kaos/"
    ;;
check) check ;;
*) usage ;;
esac
