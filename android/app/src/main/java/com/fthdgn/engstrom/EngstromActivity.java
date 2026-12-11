package com.fthdgn.engstrom;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.UriPermission;
import android.database.Cursor;
import android.net.Uri;
import android.net.wifi.WifiManager;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.util.Log;

import java.util.ArrayList;

import org.libsdl.app.SDLActivity;

/**
 * Engstrom's activity: SDL's, with SDL linked into the game's own library
 * (libmain.so, the "engstrom" CMake target), so that is the only one loaded.
 *
 * Also the folder picker for the game's files (docs/port/android.md, "Files"):
 * Android's own (the Storage Access Framework), its folder kept readable
 * across starts, and the folder's files listed and opened for the game
 * (src/platform/sdl3/android_files.cpp calls these through JNI).
 */
public class EngstromActivity extends SDLActivity {
    private static final String TAG = "Engstrom";
    private static final int PICK_FOLDER = 0x454e;  // ours, apart from SDL's own requests

    // The picker's state: 0 none or waiting, 1 picked (pickedUri), 2 cancelled.
    private static volatile int pickState = 0;
    private static volatile String pickedUri = "";

    // Held while in the foreground so Wi-Fi does not drop incoming broadcast
    // packets: without it a LAN host never hears the search broadcasts and
    // stays invisible, though it can still join a game (unicast replies are
    // not dropped). The Wi-Fi lock keeps the radio awake so those broadcasts
    // arrive promptly rather than only at the radio's power-save wake-ups,
    // which otherwise makes a host take a while to appear. Gameplay is
    // unicast and unaffected. docs/port/android.md, "LAN".
    private WifiManager.MulticastLock multicastLock;
    private WifiManager.WifiLock wifiLock;

    @Override
    protected String[] getLibraries() {
        return new String[] {"main"};
    }

    @Override
    protected void onResume() {
        super.onResume();
        try {
            WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
            if (wifi != null) {
                if (multicastLock == null) {
                    multicastLock = wifi.createMulticastLock("engstrom-lan");
                    multicastLock.setReferenceCounted(false);
                }
                if (wifiLock == null) {
                    int mode = android.os.Build.VERSION.SDK_INT >= 29 ? WifiManager.WIFI_MODE_FULL_LOW_LATENCY
                                                                      : WifiManager.WIFI_MODE_FULL_HIGH_PERF;
                    wifiLock = wifi.createWifiLock(mode, "engstrom-lan");
                    wifiLock.setReferenceCounted(false);
                }
            }
            if (multicastLock != null && !multicastLock.isHeld()) multicastLock.acquire();
            if (wifiLock != null && !wifiLock.isHeld()) wifiLock.acquire();
        } catch (Exception e) {
            Log.w(TAG, "no Wi-Fi lock (hosting a LAN game may be slow to appear): " + e);
        }
    }

    @Override
    protected void onPause() {
        try {
            if (multicastLock != null && multicastLock.isHeld()) multicastLock.release();
            if (wifiLock != null && wifiLock.isHeld()) wifiLock.release();
        } catch (Exception e) {
            Log.w(TAG, "Wi-Fi lock not released: " + e);
        }
        super.onPause();
    }

    /** Opens Android's folder picker; pickState() says when it closes. */
    public static boolean pickFolder() {
        final SDLActivity activity = mSingleton;
        if (activity == null) return false;
        pickState = 0;
        activity.runOnUiThread(() -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
            try {
                activity.startActivityForResult(intent, PICK_FOLDER);
            } catch (Exception e) {
                Log.e(TAG, "no folder picker: " + e);
                pickState = 2;
            }
        });
        return true;
    }

    public static int pickState() {
        return pickState;
    }

    public static String pickedUri() {
        return pickedUri;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode != PICK_FOLDER) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        Uri uri = resultCode == RESULT_OK && data != null ? data.getData() : null;
        if (uri == null) {
            pickState = 2;
            return;
        }
        try {
            // Readable after a restart too.
            getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
        } catch (SecurityException e) {
            Log.w(TAG, "the folder's permission is not kept: " + e);
        }
        pickedUri = uri.toString();
        pickState = 1;
    }

    /** Engstrom may still read the folder at `treeUri` (its permission was kept). */
    public static boolean canRead(String treeUri) {
        ContentResolver resolver = mSingleton.getContentResolver();
        for (UriPermission p : resolver.getPersistedUriPermissions()) {
            if (p.isReadPermission() && p.getUri().toString().equals(treeUri)) return true;
        }
        return false;
    }

    /**
     * Every file and folder under the tree, a line each: "F" or "D", tab, the
     * size, tab, the document id, tab, the path below the tree ('/'
     * separated). Null when it cannot be read.
     */
    public static String[] listTree(String treeUri) {
        try {
            ContentResolver resolver = mSingleton.getContentResolver();
            Uri tree = Uri.parse(treeUri);
            ArrayList<String> out = new ArrayList<>();
            ArrayList<String[]> pending = new ArrayList<>();  // {document id, path}
            pending.add(new String[] {DocumentsContract.getTreeDocumentId(tree), ""});
            final String[] columns = {DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                                      DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                                      DocumentsContract.Document.COLUMN_MIME_TYPE,
                                      DocumentsContract.Document.COLUMN_SIZE};
            while (!pending.isEmpty()) {
                String[] folder = pending.remove(pending.size() - 1);
                Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, folder[0]);
                try (Cursor c = resolver.query(children, columns, null, null, null)) {
                    if (c == null) continue;
                    while (c.moveToNext()) {
                        String id = c.getString(0);
                        String name = c.getString(1);
                        boolean isFolder = DocumentsContract.Document.MIME_TYPE_DIR.equals(c.getString(2));
                        long size = c.isNull(3) ? 0 : c.getLong(3);
                        String path = folder[1].isEmpty() ? name : folder[1] + "/" + name;
                        out.add((isFolder ? "D" : "F") + "\t" + size + "\t" + id + "\t" + path);
                        if (isFolder) pending.add(new String[] {id, path});
                    }
                }
            }
            return out.toArray(new String[0]);
        } catch (Exception e) {
            Log.e(TAG, "cannot list " + treeUri + ": " + e);
            return null;
        }
    }

    /** A file of the tree opened for reading: its file descriptor (the caller closes it), or -1. */
    public static int openDocument(String treeUri, String documentId) {
        try {
            Uri uri = DocumentsContract.buildDocumentUriUsingTree(Uri.parse(treeUri), documentId);
            ParcelFileDescriptor pfd = mSingleton.getContentResolver().openFileDescriptor(uri, "r");
            return pfd == null ? -1 : pfd.detachFd();
        } catch (Exception e) {
            Log.e(TAG, "cannot open " + documentId + ": " + e);
            return -1;
        }
    }
}
