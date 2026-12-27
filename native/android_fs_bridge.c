#include "android_fs_bridge.h"

#include <stdatomic.h>
#include <stddef.h>

#ifdef __ANDROID__
#include <android/native_activity.h>
#include <jni.h>
#endif

typedef struct {
    _Atomic int32_t request_code;
    _Atomic int32_t status;
} BloodFsSlot;

static _Atomic int32_t g_initialized = 0;
static BloodFsSlot g_slots[BLOOD_FS_MAX_PENDING];

#ifdef __ANDROID__
static JavaVM *g_jvm = NULL;
static jobject g_activity_ref = NULL;
static jmethodID g_check_method = NULL;
static jmethodID g_request_method = NULL;

static JNIEnv *attach_env(int *did_attach) {
    JNIEnv *env = NULL;
    jint rc;

    *did_attach = 0;
    if (g_jvm == NULL) {
        return NULL;
    }

    rc = (*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6);
    if (rc == JNI_OK) {
        return env;
    }
    if (rc != JNI_EDETACHED) {
        return NULL;
    }

    if ((*g_jvm)->AttachCurrentThread(g_jvm, &env, NULL) != JNI_OK) {
        return NULL;
    }
    *did_attach = 1;
    return env;
}

static void detach_env_if_needed(int did_attach) {
    if (did_attach && g_jvm != NULL) {
        (*g_jvm)->DetachCurrentThread(g_jvm);
    }
}
#endif

static int is_valid_permission_id(int32_t permission_id) {
    return permission_id == BLOOD_FS_PERM_READ_MEDIA_IMAGES ||
           permission_id == BLOOD_FS_PERM_READ_EXTERNAL_STORAGE ||
           permission_id == BLOOD_FS_PERM_WRITE_EXTERNAL_STORAGE ||
           permission_id == BLOOD_FS_PERM_SAF_OPEN_DOCUMENT;
}

static void reset_slots(void) {
    size_t i;
    for (i = 0; i < BLOOD_FS_MAX_PENDING; i++) {
        atomic_store_explicit(&g_slots[i].request_code, 0, memory_order_relaxed);
        atomic_store_explicit(&g_slots[i].status, BLOOD_FS_ERR_NOT_INITIALIZED, memory_order_relaxed);
    }
}

static int32_t reserve_slot(int32_t request_code) {
    size_t i;

    /* Reject duplicate pending requests for the same code. */
    for (i = 0; i < BLOOD_FS_MAX_PENDING; i++) {
        int32_t existing = atomic_load_explicit(&g_slots[i].request_code, memory_order_acquire);
        if (existing == request_code) {
            int32_t st = atomic_load_explicit(&g_slots[i].status, memory_order_acquire);
            if (st == BLOOD_FS_STATUS_PENDING) {
                return BLOOD_FS_ERR_ALREADY_PENDING;
            }
            atomic_store_explicit(&g_slots[i].status, BLOOD_FS_STATUS_PENDING, memory_order_release);
            return (int32_t)i;
        }
    }

    /* Claim an unused slot first. */
    for (i = 0; i < BLOOD_FS_MAX_PENDING; i++) {
        int32_t expected = 0;
        if (atomic_compare_exchange_strong_explicit(
                &g_slots[i].request_code,
                &expected,
                request_code,
                memory_order_acq_rel,
                memory_order_acquire)) {
            atomic_store_explicit(&g_slots[i].status, BLOOD_FS_STATUS_PENDING, memory_order_release);
            return (int32_t)i;
        }
    }

    /* Reuse any slot whose previous request has already finished. */
    for (i = 0; i < BLOOD_FS_MAX_PENDING; i++) {
        int32_t existing = atomic_load_explicit(&g_slots[i].request_code, memory_order_acquire);
        int32_t st = atomic_load_explicit(&g_slots[i].status, memory_order_acquire);
        if (existing != 0 && st != BLOOD_FS_STATUS_PENDING) {
            if (atomic_compare_exchange_strong_explicit(
                    &g_slots[i].request_code,
                    &existing,
                    request_code,
                    memory_order_acq_rel,
                    memory_order_acquire)) {
                atomic_store_explicit(&g_slots[i].status, BLOOD_FS_STATUS_PENDING, memory_order_release);
                return (int32_t)i;
            }
        }
    }

    return BLOOD_FS_ERR_PLATFORM;
}

