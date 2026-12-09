package org.hypnos.thormenu;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.hardware.display.VirtualDisplayConfig;
import android.media.MediaRecorder;
import android.net.Uri;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.os.UserManager;
import android.provider.MediaStore;
import android.util.Log;
import android.view.Display;
import android.view.Surface;

import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * Screen recording from the menu (Mode tab), without a consent prompt and without MediaProjection: ThorMenu is
 * platform-signed, so it holds CAPTURE_VIDEO_OUTPUT (protectionLevel signature, frameworks/base core/res/
 * AndroidManifest.xml), with which DisplayManagerService lets it create an auto-mirroring virtual display
 * (createVirtualDisplayInternal: "Requires ADD_MIRROR_DISPLAY, CAPTURE_VIDEO_OUTPUT or ... MediaProjection"). The
 * mirror's surface is a MediaRecorder's: H.264 in MP4, saved to Movies/ThorMenu through MediaStore (no storage
 * permission needed for the app's own files).
 *
 * The game's screen is the one recorded (VirtualDisplayConfig.Builder.setDisplayIdToMirror, a hidden setter; without
 * it the default display). Video only: game audio needs AudioPlaybackCapture, which needs a MediaProjection, and a
 * muxer; not done (thormenu.md). Windows marked FLAG_SECURE come out black, as in any capture. Since no system
 * privacy chip shows for this path, ThorMenu posts its own ongoing notification with a Stop button while recording.
 */
final class Recorder {
    private static final String TAG = Menu.TAG;
    static final String ACTION_STOP = "org.hypnos.thormenu.action.STOP_RECORDING";
    private static final String CHANNEL = "recording";
    private static final int NOTIFICATION = 1;

    private final Context c;
    private MediaRecorder rec;
    private VirtualDisplay vd;
    private ParcelFileDescriptor pfd;
    private Uri uri;
    private volatile long startedAt = -1;

    Recorder(Context c) { this.c = c; }

    boolean recording() { return startedAt >= 0; }

    /** seconds recorded so far, or -1 */
    long seconds() { long t = startedAt; return t < 0 ? -1 : (SystemClock.elapsedRealtime() - t) / 1000; }

