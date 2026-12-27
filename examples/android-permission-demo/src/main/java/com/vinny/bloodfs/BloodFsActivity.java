package com.vinny.bloodfs;

import android.Manifest;
import android.app.Activity;
import android.app.NativeActivity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;

/**
 * Minimal NativeActivity subclass that forwards runtime permission checks,
 * permission requests, SAF document/folder pickers, tree listing, and results
 * to the C/JNI shim.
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

    private final Set<Integer> folderRequestCodes = ConcurrentHashMap.newKeySet();

    private static native void nativeOnPermissionResult(int requestCode, int statusCode);
    private static native void nativeOnDocumentResult(int requestCode, int fd);
    private static native void nativeOnTreeResult(int requestCode, String treeUri);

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

    private static String sanitizeField(String value) {
        if (value == null) {
            return "";
        }
        return value.replace('\t', ' ').replace('\r', ' ').replace('\n', ' ');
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
        folderRequestCodes.remove(requestCode);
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

    public int openFolderPickerFromNative(final int requestCode) {
        folderRequestCodes.add(requestCode);
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                intent.addFlags(
                    Intent.FLAG_GRANT_READ_URI_PERMISSION
                        | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION
                        | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION
                );
                startActivityForResult(intent, requestCode);
            }
        });
        return 0;
    }

    public String listTreeEntriesFromNative(String treeUriStr, String folderUriStr) {
        if (treeUriStr == null || treeUriStr.isEmpty()) {
            return null;
        }
        Uri treeUri = Uri.parse(treeUriStr);
        String parentDocId = (folderUriStr == null || folderUriStr.isEmpty())
            ? DocumentsContract.getTreeDocumentId(treeUri)
            : DocumentsContract.getDocumentId(Uri.parse(folderUriStr));
        Uri childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, parentDocId);
        String[] projection = new String[] {
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE,
            DocumentsContract.Document.COLUMN_SIZE
        };

        StringBuilder out = new StringBuilder();
        Cursor cursor = null;
        try {
            cursor = getContentResolver().query(childrenUri, projection, null, null, null);
            if (cursor == null) {
                return null;
            }
            while (cursor.moveToNext()) {
                String docId = cursor.getString(0);
                String name = sanitizeField(cursor.getString(1));
                String mime = sanitizeField(cursor.getString(2));
                long size = cursor.isNull(3) ? 0L : Math.max(0L, cursor.getLong(3));
                int isDir = DocumentsContract.Document.MIME_TYPE_DIR.equals(mime) ? 1 : 0;
                Uri docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId);

                out.append(isDir)
                    .append('\t')
                    .append(size)
                    .append('\t')
                    .append(mime)
                    .append('\t')
                    .append(sanitizeField(docUri.toString()))
                    .append('\t')
                    .append(name)
                    .append('\n');
            }
            return out.toString();
        } catch (Exception e) {
            return null;
        } finally {
            if (cursor != null) {
                cursor.close();
            }
        }
    }

    public int openTreeDocumentFromNative(String docUriStr) {
        if (docUriStr == null || docUriStr.isEmpty()) {
            return -1;
        }
        try {
            ParcelFileDescriptor pfd = getContentResolver().openFileDescriptor(Uri.parse(docUriStr), "r");
            if (pfd == null) {
                return -1;
            }
            return pfd.detachFd();
        } catch (Exception e) {
            return -1;
        }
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
        if (folderRequestCodes.remove(requestCode)) {
            if (resultCode != Activity.RESULT_OK || data == null || data.getData() == null) {
                nativeOnTreeResult(requestCode, null);
                return;
            }
            Uri treeUri = data.getData();
            try {
                getContentResolver().takePersistableUriPermission(
                    treeUri, Intent.FLAG_GRANT_READ_URI_PERMISSION
                );
            } catch (SecurityException ignored) {
                // Some document providers do not grant persistable permissions.
            }
            nativeOnTreeResult(requestCode, treeUri.toString());
            return;
        }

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
