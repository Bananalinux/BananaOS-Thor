package org.hypnos.thormenu;

import android.net.LocalSocket;
import android.net.LocalSocketAddress;
import android.util.Log;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/**
 * hypnos-hwd's client (android/system/hwd/PROTOCOL.md): one line out, one line back. Requests are made on ThorMenu's
 * worker thread, never the UI thread (a request is a socket round trip: well under a millisecond on the device, but
 * the daemon may be writing thermal trips). Events (the Thor key's edges) come on a thread of their own, subscribed.
 *
 * The commands ThorMenu sends, all from PROTOCOL.md except the two marked:
 *   CAPS, STATS, PERF, PERF SET, GPUBOOST, FAN, FAN MODE, LEDS, LEDS MODE, LEDS LEVEL, SUBSCRIBE
 *   PROFILE FOREGROUND, PROFILE ACTIVE, PROFILE SET (agent 9's per-game profiles, android/gaming/profiles)
 *   PAD, PAD LAYOUT, PAD IGNORE, PAD TRIGGERS   (agent 5's addition: the moorechip joystick's nodes, kept by hwd)
 *   BYPASS, BYPASS on|off                       (agent 5's addition where the Thor has a charge-bypass node)
 * Their exact shape as ThorMenu expects it is in docs/gaming-lineage/thormenu.md; a command the daemon doesn't know
 * answers "ERR unknown", which ThorMenu shows as an unavailable row, never a crash.
 */
final class Hwd {
    static final String SOCKET = "/dev/socket/hypnos-hwd";
    private static final String TAG = "ThorMenu";

    /** one request on a connection of its own: the payload after "OK" ("" for a bare OK), or null (ERR, no daemon) */
    static String request(String line) {
        try (LocalSocket s = new LocalSocket()) {
            s.connect(new LocalSocketAddress(SOCKET, LocalSocketAddress.Namespace.FILESYSTEM));
            s.setSoTimeout(1500);
            OutputStream out = s.getOutputStream();
            out.write((line + "\n").getBytes(StandardCharsets.UTF_8));
            out.flush();
            String r = new BufferedReader(new InputStreamReader(s.getInputStream(), StandardCharsets.UTF_8)).readLine();
            if (r == null || !r.startsWith("OK")) {
                if (r != null) Log.i(TAG, "hwd: " + line + " -> " + r);
                return null;
            }
            return r.length() > 3 ? r.substring(3) : "";
        } catch (Exception e) {
            return null;
        }
    }

    static boolean ok(String line) { return request(line) != null; }

    /**
     * a thread that stays subscribed and gives each event line to the sink (on that thread); connected runs at each
     * (re)connection, lost when that connection ends; a connection that ended is opened again at once, and without
     * the daemon it tries again every 10 s
     */
    static void subscribe(java.util.function.Consumer<String> sink, Runnable connected, Runnable lost) {
        Thread t = new Thread(() -> {
            boolean said = false;
            for (;;) {
                boolean up = false;
                long since = 0;
                try (LocalSocket s = new LocalSocket()) {
                    s.connect(new LocalSocketAddress(SOCKET, LocalSocketAddress.Namespace.FILESYSTEM));
                    OutputStream out = s.getOutputStream();
                    out.write("SUBSCRIBE\n".getBytes(StandardCharsets.UTF_8));
                    out.flush();
                    BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream(), StandardCharsets.UTF_8));
                    Log.i(TAG, "hwd: subscribed");
                    up = true;
                    since = android.os.SystemClock.elapsedRealtime();
                    connected.run();
                    said = false;
                    try {
                        for (String l; (l = in.readLine()) != null;) if (l.startsWith("EVENT ")) sink.accept(l);
                    } finally {
                        lost.run();
                    }
                } catch (Exception e) {
                    if (!said) { Log.i(TAG, "hwd: " + e.getMessage() + " (trying again every 10 s)"); said = true; }
                }
                // (a connection that was up and ended: the daemon restarted, so again at once; connected then
                // re-sends PROFILE FOREGROUND. Never up, or closed as it opened: every 10 s. Options.hwdRetryMs)
                final long wait = Options.hwdRetryMs(up, up ? android.os.SystemClock.elapsedRealtime() - since : 0);
                try { Thread.sleep(wait); } catch (InterruptedException e) { return; }
            }
        }, "thormenu-hwd");
        t.setDaemon(true);
        t.start();
    }

    private Hwd() { }
}