static void release_slot(int32_t slot_index) {
    if (slot_index >= 0 && slot_index < BLOOD_FS_MAX_PENDING) {
        atomic_store_explicit(&g_slots[slot_index].status, BLOOD_FS_ERR_NOT_INITIALIZED, memory_order_release);
        atomic_store_explicit(&g_slots[slot_index].request_code, 0, memory_order_release);
    }
}

int32_t blood_fs_init(void *native_activity_ptr) {
#ifdef __ANDROID__
    ANativeActivity *activity;
    JNIEnv *env;
    int did_attach;
    jclass cls;
    jmethodID check_mid;
    jmethodID req_mid;
    jobject global_ref;

    if (native_activity_ptr == NULL) {
        return BLOOD_FS_ERR_NOT_INITIALIZED;
    }

    activity = (ANativeActivity *)native_activity_ptr;
    if (activity->vm == NULL || activity->clazz == NULL) {
        return BLOOD_FS_ERR_PLATFORM;
    }

    blood_fs_shutdown();
    reset_slots();

    g_jvm = activity->vm;
    env = attach_env(&did_attach);
    if (env == NULL) {
        g_jvm = NULL;
        return BLOOD_FS_ERR_PLATFORM;
    }

    global_ref = (*env)->NewGlobalRef(env, activity->clazz);
    if (global_ref == NULL) {
        detach_env_if_needed(did_attach);
        g_jvm = NULL;
        return BLOOD_FS_ERR_PLATFORM;
    }

    cls = (*env)->GetObjectClass(env, global_ref);
    if (cls == NULL) {
        (*env)->DeleteGlobalRef(env, global_ref);
        detach_env_if_needed(did_attach);
        g_jvm = NULL;
        return BLOOD_FS_ERR_PLATFORM;
    }

    check_mid = (*env)->GetMethodID(env, cls, "checkPermissionFromNative", "(I)I");
    req_mid = (*env)->GetMethodID(env, cls, "requestPermissionFromNative", "(II)I");
    (*env)->DeleteLocalRef(env, cls);

    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }

    if (check_mid == NULL || req_mid == NULL) {
        (*env)->DeleteGlobalRef(env, global_ref);
        detach_env_if_needed(did_attach);
        g_jvm = NULL;
        return BLOOD_FS_ERR_PLATFORM;
    }

    g_activity_ref = global_ref;
    g_check_method = check_mid;
    g_request_method = req_mid;
    detach_env_if_needed(did_attach);
    atomic_store_explicit(&g_initialized, 1, memory_order_release);
    return 0;
#else
    (void)native_activity_ptr;
    reset_slots();
    atomic_store_explicit(&g_initialized, 0, memory_order_release);
    return BLOOD_FS_ERR_NOT_INITIALIZED;
#endif
}

void blood_fs_shutdown(void) {
#ifdef __ANDROID__
    if (g_activity_ref != NULL && g_jvm != NULL) {
        int did_attach = 0;
        JNIEnv *env = attach_env(&did_attach);
        if (env != NULL) {
            (*env)->DeleteGlobalRef(env, g_activity_ref);
            detach_env_if_needed(did_attach);
        }
    }
    g_activity_ref = NULL;
    g_check_method = NULL;
    g_request_method = NULL;
    g_jvm = NULL;
#endif
    atomic_store_explicit(&g_initialized, 0, memory_order_release);
    reset_slots();
}

int32_t blood_fs_check_permission(int32_t permission_id) {
    if (!atomic_load_explicit(&g_initialized, memory_order_acquire)) {
        return BLOOD_FS_ERR_NOT_INITIALIZED;
    }
    if (!is_valid_permission_id(permission_id)) {
        return BLOOD_FS_ERR_INVALID_PERMISSION;
    }

#ifdef __ANDROID__
    {
        int did_attach = 0;
        JNIEnv *env = attach_env(&did_attach);
        jint result;

        if (env == NULL || g_activity_ref == NULL || g_check_method == NULL) {
            detach_env_if_needed(did_attach);
            return BLOOD_FS_ERR_PLATFORM;
        }

        result = (*env)->CallIntMethod(env, g_activity_ref, g_check_method, (jint)permission_id);
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            detach_env_if_needed(did_attach);
            return BLOOD_FS_ERR_PLATFORM;
        }

        detach_env_if_needed(did_attach);
        return (int32_t)result;
    }
