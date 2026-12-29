#
# Kaos distro profile: ubuntu-touch (alias ubuntu_touch)
#
# Beside Android it runs from an overlay without its own Android container; see scripts/ubuntu-touch/.
# PROFILE_HALIUM only matters for a cold boot, where it mounts Android's partitions itself.

PROFILE_MOUNTS_HOST=""
PROFILE_UI="lomiri"
PROFILE_KAOS_INIT="0"
PROFILE_MASK_EXTRA=""
PROFILE_PRESERVE_HAL="0"
PROFILE_INIT_PRIORITY=""
PROFILE_INSTALL_WRAPPERS="0"
PROFILE_HALIUM="1"
PROFILE_GFX="none"
PROFILE_BESIDE="1"
PROFILE_BESIDE_GID="5500"
