#!/bin/bash
# Build one of our packages for Arch Linux ARM in a container:  build-package.sh mesa-kgsl
# Options: --jobs N (processor threads to use, default 8), --fresh (make the build container again)
# The package ends up in droid-local-repo/perseus/kaos/arch/.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${KAOS_ARCH_OUT:-$HERE/../../../droid-local-repo/perseus/kaos/arch}"
CACHE="${KAOS_ARCH_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/kaos-arch}"
IMAGE=ArchLinuxARM-aarch64-latest.tar.gz
URL="http://os.archlinuxarm.org/os/$IMAGE"
KEY=68B3537F39A313B3E574D06777193F152BDBE6A6
BUILDER=kaos-arch-builder
JOBS=8 FRESH=0 PACKAGE=""

log() { echo "[arch] $*"; }
error() { echo "[arch] ERROR: $*" >&2; exit 1; }

while [ $# -gt 0 ]; do
    case "$1" in
        --jobs) JOBS="${2:?--jobs needs a number}"; shift ;;
        --fresh) FRESH=1 ;;
        -*) error "unknown option $1" ;;
        *) PACKAGE="$1" ;;
    esac
    shift
done
[ -n "$PACKAGE" ] && [ -f "$HERE/$PACKAGE/PKGBUILD" ] || error "give a package: $(cd "$HERE" && echo */ | tr -d /)"

docker run --rm --platform linux/arm64 arm64v8/alpine uname -m 2>/dev/null | grep -q aarch64 ||
    error "ARM programs don't start in containers. Run build-rootfs.sh once, which repairs this."

get_image() {
    mkdir -p "$CACHE"
    if [ ! -f "$CACHE/$IMAGE" ]; then
        log "Downloading Arch Linux ARM (about 830 MB)..."
        curl -fL --retry 3 -o "$CACHE/$IMAGE.sig" "$URL.sig"
        curl -fL --retry 3 -C - -o "$CACHE/$IMAGE.partial" "$URL"
        mv "$CACHE/$IMAGE.partial" "$CACHE/$IMAGE"
    fi
    log "Checking the signature..."
    local keys; keys="$(mktemp -d)"
    gpg --homedir "$keys" --batch --quiet --import "$HERE/archlinuxarm.asc"
    local result; result="$(gpg --homedir "$keys" --batch --status-fd 1 --verify "$CACHE/$IMAGE.sig" "$CACHE/$IMAGE" 2>/dev/null || true)"
    rm -rf "$keys"
    case "$result" in
        *"[GNUPG:] VALIDSIG $KEY"*) ;;
        *) error "bad signature: delete $CACHE/$IMAGE and try again" ;;
    esac
}

if [ "$FRESH" = 1 ] || ! docker image inspect "$BUILDER" >/dev/null 2>&1; then
    get_image
    log "Making the build container..."
    docker import --platform linux/arm64 "$CACHE/$IMAGE" "$BUILDER-base" >/dev/null
    docker rm -f "$BUILDER-setup" >/dev/null 2>&1 || true
    # No kernel or firmware is needed here, and pacman's sandbox fails in the ARM emulator
    docker run --name "$BUILDER-setup" --platform linux/arm64 --cpus "$JOBS" --cpu-shares 256 "$BUILDER-base" /bin/bash -ec '
        sed -i "s/^\[options\]/[options]\nDisableSandbox/" /etc/pacman.conf
        pacman -Rdd --noconfirm $(pacman -Qq | grep -E "^linux-(aarch64|firmware)")
        pacman-key --init
        pacman-key --populate archlinuxarm
        pacman -Syu --noconfirm --needed base-devel
        userdel -r alarm
        useradd -m builder
        rm -rf /var/cache/pacman/pkg/*'
    docker commit "$BUILDER-setup" "$BUILDER" >/dev/null
    docker rm "$BUILDER-setup" >/dev/null
    docker rmi "$BUILDER-base" >/dev/null 2>&1 || true
fi

mkdir -p "$OUT" "$CACHE/sources"
log "Building $PACKAGE with $JOBS jobs..."
docker run --rm --platform linux/arm64 --cpus "$JOBS" --cpu-shares 256 \
    -v "$HERE/$PACKAGE:/package:ro" -v "$HERE/..:/kaos-scripts:ro" -v "$CACHE/sources:/sources" -v "$OUT:/out" \
    -e JOBS="$JOBS" -e OWNER="$(id -u):$(id -g)" "$BUILDER" /bin/bash -ec '
    trap "chown -R $OWNER /sources /out" EXIT
    cp -r /package /home/builder/package
    mkdir /home/builder/result
    chown -R builder /home/builder /sources
    cd /home/builder/package
    # Installed here because sudo often fails in the ARM emulator; _build_needs is a shorter list than all dependencies
    pacman -Syu --noconfirm --needed --asdeps $(. ./PKGBUILD; echo ${_build_needs[@]:-"${depends[@]}" "${makedepends[@]}"})
    runuser -u builder -- env JOBS="$JOBS" KAOS_SCRIPTS=/kaos-scripts SRCDEST=/sources PKGDEST=/home/builder/result MAKEFLAGS="-j$JOBS" makepkg --nodeps
    for file in /home/builder/result/*.pkg.tar.*; do
        pacman -Qip "$file" | grep -E "^(Name|Version|Installed Size)"
        cp "$file" /out/
        (cd /out && sha256sum "${file##*/}" > "${file##*/}.sha256")
    done'
log "Done: $(ls -t "$OUT"/*"$PACKAGE"*.pkg.tar.* | grep -v sha256 | head -1)"
