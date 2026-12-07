package org.hypnos.launcher;

import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.LauncherActivityInfo;
import android.content.pm.LauncherApps;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffXfermode;
import android.graphics.drawable.AdaptiveIconDrawable;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.InsetDrawable;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.UserHandle;
import android.util.Log;

import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;

/**
 * The installed apps, as the app drawer shows them: every launchable activity of every profile (LauncherApps), sorted by
 * label, without this launcher. The list is built once and kept until a package is added, removed or changed (LauncherApps'
 * callback) or the language changes; list() between those returns the same List, so a UI may call it every frame.
 *
 * Icons: Entry.drawable() is the app's own icon (an AdaptiveIconDrawable when the app has one); Entry.icon(size) renders it
 * to a Bitmap in the system's icon shape (config_icon_mask, the theme's shape), legacy square icons wrapped onto a white
 * adaptive background so every icon has the same outline; Entry.icon(size, mask) does the same for a shape of our own.
 * Rendering is slow (a package's resources): call icon() off the main thread. Results are kept in a small LRU.
 *
 * Call init(Context) once (App.onCreate) before anything here or in Switcher.
 */
final class Apps {
    private static final String TAG = "HypnosApps";
    private static final int ICON_CACHE = 160;		// (the drawer's pages and the dock; ~160 x 192^2 x 4 B ~ 23 MB worst case)
    /** a legacy (non-adaptive) icon sits this far inside the 108-unit foreground layer on each side (fits the 66-unit safe zone) */
    private static final float LEGACY_INSET = 0.2f;

    static Context app;
    private static LauncherApps la;
    private static final Handler main = new Handler(Looper.getMainLooper());
    private static volatile Runnable listener;
    private static List<Entry> entries;			// (null: rebuild at the next list())
    private static final Lru<String, Icon> icons = new Lru<>(ICON_CACHE);
    /**
     * bumped (holding icons) each time icons are dropped: a render begun before is returned but not kept, since it may
     * be the icon of the app as it was before an update
     */
    private static volatile int iconGen;

    private Apps() {}

    /** one launchable activity */
    static final class Entry {
        final String label, pkg, activity;
        final UserHandle user;
        final LauncherActivityInfo info;
        final String key;			// (user/pkg/activity: the icon cache's key, kept across list rebuilds)
        private final String[] order;		// (TaskRules.labelOrder's row)

        Entry(LauncherActivityInfo i) {
            CharSequence l = i.getLabel();
            ComponentName cn = i.getComponentName();
            info = i;
            user = i.getUser();
            pkg = cn.getPackageName();
            activity = cn.getClassName();
            label = l != null ? l.toString() : pkg;
            key = user.hashCode() + "/" + pkg + "/" + activity;
            order = new String[] { label, pkg, activity };
        }

        ComponentName component() { return new ComponentName(pkg, activity); }

        /**
         * The app's icon as it ships it, at a density (0: the display's): an AdaptiveIconDrawable for apps with one, so a
         * View may draw it (and animate its layers) itself. Not badged for work profiles. null if it cannot be loaded.
         */
        Drawable drawable(int densityDpi) {
            try { return info.getIcon(densityDpi); } catch (Exception e) { Log.w(TAG, "icon " + key + ": " + e); return null; }
        }

        /** the icon at sizePx x sizePx in the system's icon shape (cached; null if it cannot be loaded). Off the main thread. */
        Bitmap icon(int sizePx) { return icon(sizePx, null); }

        /**
         * The icon in a shape of our own: mask is a Path in a 100 x 100 box (as config_icon_mask is written), scaled to
         * sizePx; null for the system's shape. Cached per size (the dock and the drawer ask for different sizes of the
         * same app; one mask per size, the last asked for). Off the main thread.
         */
        Bitmap icon(int sizePx, Path mask) {
            if (sizePx <= 0) return null;
            Icon c = icons.get(key + "@" + sizePx);
            if (c != null && c.size == sizePx && c.mask == mask) return c.bitmap;
            int gen = iconGen;
            Bitmap b = render(drawable(densityFor(sizePx)), sizePx, mask);
            if (b != null) synchronized (icons) { if (gen == iconGen) icons.put(key + "@" + sizePx, new Icon(b, sizePx, mask)); }
            return b;
        }

        /** the system-shaped icon at sizePx if it is cached already, else null: no rendering, so any thread may ask */
        Bitmap cachedIcon(int sizePx) {
            Icon c = icons.get(key + "@" + sizePx);
            return c != null && c.mask == null ? c.bitmap : null;
        }

        /** starts the app as the drawer does (its launch activity, its profile); false if it could not */
        boolean start(Bundle options) {
            try { la.startMainActivity(component(), user, null, options); return true; }
            catch (Exception e) { Log.w(TAG, "start " + key + ": " + e); return false; }
        }

        @Override public String toString() { return label + " (" + pkg + "/" + activity + ")"; }
    }

    private static final class Icon {
        final Bitmap bitmap; final int size; final Path mask;
        Icon(Bitmap b, int s, Path m) { bitmap = b; size = s; mask = m; }
    }

