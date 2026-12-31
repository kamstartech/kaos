# Direct start: the compositor draws on the real screen through our libhybris
. /etc/environment.d/90-kaos.conf
export HYBRIS_LINKER_DIR HYBRIS_EGLPLATFORM_DIR HYBRIS_USE_VENDOR_NAMESPACE
export MIR_ANDROID_FORCE_HWC2=1
