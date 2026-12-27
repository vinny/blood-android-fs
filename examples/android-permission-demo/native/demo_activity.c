#include "android_fs_bridge.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* Blood @export functions compiled into this same cdylib. */
extern int32_t blood_fs_demo_status_label(int32_t code);
extern int32_t blood_fs_demo_should_request(int32_t status_code);
extern int32_t blood_last_trap_code(void);

#ifdef __ANDROID__
#include <android/input.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <jni.h>
#include <sys/stat.h>
#include <unistd.h>

#define LOG_TAG "BloodFsDemo"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

static const int32_t DEMO_REQUEST_CODE = 1001;
static const int32_t DEMO_DOC_REQUEST_CODE = 2001;
static const int32_t DEMO_TREE_REQUEST_CODE = 3001;
static const int32_t BENCH_ITERATIONS = 10000;
static AInputQueue *g_input_queue = NULL;

static int64_t monotonic_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000LL + (int64_t)ts.tv_nsec / 1000LL;
}

static void log_memory(const char *label) {
    FILE *f = fopen("/proc/self/status", "r");
    char line[256];
    long vm_rss_kb = -1;
    long vm_hwm_kb = -1;

    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (strncmp(line, "VmRSS:", 6) == 0) {
            sscanf(line + 6, "%ld", &vm_rss_kb);
        } else if (strncmp(line, "VmHWM:", 6) == 0) {
            sscanf(line + 6, "%ld", &vm_hwm_kb);
        }
    }
    fclose(f);
    LOGI("MEM[%s] VmRSS=%ld kB VmHWM=%ld kB", label, vm_rss_kb, vm_hwm_kb);
}

static const char *status_name(int32_t code) {
    switch (code) {
        case BLOOD_FS_STATUS_GRANTED:            return "Granted";
        case BLOOD_FS_STATUS_DENIED:             return "Denied";
        case BLOOD_FS_STATUS_PERMANENTLY_DENIED: return "PermanentlyDenied";
        case BLOOD_FS_STATUS_PENDING:            return "Pending";
        case BLOOD_FS_ERR_NOT_INITIALIZED:       return "NotInitialized";
        case BLOOD_FS_ERR_INVALID_PERMISSION:    return "InvalidPermission";
        case BLOOD_FS_ERR_INVALID_REQUEST_CODE:  return "InvalidRequestCode";
        case BLOOD_FS_ERR_ALREADY_PENDING:       return "AlreadyPending";
        case BLOOD_FS_ERR_PLATFORM:              return "PlatformError";
        case BLOOD_FS_DOC_PENDING:               return "DocPending";
        case BLOOD_FS_DOC_CANCELLED:             return "DocCancelled";
        case BLOOD_FS_DOC_CONSUMED:              return "DocConsumed";
        default:                                 return "Unknown";
    }
}

static void inspect_and_close_document_fd(int32_t fd) {
    struct stat st;
    uint8_t buf[64];
    ssize_t n;
    int64_t t0 = monotonic_us();
    int64_t size = -1;

    if (fstat(fd, &st) == 0) {
        size = (int64_t)st.st_size;
    }
    n = pread(fd, buf, sizeof(buf), 0);
    if (n < 0) {
        n = read(fd, buf, sizeof(buf));
    }
    int64_t t1 = monotonic_us();

    if (n > 0) {
        char hex[3 * 16 + 1];
        ssize_t preview = n < 16 ? n : 16;
        ssize_t i;
        for (i = 0; i < preview; i++) {
            snprintf(hex + (i * 3), 4, "%02x ", buf[i]);
        }
        hex[preview * 3] = '\0';
        LOGI("SAF fd=%d size=%lld bytes read=%zd bytes in %lld us head=[%s]",
             fd, (long long)size, n, (long long)(t1 - t0), hex);
    } else {
        LOGI("SAF fd=%d size=%lld bytes read=%zd in %lld us",
             fd, (long long)size, n, (long long)(t1 - t0));
    }

    int32_t close_rc = blood_fs_close_fd(fd);
    LOGI("SAF close_fd(%d) -> rc=%d", fd, close_rc);
}

static void run_check_benchmark(void) {
    int64_t t0 = monotonic_us();
    int32_t granted = 0;
    int32_t i;

    for (i = 0; i < BENCH_ITERATIONS; i++) {
        int32_t st = blood_fs_check_permission(BLOOD_FS_PERM_READ_MEDIA_IMAGES);
        if (blood_fs_demo_status_label(st) == BLOOD_FS_STATUS_GRANTED) {
            granted++;
        }
    }
    int64_t t1 = monotonic_us();
    int64_t total_us = t1 - t0;
    double avg_us = (double)total_us / (double)BENCH_ITERATIONS;
    LOGI("BENCH blood+jni check_permission x%d total=%lld us avg=%.3f us granted=%d trap=%d",
         BENCH_ITERATIONS, (long long)total_us, avg_us, granted, blood_last_trap_code());
}