    static synchronized void init(Context c) {
        if (app != null) return;
        app = c.getApplicationContext();
        la = app.getSystemService(LauncherApps.class);
        la.registerCallback(callback, main);
        IntentFilter f = new IntentFilter(Intent.ACTION_LOCALE_CHANGED);
        f.addAction(Intent.ACTION_CONFIGURATION_CHANGED);	// (an icon-shape or density change: icons drawn again)
        app.registerReceiver(new BroadcastReceiver() {
            @Override public void onReceive(Context ctx, Intent i) {
                synchronized (icons) { iconGen++; icons.clear(); }
                if (Intent.ACTION_LOCALE_CHANGED.equals(i.getAction())) changed((String) null);
            }
        }, f, null, main);
    }

    /** onChanged runs on the main thread after any package add, remove or change (or a language change); null: none */
    static void setListener(Runnable onChanged) { listener = onChanged; }

    /** the apps, sorted by label, without this launcher. The same List until something changes; do not modify it. */
    static synchronized List<Entry> list() {
        if (entries != null) return entries;
        if (la == null) throw new IllegalStateException("Apps.init first");
        ArrayList<Entry> l = new ArrayList<>();
        for (UserHandle u : la.getProfiles()) {
            for (LauncherActivityInfo i : la.getActivityList(null, u)) {
                if (TaskRules.SELF.equals(i.getComponentName().getPackageName())) continue;
                l.add(new Entry(i));
            }
        }
        final Comparator<String[]> o = TaskRules.labelOrder();
        Collections.sort(l, (a, b) -> o.compare(a.order, b.order));
        entries = Collections.unmodifiableList(l);
        return entries;
    }

    /**
     * The system's icon shape (config_icon_mask, or the theme's) as a Path at sizePx x sizePx: the outline to draw
     * focus rings or shadows around an icon from icon(size).
     */
    static Path systemShape(int sizePx) {
        AdaptiveIconDrawable a = new AdaptiveIconDrawable(new ColorDrawable(Color.WHITE), null);
        a.setBounds(0, 0, sizePx, sizePx);
        return new Path(a.getIconMask());
    }

    // (the density whose resources best fit a size: launchers pick one bucket up from the display's)
    private static int densityFor(int sizePx) {
        if (sizePx > 144) return 640;		// xxxhdpi
        if (sizePx > 96) return 480;		// xxhdpi
        if (sizePx > 72) return 320;		// xhdpi
        return 0;
    }

    /** d in an adaptive shape at size x size; mask null: the system's shape, else a 100 x 100 Path */
    static Bitmap render(Drawable d, int size, Path mask) {
        if (d == null) return null;
        try {
            AdaptiveIconDrawable a = d instanceof AdaptiveIconDrawable ? (AdaptiveIconDrawable) d
                    : new AdaptiveIconDrawable(new ColorDrawable(Color.WHITE), new InsetDrawable(d, LEGACY_INSET));
            Bitmap b = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888);
            Canvas cv = new Canvas(b);
            if (mask == null) {
                a.setBounds(0, 0, size, size);	// (draw() clips to the system shape itself)
                a.draw(cv);
                return b;
            }
            // Our own shape: the layers are 108 units for a 72-unit icon, so a quarter of the size spills out each side;
            // then everything outside the mask is cut away with an anti-aliased path.
            int out = size / 4;
            Drawable bg = a.getBackground(), fg = a.getForeground();
            if (bg != null) { bg.setBounds(-out, -out, size + out, size + out); bg.draw(cv); }
            if (fg != null) { fg.setBounds(-out, -out, size + out, size + out); fg.draw(cv); }
            Path p = new Path(mask);
            Matrix m = new Matrix();
            m.setScale(size / 100f, size / 100f);
            p.transform(m);
            Paint cut = new Paint(Paint.ANTI_ALIAS_FLAG);
            cut.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.DST_IN));
            cv.drawPath(p, cut);
            return b;
        } catch (Exception e) {
            Log.w(TAG, "render: " + e);
            return null;
        }
    }

    // (pkg null: everything changed)
    private static void changed(final String pkg) {
        synchronized (Apps.class) { entries = null; }
        synchronized (icons) {
            iconGen++;
            if (pkg == null) icons.clear();
            else icons.removeIf(k -> k.contains("/" + pkg + "/"));
        }
        Switcher.packagesChanged();
        Runnable r = listener;
        if (r == null) return;
        if (Looper.myLooper() == Looper.getMainLooper()) r.run(); else main.post(r);
    }

    private static void changed(String[] pkgs) {
        if (pkgs == null || pkgs.length != 1) changed((String) null); else changed(pkgs[0]);
    }

    private static final LauncherApps.Callback callback = new LauncherApps.Callback() {
        @Override public void onPackageRemoved(String pkg, UserHandle u) { changed(pkg); }
        @Override public void onPackageAdded(String pkg, UserHandle u) { changed(pkg); }
        @Override public void onPackageChanged(String pkg, UserHandle u) { changed(pkg); }
        @Override public void onPackagesAvailable(String[] pkgs, UserHandle u, boolean replacing) { changed(pkgs); }
        @Override public void onPackagesUnavailable(String[] pkgs, UserHandle u, boolean replacing) { changed(pkgs); }
        @Override public void onPackagesSuspended(String[] pkgs, UserHandle u) { changed(pkgs); }
        @Override public void onPackagesUnsuspended(String[] pkgs, UserHandle u) { changed(pkgs); }
    };
}
