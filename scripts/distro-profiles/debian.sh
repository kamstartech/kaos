#
# Kaos distro profile: debian
#
# Debian's "gnome-core" image uses GNOME Shell/mutter as its compositor,
# not phosh/phoc -- kaos-service's systemd branch must skip the
# phosh.service.d/kaos-ui-stream.service/phoc.ini setup for this distro
# and instead wire mutter's own GPU environment (mesa-kgsl, see
# kaos-service's PROFILE_UI="gnome" branch). The screen-capture side
# (kaos-ui-capture only speaks wlr-screencopy, which mutter doesn't
# implement) is a separate, still-open gap -- not handled by this profile.

PROFILE_MOUNTS_HOST=""
PROFILE_UI="gnome"
PROFILE_KAOS_INIT="1"
PROFILE_MASK_EXTRA=""
PROFILE_PRESERVE_HAL="0"
PROFILE_INIT_PRIORITY=""
PROFILE_INSTALL_WRAPPERS="0"
PROFILE_HALIUM="0"
PROFILE_GFX="mesa"
