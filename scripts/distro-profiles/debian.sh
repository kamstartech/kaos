#
# Kaos distro profile: debian
#
# Debian's "gnome-core" image uses GNOME Shell/mutter as its compositor,
# not phosh/phoc -- kaos-service's systemd branch must skip the
# phosh.service.d/kaos-ui-stream.service/phoc.ini setup for this distro
# and instead wire mutter's own GPU environment (mesa-kgsl, see
# kaos-service's PROFILE_UI="gnome" branch). Beside Android that branch also
# runs the session headless without gdm, and kaos-gnome-capture.c (installed
# as kaos-ui-capture) relays its picture and touch.

PROFILE_MOUNTS_HOST=""
PROFILE_UI="gnome"
PROFILE_KAOS_INIT="1"
PROFILE_MASK_EXTRA=""
PROFILE_PRESERVE_HAL="0"
PROFILE_INIT_PRIORITY=""
PROFILE_INSTALL_WRAPPERS="0"
PROFILE_HALIUM="0"
PROFILE_GFX="mesa"