static void trigger_permission_check_and_request(int run_bench) {
    int64_t t0 = monotonic_us();
    int32_t status = blood_fs_check_permission(BLOOD_FS_PERM_READ_MEDIA_IMAGES);
    int32_t label = blood_fs_demo_status_label(status);
    int32_t should_req = blood_fs_demo_should_request(status);
    int64_t t1 = monotonic_us();

    LOGI("check_permission -> %s (raw=%d blood_label=%d should_request=%d trap=%d) in %lld us",
         status_name(label), status, label, should_req, blood_last_trap_code(), (long long)(t1 - t0));

    if (run_bench) {
        run_check_benchmark();
    }

    if (should_req != 0) {
        int64_t r0 = monotonic_us();
        int32_t rc = blood_fs_request_permission(BLOOD_FS_PERM_READ_MEDIA_IMAGES, DEMO_REQUEST_CODE);
        int64_t r1 = monotonic_us();
        LOGI("request_permission -> rc=%d in %lld us", rc, (long long)(r1 - r0));
    }
}

static int on_input_event(int fd, int events, void *data) {
    AInputEvent *event = NULL;
    (void)fd;
    (void)events;
    (void)data;

    while (g_input_queue != NULL && AInputQueue_getEvent(g_input_queue, &event) >= 0) {
        if (AInputQueue_preDispatchEvent(g_input_queue, event)) {
            continue;
        }
        int32_t type = AInputEvent_getType(event);
        int32_t handled = 0;

        if (type == AINPUT_EVENT_TYPE_MOTION) {
            int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
            if (action == AMOTION_EVENT_ACTION_DOWN) {
                int64_t t0 = monotonic_us();
                int32_t rc = blood_fs_open_document_picker(DEMO_DOC_REQUEST_CODE);
                int64_t t1 = monotonic_us();
                LOGI("touch down: open_document_picker(%d) -> rc=%d in %lld us",
                     DEMO_DOC_REQUEST_CODE, rc, (long long)(t1 - t0));
                handled = 1;
            }
        }

        AInputQueue_finishEvent(g_input_queue, event, handled);
    }
    return 1;
}

static void on_input_queue_created(ANativeActivity *activity, AInputQueue *queue) {
    g_input_queue = queue;
    ALooper *looper = ALooper_forThread();
    LOGI("on_input_queue_created queue=%p looper=%p", (void *)queue, (void *)looper);
    if (looper != NULL) {
        AInputQueue_attachLooper(queue, looper, ALOOPER_POLL_CALLBACK, on_input_event, activity);
    }
}

static void on_input_queue_destroyed(ANativeActivity *activity, AInputQueue *queue) {
    (void)activity;
    AInputQueue_detachLooper(queue);
    if (g_input_queue == queue) {
        g_input_queue = NULL;
    }
}

static void on_resume(ANativeActivity *activity) {
    (void)activity;
    int32_t polled = blood_fs_poll_result(DEMO_REQUEST_CODE);
    if (polled != BLOOD_FS_ERR_INVALID_REQUEST_CODE) {
        int32_t label = blood_fs_demo_status_label(polled);
        LOGI("on_resume poll_result(%d) -> %s (%d)", DEMO_REQUEST_CODE, status_name(label), polled);
        log_memory("after_resume");
    }

    int32_t doc = blood_fs_poll_document(DEMO_DOC_REQUEST_CODE);
    if (doc >= 0) {
        inspect_and_close_document_fd(doc);
        int32_t second = blood_fs_poll_document(DEMO_DOC_REQUEST_CODE);
        LOGI("SAF second poll_document(%d) -> %s (%d)",
             DEMO_DOC_REQUEST_CODE, status_name(second), second);
        log_memory("after_saf");
    } else if (doc != BLOOD_FS_ERR_INVALID_REQUEST_CODE && doc != BLOOD_FS_DOC_CONSUMED) {
        LOGI("on_resume poll_document(%d) -> %s (%d)",
             DEMO_DOC_REQUEST_CODE, status_name(doc), doc);
    }

    uint8_t tree_uri[BLOOD_FS_MAX_URI_LEN];
    int32_t uri_len = blood_fs_poll_tree(DEMO_TREE_REQUEST_CODE, tree_uri, sizeof(tree_uri) - 1);
    if (uri_len >= 0) {
        tree_uri[uri_len] = '\0';
        LOGI("TREE granted uri_len=%d uri=%s", uri_len, (char *)tree_uri);

        uint8_t list_buf[16384];
        int64_t l0 = monotonic_us();
        int32_t list_len = blood_fs_list_tree((char *)tree_uri, "", list_buf, sizeof(list_buf) - 1);
        int64_t l1 = monotonic_us();
        if (list_len >= 0) {
            list_buf[list_len] = '\0';
            int32_t preview = list_len > 512 ? 512 : list_len;
            list_buf[preview] = '\0';
            LOGI("TREE list_tree bytes=%d in %lld us:\n%s",
                 list_len, (long long)(l1 - l0), (char *)list_buf);
        } else {
            LOGE("TREE list_tree failed: %s (%d)", status_name(list_len), list_len);
        }

        int32_t second_tree = blood_fs_poll_tree(DEMO_TREE_REQUEST_CODE, tree_uri, sizeof(tree_uri) - 1);
        LOGI("TREE second poll_tree(%d) -> %s (%d)",
             DEMO_TREE_REQUEST_CODE, status_name(second_tree), second_tree);
        log_memory("after_tree");
    } else if (uri_len != BLOOD_FS_ERR_INVALID_REQUEST_CODE && uri_len != BLOOD_FS_DOC_CONSUMED) {
        LOGI("on_resume poll_tree(%d) -> %s (%d)",
             DEMO_TREE_REQUEST_CODE, status_name(uri_len), uri_len);
    }
}