    /** (worker) start recording a display */
    boolean start(Display src) {
        if (recording() || src == null) return false;
        if (!c.getSystemService(UserManager.class).isUserUnlocked()) return false; // (MediaStore needs the user's storage)
        Display.Mode m = src.getMode();
        int w = m.getPhysicalWidth(), h = m.getPhysicalHeight();
        int rot = src.getRotation();
        if (rot == Surface.ROTATION_90 || rot == Surface.ROTATION_270) { int t = w; w = h; h = t; }
        int[] size = Options.recordSize(w, h, 1920);
        w = size[0]; h = size[1];
        ContentResolver cr = c.getContentResolver();
        try {
            ContentValues v = new ContentValues();
            v.put(MediaStore.MediaColumns.DISPLAY_NAME, "ThorMenu_" + new SimpleDateFormat("yyyyMMdd_HHmmss", Locale.ROOT).format(new Date()) + ".mp4");
            v.put(MediaStore.MediaColumns.MIME_TYPE, "video/mp4");
            v.put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_MOVIES + "/ThorMenu");
            v.put(MediaStore.MediaColumns.IS_PENDING, 1);
            uri = cr.insert(MediaStore.Video.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY), v);
            if (uri == null) return false;
            pfd = cr.openFileDescriptor(uri, "w");
            rec = new MediaRecorder(c);
            rec.setVideoSource(MediaRecorder.VideoSource.SURFACE);
            rec.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
            rec.setVideoEncoder(MediaRecorder.VideoEncoder.H264);
            rec.setVideoSize(w, h);
            rec.setVideoFrameRate(60);
            rec.setVideoEncodingBitRate(Options.recordBitrate(w, h));
            rec.setOutputFile(pfd.getFileDescriptor());
            // the recorder giving up by itself (the encoder failing, the storage full): stopped and its file closed, as
            // the Stop button would, so the menu and the notification don't go on saying "recording". (These come on
            // the worker, whose looper made the recorder; the menu's row follows recording() at its next tick.)
            rec.setOnErrorListener((r, what, extra) -> { Log.w(TAG, "record: error " + what + "/" + extra); later(); });
            rec.setOnInfoListener((r, what, extra) -> {
                if (what == MediaRecorder.MEDIA_RECORDER_INFO_MAX_FILESIZE_REACHED
                        || what == MediaRecorder.MEDIA_RECORDER_INFO_MAX_DURATION_REACHED) { Log.i(TAG, "record: limit " + what); later(); }
            });
            rec.prepare();
            VirtualDisplayConfig.Builder b = new VirtualDisplayConfig.Builder("ThorMenu recording", w, h,
                    c.getResources().getConfiguration().densityDpi)
                .setSurface(rec.getSurface())
                .setFlags(DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR);
            try {
                VirtualDisplayConfig.Builder.class.getMethod("setDisplayIdToMirror", int.class).invoke(b, src.getDisplayId());
            } catch (Throwable e) {
                Log.w(TAG, "record: setDisplayIdToMirror (the default display is mirrored)", e);
            }
            vd = c.getSystemService(DisplayManager.class).createVirtualDisplay(b.build(), null, null);
            rec.start();
            startedAt = SystemClock.elapsedRealtime();
            notifyRecording(true);
            Log.i(TAG, "recording display " + src.getDisplayId() + " at " + w + "x" + h + " to " + uri);
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "record: start", e);
            cleanUp(false);
            return false;
        }
    }

    /** stop on the worker's next turn, outside the recorder's own callback */
    private void later() { new android.os.Handler(android.os.Looper.myLooper()).post(this::stop); }

    /** (worker) stop and keep the file; false: nothing was recorded */
    boolean stop() {
        if (!recording()) return false;
        startedAt = -1;
        boolean ok = true;
        try { rec.stop(); } catch (RuntimeException e) { Log.w(TAG, "record: stop (no frames?)", e); ok = false; }
        cleanUp(ok);
        notifyRecording(false);
        return ok;
    }

    private void cleanUp(boolean keep) {
        if (vd != null) { vd.release(); vd = null; }
        if (rec != null) { rec.release(); rec = null; }
        if (pfd != null) { try { pfd.close(); } catch (Exception e) { Log.w(TAG, "record", e); } pfd = null; }
        if (uri != null) {
            ContentResolver cr = c.getContentResolver();
            try {
                if (keep) {
                    ContentValues v = new ContentValues();
                    v.put(MediaStore.MediaColumns.IS_PENDING, 0);
                    cr.update(uri, v, null, null);
                } else {
                    cr.delete(uri, null, null);
                }
            } catch (RuntimeException e) { Log.w(TAG, "record: file", e); }
            uri = null;
        }
        startedAt = -1;
    }

    /** the ongoing "Recording the screen" notification with Stop (POST_NOTIFICATIONS granted by default-permissions) */
    private void notifyRecording(boolean on) {
        NotificationManager nm = c.getSystemService(NotificationManager.class);
        if (!on) { nm.cancel(NOTIFICATION); return; }
        nm.createNotificationChannel(new NotificationChannel(CHANNEL, "Screen recording", NotificationManager.IMPORTANCE_LOW));
        PendingIntent stop = PendingIntent.getBroadcast(c, 0, new Intent(ACTION_STOP).setPackage(c.getPackageName()),
            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        Notification n = new Notification.Builder(c, CHANNEL)
            .setSmallIcon(android.R.drawable.presence_video_online)
            .setContentTitle("Recording the screen")
            .setContentText("ThorMenu: saved to Movies/ThorMenu when stopped")
            .setOngoing(true)
            .setUsesChronometer(true)
            .setWhen(System.currentTimeMillis())
            .addAction(new Notification.Action.Builder(null, "Stop", stop).build())
            .build();
        nm.notify(NOTIFICATION, n);
    }
}
