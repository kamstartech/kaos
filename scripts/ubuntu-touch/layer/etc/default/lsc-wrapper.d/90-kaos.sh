# Beside Android: reach the GPU through libhybris, without Android's allocator service
. /etc/environment.d/90-kaos.conf
export HYBRIS_LINKER_DIR HYBRIS_EGLPLATFORM_DIR HYBRIS_USE_VENDOR_NAMESPACE HYBRIS_GRALLOC_DIRECT
export MIR_ANDROID_FORCE_HWC2=1