static void on_destroy(ANativeActivity *activity) {
    (void)activity;
    blood_fs_shutdown();
    LOGI("bridge shut down");
}

static void native_on_permission_result(
    JNIEnv *env,
    jclass clazz,
    jint request_code,
    jint status_code
) {
    (void)env;
    (void)clazz;
    blood_fs_on_permission_result((int32_t)request_code, (int32_t)status_code);
}

static void native_on_document_result(
    JNIEnv *env,
    jclass clazz,
    jint request_code,
    jint fd
) {
    (void)env;
    (void)clazz;
    blood_fs_on_document_result((int32_t)request_code, (int32_t)fd);
}

static const JNINativeMethod g_jni_methods[] = {
    { "nativeOnPermissionResult", "(II)V", (void *)native_on_permission_result },
    { "nativeOnDocumentResult", "(II)V", (void *)native_on_document_result },
};

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    JNIEnv *env = NULL;
    jclass cls;
    (void)reserved;

    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || env == NULL) {
        return JNI_ERR;
    }
    cls = (*env)->FindClass(env, "com/vinny/bloodfs/BloodFsActivity");
    if (cls == NULL) {
        return JNI_ERR;
    }
    if ((*env)->RegisterNatives(env, cls, g_jni_methods, 2) != JNI_OK) {
        (*env)->DeleteLocalRef(env, cls);
        return JNI_ERR;
    }
    (*env)->DeleteLocalRef(env, cls);
    return JNI_VERSION_1_6;
}

__attribute__((visibility("default")))
void ANativeActivity_onCreate(
    ANativeActivity *activity,
    void *saved_state,
    size_t saved_state_size
) {
    int64_t t0;
    int64_t t1;
    int32_t init_rc;

    (void)saved_state;
    (void)saved_state_size;

    activity->callbacks->onInputQueueCreated = on_input_queue_created;
    activity->callbacks->onInputQueueDestroyed = on_input_queue_destroyed;
    activity->callbacks->onResume = on_resume;
    activity->callbacks->onDestroy = on_destroy;

    log_memory("before_init");

    t0 = monotonic_us();
    init_rc = blood_fs_init(activity);
    t1 = monotonic_us();

    if (init_rc != 0) {
        LOGE("blood_fs_init failed: %s (%d)", status_name(init_rc), init_rc);
        return;
    }

    LOGI("blood_fs_init ok in %lld us", (long long)(t1 - t0));
    log_memory("after_init");
    trigger_permission_check_and_request(1);
    log_memory("after_bench");

    /* Launch SAF folder picker on startup to test ACTION_OPEN_DOCUMENT_TREE end-to-end. */
    if (blood_fs_check_permission(BLOOD_FS_PERM_READ_MEDIA_IMAGES) == BLOOD_FS_STATUS_GRANTED) {
        int64_t s0 = monotonic_us();
        int32_t tree_rc = blood_fs_open_folder_picker(DEMO_TREE_REQUEST_CODE);
        int64_t s1 = monotonic_us();
        LOGI("startup open_folder_picker(%d) -> rc=%d in %lld us",
             DEMO_TREE_REQUEST_CODE, tree_rc, (long long)(s1 - s0));
    }
}

void blood_fs_demo_log(int32_t code) {
    LOGI("status code: %s (%d)", status_name(code), code);
}
#else
void blood_fs_demo_log(int32_t code) {
    fprintf(stderr, "[BloodFsDemo] status code: %d\n", code);
}
#endif
