export PATH=/usr/bin:/bin:/usr/sbin:/sbin HOME=/home/defaultuser XDG_RUNTIME_DIR=/run/user/1000 LANG=en_US.UTF-8
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus DBUS_SYSTEM_BUS_ADDRESS=unix:path=/run/user/1000/sysbus
export HYBRIS_LINKER_DIR=/tmp/klib/libhybris/linker HYBRIS_EGLPLATFORM_DIR=/tmp/klib/libhybris LD_LIBRARY_PATH=/tmp/klib HYBRIS_USE_VENDOR_NAMESPACE=1 HYBRIS_GRALLOC_DIRECT=1 HYBRIS_WAYLAND_DUMP_BUFFERS=1
export EGL_PLATFORM=wayland QT_QPA_PLATFORM=wayland-egl WAYLAND_DISPLAY=../../display/wayland-0 QT_DEVICE_PIXEL_RATIO=1.5 QT_WAYLAND_FORCE_DPI=96 QT_WAYLAND_DISABLE_WINDOWDECORATION=1 QT_LOGGING_RULES="qt.qpa.*=true" ${X_ENV}
export -p > /tmp/svc.env
LD_LIBRARY_PATH= dbus-daemon --session --nofork --address=unix:path=/run/user/1000/bus --nopidfile 2>/dev/null & BP=$!
LD_LIBRARY_PATH= dbus-daemon --session --nofork --address=unix:path=/run/user/1000/sysbus --nopidfile 2>/dev/null & BP="$BP $!"; sleep 1
for b in bus sysbus; do LD_LIBRARY_PATH= dbus-monitor --address unix:path=/run/user/1000/$b > /tmp/mon.$b 2>&1 & MP="$MP $!"; done; sleep 1
mkdir -p /run/host/sfd $HOME/.config/lipstick $HOME/.local/share; for f in jolla-startupwizard-done jolla-startupwizard-usersession-done jolla-startupwizard; do : > $HOME/.config/$f; done; rm -f /run/host/sfd/*; cp /usr/bin/lipstick /tmp/lipstick; chmod 755 /tmp/lipstick
if [ -n "$DIRECT" ]; then
EGL_PLATFORM=hwcomposer QT_QPA_PLATFORM=hwcomposer QT_QPA_FORCE_HWC2=1 LD_PRELOAD=/tmp/kaos-tls-padding.so:/tmp/klib/libhwc2.so.1 /tmp/lipstick -plugin evdevtouch:$(cat /tmp/touchdev) > /tmp/lip.log 2>&1 &
else
WAYLAND_SOCKET=$HOSTFD LD_PRELOAD=/tmp/kaos-tls-padding.so:/tmp/shim.so /tmp/lipstick > /tmp/lip.log 2>&1 &
fi
P=$!; i=0; while [ $i -lt ${RUN:-24} ] && kill -0 $P 2>/dev/null; do sleep 1; i=$((i+1)); done
if kill -0 $P 2>/dev/null; then cat /proc/$P/maps > /tmp/maps; echo "still running after ${i}s; kgsl maps $(grep -c kgsl /proc/$P/maps); $(grep VmRSS /proc/$P/status)"; kill $P; sleep 1; kill -9 $P 2>/dev/null; else wait $P; echo "lipstick exit $? after ${i}s"; fi
#echo "mapped: $(grep -oE "klib/[^ ]*so[^ ]*|libEGL_adreno[^ ]*|kgsl-3d0" /tmp/maps | sort | uniq -c | tr "\n" ";")"
grep -vE '^\[|dconf|^$|accounts-glib' /tmp/lip.log | tail -40 | cut -c1-230; cp /tmp/lip.log /run/host/sfd/
for b in bus sysbus; do grep -A2 "^error" /tmp/mon.$b | grep string | sort | uniq -c | sort -rn | head -14; done
kill $BP $MP 2>/dev/null
