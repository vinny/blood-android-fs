package com.vinny.bloodfs;

import android.Manifest;
import android.app.Activity;
import android.app.NativeActivity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.ParcelFileDescriptor;

/**
 * Minimal NativeActivity subclass that forwards runtime permission checks,
 * permission requests, SAF document picker launches, and results to the C/JNI shim.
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
    private static native void nativeOnDocumentResult(int requestCode, int fd);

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

    public int openDocumentPickerFromNative(final int requestCode) {
        return openDocumentPickerMimeFromNative(requestCode, "*/*");
    }

    public int openDocumentPickerMimeFromNative(final int requestCode, final String mimeType) {
        final String effectiveMime = (mimeType != null && !mimeType.isEmpty()) ? mimeType : "*/*";
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                intent.setType(effectiveMime);
                startActivityForResult(intent, requestCode);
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

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != Activity.RESULT_OK || data == null || data.getData() == null) {
            nativeOnDocumentResult(requestCode, -1);
            return;
        }
        Uri uri = data.getData();
        try {
            getContentResolver().takePersistableUriPermission(
                uri, Intent.FLAG_GRANT_READ_URI_PERMISSION
            );
        } catch (SecurityException ignored) {
            // Some document providers do not grant persistable permissions.
        }
        try {
            ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(uri, "r");
            if (pfd == null) {
                nativeOnDocumentResult(requestCode, -1);
                return;
            }
            nativeOnDocumentResult(requestCode, pfd.detachFd());
        } catch (Exception e) {
            nativeOnDocumentResult(requestCode, -1);
        }
    }
}
