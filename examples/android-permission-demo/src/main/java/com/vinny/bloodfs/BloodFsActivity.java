package com.vinny.bloodfs;

import android.Manifest;
import android.app.NativeActivity;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.os.Build;

/**
 * Minimal NativeActivity subclass that forwards runtime permission checks,
 * permission requests, and results to the C/JNI shim.
 */
public class BloodFsActivity extends NativeActivity {
    public static final int PERM_READ_MEDIA_IMAGES = 1;
    public static final int PERM_READ_EXTERNAL_STORAGE = 2;
    public static final int PERM_WRITE_EXTERNAL_STORAGE = 3;

    public static final int STATUS_GRANTED = 0;
    public static final int STATUS_DENIED = 1;
    public static final int STATUS_PERMANENTLY_DENIED = 2;

    private static final String PREFS_NAME = "blood_fs_prefs";
    private static final String ASKED_PREFIX = "asked_";

    private static native void nativeOnPermissionResult(int requestCode, int statusCode);

    private String resolveAndroidPermission(int permissionId) {
        if (permissionId == PERM_READ_MEDIA_IMAGES) {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
                return Manifest.permission.READ_MEDIA_IMAGES;
            }
            return Manifest.permission.READ_EXTERNAL_STORAGE;
        }
        if (permissionId == PERM_READ_EXTERNAL_STORAGE) {
            return Manifest.permission.READ_EXTERNAL_STORAGE;
        }
        if (permissionId == PERM_WRITE_EXTERNAL_STORAGE) {
            return Manifest.permission.WRITE_EXTERNAL_STORAGE;
        }
        return null;
    }

    private boolean wasAsked(String permission) {
        SharedPreferences prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        return prefs.getBoolean(ASKED_PREFIX + permission, false);
    }

    private void markAsked(String permission) {
        SharedPreferences prefs = getSharedPreferences(PREFS_NAME, MODE_PRIVATE);
        prefs.edit().putBoolean(ASKED_PREFIX + permission, true).apply();
    }

    private int evaluateStatus(String permission) {
        if (checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED) {
            return STATUS_GRANTED;
        }
        if (wasAsked(permission) && !shouldShowRequestPermissionRationale(permission)) {
            return STATUS_PERMANENTLY_DENIED;
        }
        return STATUS_DENIED;
    }

    public int checkPermissionFromNative(int permissionId) {
        if (permissionId == PERM_WRITE_EXTERNAL_STORAGE && Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            return STATUS_GRANTED;
        }
        String permission = resolveAndroidPermission(permissionId);
        if (permission == null) {
            return -2;
        }
        return evaluateStatus(permission);
    }

    public int requestPermissionFromNative(final int permissionId, final int requestCode) {
        if (permissionId == PERM_WRITE_EXTERNAL_STORAGE && Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            nativeOnPermissionResult(requestCode, STATUS_GRANTED);
            return 0;
        }
        final String permission = resolveAndroidPermission(permissionId);
        if (permission == null) {
            return -2;
        }
        if (checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED) {
            nativeOnPermissionResult(requestCode, STATUS_GRANTED);
            return 0;
        }
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                markAsked(permission);
                requestPermissions(new String[] { permission }, requestCode);
            }
        });
        return 0;
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        if (permissions.length == 0 || grantResults.length == 0) {
            nativeOnPermissionResult(requestCode, STATUS_DENIED);
            return;
        }
        if (grantResults[0] == PackageManager.PERMISSION_GRANTED) {
            nativeOnPermissionResult(requestCode, STATUS_GRANTED);
            return;
        }
        String permission = permissions[0];
        if (wasAsked(permission) && !shouldShowRequestPermissionRationale(permission)) {
            nativeOnPermissionResult(requestCode, STATUS_PERMANENTLY_DENIED);
        } else {
            nativeOnPermissionResult(requestCode, STATUS_DENIED);
        }
    }
}
