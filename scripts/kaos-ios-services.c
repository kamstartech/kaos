/*
 * kaos-ios-services: answers for Android's Java services while iOS runs without them.
 *
 * Android's sound service waits forever for some of them when it starts. These
 * answers let it start: a few system users may do things, everyone else may not.
 * They also leave its volumes at zero, so this sets the one for media to full; iOS's
 * own volume is applied by kaos-ios-bridge. It must never run beside the real ones, so it only starts when kaos.start is ios.
 */
#include <android/binder_ibinder.h>
#include <android/binder_parcel.h>
#include <android/log.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>
#include <unistd.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "kaos-ios-services", __VA_ARGS__)

/* From Android's platform part of libbinder_ndk, not in the public headers */
extern int32_t AServiceManager_addService(AIBinder *binder, const char *name);
extern AIBinder *AServiceManager_checkService(const char *name);
extern bool ABinderProcess_setThreadPoolMaxThreadCount(uint32_t count);
extern void ABinderProcess_startThreadPool(void);

/* root, system, the media and camera services and the sound service; iOS itself runs as shell */
static bool trusted(int32_t uid) { return uid == 0 || uid == 1000 || uid == 1013 || uid == 1041 || uid == 1047; }

static bool keep_text(void *to, int32_t length, char **buffer) {
    if (length < 0) return true;
    *buffer = *(char **)to = malloc(length);
    return *buffer != NULL;
}

static void skip_text(const AParcel *in) {
    char *text = NULL;
    AParcel_readString(in, &text, keep_text);
    free(text);
}

static int32_t number(const AParcel *in) {
    int32_t n = -1;
    return AParcel_readInt32(in, &n) == STATUS_OK ? n : -1;
}

static binder_status_t answer(AParcel *out, int32_t value) {
    AParcel_writeInt32(out, 0); /* no exception */
    return AParcel_writeInt32(out, value);
}

/* Who is asked about is never the app's word alone: Android's services pass the caller's user here */
static binder_status_t permission(AIBinder *b, transaction_code_t code, const AParcel *in, AParcel *out) {
    (void)b;
    if (code == 1) { skip_text(in); number(in); return answer(out, trusted(number(in))); } /* checkPermission: name, pid, uid */
    if (code == 2) { skip_text(in); return answer(out, trusted(number(in)) ? 0 : 2); }     /* noteOp: 0 allowed, 2 refused */
    if (code == 3 || code == 4) return answer(out, 0); /* no packages; not a runtime permission */
    return code == 5 ? answer(out, -1) : STATUS_UNKNOWN_TRANSACTION;
}

static binder_status_t app_ops(AIBinder *b, transaction_code_t code, const AParcel *in, AParcel *out) {
    (void)b;
    if (code == 1) { number(in); return answer(out, trusted(number(in)) ? 0 : 2); }              /* check: op, uid */
    if (code == 8) { number(in); number(in); return answer(out, trusted(number(in)) ? 0 : 2); }  /* check sound: op, use, uid */
    if (code == 2 || code == 3) { /* note and start: (token), op, uid */
        AIBinder *token = NULL;
        if (code == 3 && AParcel_readStrongBinder(in, &token) == STATUS_OK && token) AIBinder_decStrong(token);
        int32_t op = number(in), uid = number(in);
        AParcel_writeInt32(out, 0);
        AParcel_writeInt32(out, op);
        AParcel_writeByte(out, 0);
        return AParcel_writeInt32(out, trusted(uid) ? 0 : 2);
    }
    if (code == 7) return answer(out, -1); /* permissionToOpCode: none */
    return code <= 11 ? answer(out, 0) : STATUS_UNKNOWN_TRANSACTION;
}

static binder_status_t activity(AIBinder *b, transaction_code_t code, const AParcel *in, AParcel *out) {
    (void)b;
    if (code == 7) return answer(out, trusted(number(in)));          /* isUidActive */
    if (code == 8) return answer(out, trusted(number(in)) ? 2 : 20); /* its state: 2 in front, 20 not there */
    if (code == 9) { skip_text(in); number(in); return answer(out, trusted(number(in)) ? 0 : -1); }
    if (code == 1 || code == 4) return STATUS_INVALID_OPERATION;
    return code <= 12 ? answer(out, 0) : STATUS_UNKNOWN_TRANSACTION;
}

