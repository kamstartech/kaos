#!/bin/bash
# Packs the files that let SailfishOS and Ubuntu Touch run beside Android, so the app can install them without Kali.
# Usage: package-beside.sh [sailfish] [ubuntu-touch]   (default: both)
# Needs docker with arm64 support, and the Kali image from build-rootfs.sh for its compiler and libhybris.
set -euo pipefail
cd "$(dirname "$0")"
OUT="${KAOS_OUT:-$(cd ../.. && pwd)/droid-local-repo/perseus/kaos}"
KALI_IMAGE="${KALI_IMAGE:-$OUT/kaos-kali-rootfs.tar.xz}"
[ $# -gt 0 ] || set -- sailfish ubuntu-touch
for d in "$@"; do case "$d" in sailfish|ubuntu-touch) ;; *) echo "unknown system: $d" >&2; exit 1 ;; esac; done
[ -f "$KALI_IMAGE" ] || { echo "Kali image not found: $KALI_IMAGE" >&2; exit 1; }

W=$(mktemp -d); C="kaos-package-beside-$$"
trap 'docker rm -f "$C" >/dev/null 2>&1 || true; rm -rf "$W"' EXIT
for d in "$@"; do
    mkdir -p "$W/src/$d"
    # Ubuntu Touch shares these with SailfishOS, as in its deploy.sh
    [ "$d" = sailfish ] || cp sailfish/{kaos-hwc2,kaos-dropcaps,kaos-net,kaos-notify}.c "$W/src/$d/"
    cp "$d"/*.c "$d/compile.sh" "$W/src/$d/"
done

echo "Unpacking the compiler from $(basename "$KALI_IMAGE")..."
docker run -d --name "$C" --platform linux/arm64 --network none arm64v8/debian:bookworm sleep infinity >/dev/null
xz -dc -T0 "$KALI_IMAGE" | docker exec -i "$C" sh -c 'mkdir /kali && tar -xf - -C /kali --exclude="./usr/share/[!p]*" --exclude="./usr/share/p[!k]*" --exclude="./usr/lib/python3*" --exclude=./usr/lib/firmware --exclude=./usr/lib/modules --exclude=./var --exclude=./home --exclude="./etc/[!a]*"'
docker cp -q "$W/src" "$C:/kali/src"
for d in "$@"; do
    echo "Compiling for $d..."
    docker exec "$C" chroot /kali /bin/sh -ec "export PATH=/usr/bin:/bin; cd /src/$d; sh ./compile.sh"
done
docker cp -q "$C:/kali/src" "$W/built"
mkdir -p "$W/kali"; docker exec "$C" tar -cf - -C /kali --exclude='*.la' --exclude=pkgconfig usr/lib/hybris usr/local/lib/kaos-tls-padding.so | tar -xf - -C "$W/kali"

for d in "$@"; do
    P="$W/pkg/$d"; mkdir -p "$P/prebuilt/bin"
    cp -r "$d/layer" "$d/make-layer.sh" "$P/"
    cp -r "$W/kali/usr/lib/hybris" "$P/prebuilt/hybris"; cp "$W/kali/usr/local/lib/kaos-tls-padding.so" "$P/prebuilt/"
    find "$W/built/$d" -maxdepth 1 -type f ! -name '*.c' ! -name compile.sh -exec cp {} "$P/prebuilt/bin/" \;
    if find "$P" \( -name 'authorized_keys*' -o -name '*_key' -o -name 'id_*' \) | grep .; then echo "private files in the package" >&2; exit 1; fi
    F="kaos-beside-$d.tar.gz"
    tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner -cf - -C "$P" . | gzip -9n > "$OUT/$F.partial"
    mv "$OUT/$F.partial" "$OUT/$F"; (cd "$OUT" && sha256sum "$F" > "$F.sha256")
    echo "$OUT/$F ($(du -h "$OUT/$F" | cut -f1))"
    echo "  for distros.json: \"beside_url\": \"https://<server>/$F\", \"beside_sha256\": \"$(cut -d' ' -f1 "$OUT/$F.sha256")\""
done
