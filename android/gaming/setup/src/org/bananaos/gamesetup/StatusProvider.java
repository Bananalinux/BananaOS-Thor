/*
 * content://org.bananaos.gamesetup.status : one row per shipped app (package, state), plus a row
 * ("@running", "1"/"0"). Readable by holders of org.bananaos.gamesetup.permission.READ_STATUS (signature: the
 * launcher and the menu built with the platform certificate). Read only.
 */
package org.bananaos.gamesetup;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;

import java.util.Map;
import java.util.TreeMap;

public class StatusProvider extends ContentProvider {
    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder) {
        SharedPreferences p = getContext().getSharedPreferences(Status.FILE, Context.MODE_PRIVATE);
        MatrixCursor c = new MatrixCursor(new String[] {"package", "state"});
        c.addRow(new Object[] {Status.KEY_RUNNING, p.getBoolean(Status.KEY_RUNNING, false) ? "1" : "0"});
        for (Map.Entry<String, ?> e : new TreeMap<>(p.getAll()).entrySet()) {
            if (!e.getKey().equals(Status.KEY_RUNNING)) c.addRow(new Object[] {e.getKey(), String.valueOf(e.getValue())});
        }
        return c;
    }

    @Override
    public String getType(Uri uri) {
        return "vnd.android.cursor.dir/vnd.org.bananaos.gamesetup.status";
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException("read only");
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("read only");
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("read only");
    }
}