/* Every question is "is it switched off for privacy?": no */
static binder_status_t sensor_privacy(AIBinder *b, transaction_code_t code, const AParcel *in, AParcel *out) {
    (void)b; (void)in;
    return code <= 15 ? answer(out, 0) : STATUS_UNKNOWN_TRANSACTION;
}

/* Only getNamesForUids: one empty name for each user asked about */
static binder_status_t packages(AIBinder *b, transaction_code_t code, const AParcel *in, AParcel *out) {
    (void)b;
    if (code != 1) return STATUS_UNKNOWN_TRANSACTION;
    int32_t count = number(in);
    if (count < 1 || count > 64) return STATUS_BAD_VALUE;
    answer(out, count);
    for (int i = 0; i < count; i++) AParcel_writeString(out, "", 0);
    return STATUS_OK;
}

static void *created(void *arg) { return arg; }
static void destroyed(void *data) { (void)data; }

static const struct { const char *name, *interface; AIBinder_Class_onTransact answers; } services[] = {
    {"permission", "android.os.IPermissionController", permission},
    {"appops", "com.android.internal.app.IAppOpsService", app_ops},
    {"sensor_privacy", "android.hardware.ISensorPrivacyManager", sensor_privacy},
    {"package_native", "android.content.pm.IPackageManagerNative", packages},
    {"activity", "android.app.IActivityManager", activity}, /* last: the sound service waits for this one */
};

enum { MUSIC = 3, ANY_OUTPUT = 129, STEPS = 15, INIT_VOLUME = 18, SET_VOLUME = 19 }; /* IAudioPolicyService.aidl, Android 15 */

static bool send_volume(AIBinder *sound, transaction_code_t code) {
    AParcel *in = NULL, *out = NULL;
    if (AIBinder_prepareTransaction(sound, &in) != STATUS_OK) return false;
    AParcel_writeInt32(in, MUSIC);
    if (code == INIT_VOLUME) AParcel_writeInt32(in, 0);
    else { /* the device: there is one, its size, its type, no connection */
        int32_t start = AParcel_getDataPosition(in) + 4, end;
        AParcel_writeInt32(in, 1);
        AParcel_writeInt32(in, 0);
        AParcel_writeInt32(in, ANY_OUTPUT);
        AParcel_writeString(in, "", 0);
        end = AParcel_getDataPosition(in);
        AParcel_setDataPosition(in, start);
        AParcel_writeInt32(in, end - start);
        AParcel_setDataPosition(in, end);
    }
    AParcel_writeInt32(in, STEPS);
    if (code == SET_VOLUME) AParcel_writeBool(in, false);
    bool ok = AIBinder_transact(sound, code, &in, &out, 0) == STATUS_OK && number(out) == 0;
    AParcel_delete(out);
    return ok;
}

/* Again each time the sound service has restarted */
static void keep_volume(void) {
    AIBinder_Class *class = AIBinder_Class_define("android.media.IAudioPolicyService", created, destroyed, sensor_privacy);
    AIBinder *sound = NULL;
    for (;; sleep(2)) {
        if (sound && AIBinder_isAlive(sound)) continue;
        if (sound) AIBinder_decStrong(sound);
        if (!(sound = AServiceManager_checkService("media.audio_policy"))) continue;
        bool ok = AIBinder_associateClass(sound, class) && send_volume(sound, INIT_VOLUME) && send_volume(sound, SET_VOLUME);
        LOG("the sound service is there, volume %s", ok ? "set" : "refused");
    }
}

int main(void) {
    char start[PROP_VALUE_MAX] = "";
    __system_property_get("kaos.start", start);
    if (strcmp(start, "ios")) { LOG("not a direct start of iOS: not needed"); return 1; }
    ABinderProcess_setThreadPoolMaxThreadCount(2);
    ABinderProcess_startThreadPool();
    for (size_t i = 0; i < sizeof services / sizeof *services; i++) {
        AIBinder *there = AServiceManager_checkService(services[i].name);
        if (there) { LOG("%s is there already", services[i].name); AIBinder_decStrong(there); continue; }
        AIBinder_Class *class = AIBinder_Class_define(services[i].interface, created, destroyed, services[i].answers);
        AIBinder *binder = AIBinder_new(class, NULL);
        int32_t error = AServiceManager_addService(binder, services[i].name);
        LOG("%s: %s", services[i].name, error ? "refused" : "ready");
    }
    keep_volume();
}
