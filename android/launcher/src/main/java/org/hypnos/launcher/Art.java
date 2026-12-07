package org.hypnos.launcher;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.util.LruCache;

import java.io.File;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Pictures for tiles, decoded off the main thread: box art at the size it is drawn (inSampleSize, never the full
 * file), app icons through Apps.Entry.icon, task thumbnails through Switcher.Task.thumbnail. One worker thread at low
 * priority, so decoding never competes with a game for the big cores. Decoded box art is kept in a cache bounded in
 * bytes; icons and thumbnails are cached where they come from (Apps) or by the tile holding them.
 */
final class Art {
    /** box art cache: 24 MB, about 120 shelf covers at 192x256 or 40 big cards */
    private static final LruCache<String, Bitmap> covers = new LruCache<String, Bitmap>(24 << 20) {
        @Override protected int sizeOf(String k, Bitmap b) { return b.getAllocationByteCount(); }
    };
    private static final ExecutorService worker = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(() -> { android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND); r.run(); }, "hypnos-art");
        t.setDaemon(true);
        return t;
    });

    interface Done { void done(); }
    /** whether the tile still wants its cover when it is ready (main thread) */
    interface Want { boolean want(Tile t); }

    private static final class Waiting {
        final Tile tile;
        final Want want;
        final Done done;
        Waiting(Tile tile, Want want, Done done) { this.tile = tile; this.want = want; this.done = done; }
    }

    /**
     * the covers on their way (main thread only): the tiles waiting for each. A card asked for again before its cover
     * is ready (each focus move reports the cards near the view) waits on the same decode instead of queueing another,
     * and a new tile for the same game (the library read again meanwhile) is given it too.
     */
    private static final HashMap<String, ArrayList<Waiting>> pending = new HashMap<>();

    /**
     * the tile's box art from a file, decoded to about w x h; done() on the main thread once it is set. want is asked
     * then, on the main thread: a tile that let go of its picture meanwhile (far from the view) isn't given it, so the
     * bound on the covers held stays a bound however fast the shelves are scrolled.
     */
    static void cover(Tile tile, File f, int w, int h, Want want, Done done) {
        if (f == null) return;
        String key = f.getPath() + "@" + w;
        Bitmap hit = covers.get(key);
        if (hit != null) { tile.image = hit; tile.average = average(hit); return; }
        ArrayList<Waiting> q = pending.get(key);
        if (q != null) {
            for (Waiting x : q) if (x.tile == tile) return;
            q.add(new Waiting(tile, want, done));
            return;
        }
        q = new ArrayList<>();
        q.add(new Waiting(tile, want, done));
        pending.put(key, q);
        worker.execute(() -> {
            Bitmap b = null;
            try {
                BitmapFactory.Options o = new BitmapFactory.Options();
                o.inJustDecodeBounds = true;
                BitmapFactory.decodeFile(f.getPath(), o);
                int s = 1;
                while (o.outWidth / (s * 2) >= w && o.outHeight / (s * 2) >= h) s *= 2;
                o = new BitmapFactory.Options();
                o.inSampleSize = s;
                o.inPreferredConfig = Bitmap.Config.ARGB_8888;
                b = BitmapFactory.decodeFile(f.getPath(), o);
            } catch (RuntimeException | OutOfMemoryError e) { b = null; }
            if (b != null) covers.put(key, b);
            final Bitmap fb = b;
            final int avg = b == null ? 0 : average(b);
            // (the waiting list goes either way: a file that didn't decode can be asked for again later)
            Core.ui.post(() -> {
                ArrayList<Waiting> ws = pending.remove(key);
                if (fb == null || ws == null) return;
                for (Waiting x : ws) {
                    if (!x.want.want(x.tile)) continue;
                    x.tile.image = fb;
                    x.tile.average = avg;
                    x.done.done();
                }
            });
        });
    }

    interface Got { void got(Bitmap b); }

    /**
     * The game's screenshot for the hero's backdrop, on the worker: found (Library.snap), then decoded in RGB_565 and
     * sampled down until it is at most maxW x maxH, so one is never more than maxW * maxH * 2 bytes. got() on the
     * main thread with it, or with null when the game has none. Not cached: the view keeps the one it shows.
     */
    static void backdrop(Library.Game g, int maxW, int maxH, Got got) {
        worker.execute(() -> {
            Bitmap b = null;
            try {
                File f = Library.snap(g);
                if (f != null && maxW > 0 && maxH > 0) {
                    BitmapFactory.Options o = new BitmapFactory.Options();
                    o.inJustDecodeBounds = true;
                    BitmapFactory.decodeFile(f.getPath(), o);
                    int s = 1;
                    while (o.outWidth / s > maxW || o.outHeight / s > maxH) s *= 2;
                    o = new BitmapFactory.Options();
                    o.inSampleSize = s;
                    o.inPreferredConfig = Bitmap.Config.RGB_565;
                    b = BitmapFactory.decodeFile(f.getPath(), o);
                }
            } catch (RuntimeException | OutOfMemoryError e) { b = null; }	// (the card going away: no backdrop)
            final Bitmap fb = b;
            Core.ui.post(() -> got.got(fb));
        });
    }

    /** any picture made off the main thread (an icon, a thumbnail) */
    interface Make { Bitmap make(); }

    /**
     * make() on the worker, its picture on the tile. Whatever make() throws, out of memory included (a snapshot copied
     * and scaled, an icon drawn), costs the tile its picture, never the process: an error left to the worker thread
     * would reach Android's default handler, which ends the launcher.
     */
    static void later(Tile tile, Make make, Done done) {
        worker.execute(() -> {
            Bitmap b;
            try { b = make.make(); } catch (RuntimeException | OutOfMemoryError e) { b = null; }
            if (b == null) return;
            final Bitmap fb = b;
            int avg = average(b);
            Core.ui.post(() -> { tile.image = fb; tile.average = avg; done.done(); });
        });
    }

    /**
     * An app's icon on its tile: at once when Apps has it at that size (a list made again, after a game or a package
     * change, shows its icons in its first frame instead of their stand-ins), else made on the worker.
     */
    static void icon(Tile tile, Apps.Entry e, int sizePx, Done done) {
        Bitmap hit = e.cachedIcon(sizePx);
        if (hit != null) { tile.image = hit; tile.average = average(hit); return; }
        later(tile, () -> e.icon(sizePx), done);
    }

    /** the picture's average color from a 4x4 grid of samples (the stick lights' colour in mode "screen") */
    static int average(Bitmap b) {
        if (b.getConfig() == Bitmap.Config.HARDWARE) return 0;
        long r = 0, g = 0, bl = 0;
        int n = 0, w = b.getWidth(), h = b.getHeight();
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            int c = b.getPixel((2 * x + 1) * w / 8, (2 * y + 1) * h / 8);
            r += (c >> 16) & 0xff; g += (c >> 8) & 0xff; bl += c & 0xff; n++;
        }
        return 0xff000000 | (int) (r / n) << 16 | (int) (g / n) << 8 | (int) (bl / n);
    }

    private Art() { }
}