#else
    return BLOOD_FS_ERR_NOT_INITIALIZED;
#endif
}

int32_t blood_fs_request_permission(int32_t permission_id, int32_t request_code) {
    int32_t slot_index;

    if (!atomic_load_explicit(&g_initialized, memory_order_acquire)) {
        return BLOOD_FS_ERR_NOT_INITIALIZED;
    }
    if (!is_valid_permission_id(permission_id)) {
        return BLOOD_FS_ERR_INVALID_PERMISSION;
    }
    if (request_code <= 0) {
        return BLOOD_FS_ERR_INVALID_REQUEST_CODE;
    }

    slot_index = reserve_slot(request_code);
    if (slot_index < 0) {
        return slot_index;
    }

#ifdef __ANDROID__
    {
        int did_attach = 0;
        JNIEnv *env = attach_env(&did_attach);
        jint result;

        if (env == NULL || g_activity_ref == NULL || g_request_method == NULL) {
            detach_env_if_needed(did_attach);
            release_slot(slot_index);
            return BLOOD_FS_ERR_PLATFORM;
        }

        result = (*env)->CallIntMethod(
            env,
            g_activity_ref,
            g_request_method,
            (jint)permission_id,
            (jint)request_code
        );
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            detach_env_if_needed(did_attach);
            release_slot(slot_index);
            return BLOOD_FS_ERR_PLATFORM;
        }

        detach_env_if_needed(did_attach);
        if (result != 0) {
            release_slot(slot_index);
            return BLOOD_FS_ERR_PLATFORM;
        }
        return 0;
    }
#else
    release_slot(slot_index);
    return BLOOD_FS_ERR_NOT_INITIALIZED;
#endif
}

int32_t blood_fs_poll_result(int32_t request_code) {
    size_t i;

    if (!atomic_load_explicit(&g_initialized, memory_order_acquire)) {
        return BLOOD_FS_ERR_NOT_INITIALIZED;
    }
    if (request_code <= 0) {
        return BLOOD_FS_ERR_INVALID_REQUEST_CODE;
    }

    for (i = 0; i < BLOOD_FS_MAX_PENDING; i++) {
        int32_t existing = atomic_load_explicit(&g_slots[i].request_code, memory_order_acquire);
        if (existing == request_code) {
            return atomic_load_explicit(&g_slots[i].status, memory_order_acquire);
        }
    }

    return BLOOD_FS_ERR_INVALID_REQUEST_CODE;
}

void blood_fs_on_permission_result(int32_t request_code, int32_t status_code) {
    size_t i;
    int32_t normalized;

    if (request_code <= 0) {
        return;
    }

    if (status_code == BLOOD_FS_STATUS_GRANTED ||
        status_code == BLOOD_FS_STATUS_DENIED ||
        status_code == BLOOD_FS_STATUS_PERMANENTLY_DENIED) {
        normalized = status_code;
    } else {
        normalized = BLOOD_FS_ERR_PLATFORM;
    }

    for (i = 0; i < BLOOD_FS_MAX_PENDING; i++) {
        int32_t existing = atomic_load_explicit(&g_slots[i].request_code, memory_order_acquire);
        if (existing == request_code) {
            atomic_store_explicit(&g_slots[i].status, normalized, memory_order_release);
            return;
        }
    }
}

#ifdef __ANDROID__
JNIEXPORT void JNICALL
Java_com_vinny_bloodfs_BloodFsActivity_nativeOnPermissionResult(
    JNIEnv *env,
    jobject thiz,
    jint request_code,
    jint status_code
) {
    (void)env;
    (void)thiz;
    blood_fs_on_permission_result((int32_t)request_code, (int32_t)status_code);
}
#endif
