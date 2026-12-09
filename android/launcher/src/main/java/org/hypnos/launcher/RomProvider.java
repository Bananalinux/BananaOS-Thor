package org.hypnos.launcher;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;

/**
 * The ROMs as content:// URIs (launch.conf's data = content, %ROMURI%), for emulators that don't read the card's
 * paths themselves: content://org.hypnos.launcher.roms/<the file's absolute path>. Not exported: an emulator reads a
 * game only through the permission its launch intent grants it, and only files under the games' folder are served.
 */
public class RomProvider extends ContentProvider {
    static final String AUTHORITY = "org.hypnos.launcher.roms";

    static Uri uriFor(Context c, String path) {
        return new Uri.Builder().scheme("content").authority(AUTHORITY).encodedPath(Uri.encode(path, "/")).build();
    }

    /** the game's file: its canonical path, which was checked (the path asked for may go through a link) */
    private static File fileOf(Uri u) throws FileNotFoundException {
        String path = u.getPath();
        if (path == null) throw new FileNotFoundException("no path: " + u);
        try {
            String canon = new File(path).getCanonicalPath();
            File roms = Core.roms;
            String base = roms != null ? roms.getCanonicalPath() : null;
            if (base == null || !canon.startsWith(base + "/")) throw new FileNotFoundException("not a game: " + u);
            return new File(canon);
        } catch (java.io.IOException e) { throw new FileNotFoundException(e.getMessage()); }
    }

    @Override public boolean onCreate() { return true; }

    @Override
    public ParcelFileDescriptor openFile(Uri u, String mode) throws FileNotFoundException {
        return ParcelFileDescriptor.open(fileOf(u), ParcelFileDescriptor.parseMode(mode));
    }

    /**
     * the game's name and size, in the columns asked for and in their order (as the platform's FileProvider: an
     * emulator that asks for SIZE alone and reads column 0 gets the size, not the name); null: both
     */
    @Override
    public Cursor query(Uri u, String[] proj, String sel, String[] args, String sort) {
        File f;
        try { f = fileOf(u); } catch (FileNotFoundException e) { return null; }
        if (proj == null) proj = new String[] { OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE };
        String[] cols = new String[proj.length];
        Object[] row = new Object[proj.length];
        int n = 0;
        for (String p : proj) {
            if (OpenableColumns.DISPLAY_NAME.equals(p)) { cols[n] = p; row[n++] = f.getName(); }
            else if (OpenableColumns.SIZE.equals(p)) { cols[n] = p; row[n++] = f.length(); }
        }
        MatrixCursor c = new MatrixCursor(java.util.Arrays.copyOf(cols, n), 1);
        c.addRow(java.util.Arrays.copyOf(row, n));
        return c;
    }

    @Override public String getType(Uri u) { return "application/octet-stream"; }
    @Override public Uri insert(Uri u, ContentValues v) { return null; }
    @Override public int delete(Uri u, String s, String[] a) { return 0; }
    @Override public int update(Uri u, ContentValues v, String s, String[] a) { return 0; }
}
