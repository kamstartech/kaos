# Stand-in MCE on the sandbox's private bus: says the display is on and lets Lipstick draw
import time,sys
from gi.repository import Gio,GLib
A='unix:path=/run/sfx/run/user/1000/sysbus'
for i in range(40):
    try: c=Gio.DBusConnection.new_for_address_sync(A,Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT|Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION,None,None); break
    except GLib.Error: time.sleep(.25)
R={'get_display_status':('(s)',('on',)),'get_tklock_mode':('(s)',('unlocked',)),'get_battery_level':('(i)',(80,)),'get_battery_status':('(s)',('ok',)),'get_charger_state':('(s)',('off',)),'get_inactivity_status':('(b)',(False,)),'get_call_state':('(ss)',('none','normal')),'get_touch_input_policy':('(s)',('enabled',)),'get_keypad_input_policy':('(s)',('enabled',)),'get_psm_state':('(b)',(False,))}
def f(conn,m,inc,*a):
    if inc and m.get_message_type()==Gio.DBusMessageType.METHOD_CALL and m.get_interface()=='com.nokia.mce.request':
        n=m.get_member(); r=Gio.DBusMessage.new_method_reply(m)
        if n in R: r.set_body(GLib.Variant(*R[n]))
        elif n.startswith('get_'): r=Gio.DBusMessage.new_method_error_literal(m,'org.freedesktop.DBus.Error.Failed','stub')
        conn.send_message(r,Gio.DBusSendMessageFlags.NONE); return None
    if inc and m.get_message_type()==Gio.DBusMessageType.METHOD_CALL and m.get_path()=='/devicelock':
        r=Gio.DBusMessage.new_method_reply(m)
        if m.get_member()=='state': r.set_body(GLib.Variant('(i)',(0,)))
        print('devicelock',m.get_member(),flush=True); conn.send_message(r,Gio.DBusSendMessageFlags.NONE); return None
    return m
c.add_filter(f)
c.call_sync('org.freedesktop.DBus','/org/freedesktop/DBus','org.freedesktop.DBus','RequestName',GLib.Variant('(su)',('com.nokia.mce',0)),None,0,-1,None)
c.call_sync('org.freedesktop.DBus','/org/freedesktop/DBus','org.freedesktop.DBus','RequestName',GLib.Variant('(su)',('org.nemomobile.devicelock',0)),None,0,-1,None)
def close():
    try: print('tklock_close:',c.call_sync('com.nokia.system_ui','/com/nokia/system_ui/request','com.nokia.system_ui.request','tklock_close',GLib.Variant('(b)',(False,)),None,0,4000,None),flush=True)
    except GLib.Error as e: print('tklock:',e.message[:160],flush=True)
    return False
GLib.timeout_add(9000,close)
def on():
    try: print('updates enabled:',c.call_sync('org.nemomobile.compositor','/','org.nemomobile.compositor','setUpdatesEnabled',GLib.Variant('(b)',(True,)),None,0,4000,None),flush=True)
    except GLib.Error as e:
        if 'not provided' in e.message: return True
        print('mce:',e.message[:120],flush=True); return 'NameHasNoOwner' in e.message or 'not provided' in e.message or 'ServiceUnknown' in e.message
    return False
GLib.timeout_add(1500,on) if len(sys.argv)<3 else GLib.timeout_add(int(sys.argv[2]),on); l=GLib.MainLoop(); GLib.timeout_add_seconds(int(sys.argv[1]),l.quit); l.run()
