package org.hypnos.launcher;

import android.net.LocalSocket;
import android.net.LocalSocketAddress;
import android.util.Log;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;

/**
 * hypnos-hwd's events for the launcher (android/system/hwd/PROTOCOL.md): the Thor button's presses while a game has
 * the focus (the daemon's "home" is the AYN key under the bottom screen, not the pad's Home key). Only in an image
 * without ThorMenu, which otherwise owns the button (ThorButton, Core.thorMenu). The daemon reads the button's input device itself (without grabbing it), times the hold (3 s) and tells
 * its subscribers:
 *
 *   > SUBSCRIBE
 *   < OK
 *   < EVENT home down
 *   < EVENT home tap          (let go before the hold)
 *   < EVENT home hold         (still held at 3 s)
 *   < EVENT home release      (let go after a hold)
 *
 * Connected again every 10 s while the daemon isn't there (an image without it: the button then works only while the
 * launcher or its quick sheet has the focus, and a game is reached through Android's own HOME key).
 */
final class Hwd {
    static final String SOCKET = "/dev/socket/hypnos-hwd";

    static void listen() {
        Thread t = new Thread(() -> {
            boolean said = false;
            for (;;) {
                try (LocalSocket s = new LocalSocket()) {
                    s.connect(new LocalSocketAddress(SOCKET, LocalSocketAddress.Namespace.FILESYSTEM));
                    OutputStream out = s.getOutputStream();
                    out.write("SUBSCRIBE\n".getBytes());
                    out.flush();
                    BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream()));
                    Log.i(Core.TAG, "hwd: subscribed to the Thor button");
                    try {
                        for (String l; (l = in.readLine()) != null;) {
                            switch (l.trim()) {
                                case "EVENT home down": ThorButton.event(true, ThorButton.FROM_HWD); break;
                                case "EVENT home hold": ThorButton.held(); break;
                                case "EVENT home tap": case "EVENT home release": ThorButton.event(false, ThorButton.FROM_HWD); break;
                            }
                        }
                    } finally {
                        ThorButton.forget();
                    }
                } catch (Exception e) {
                    if (!said) { Log.i(Core.TAG, "hwd: " + e.getMessage() + " (trying again every 10 s)"); said = true; }
                }
                try { Thread.sleep(10000); } catch (InterruptedException e) { return; }
            }
        }, "hypnos-hwd");
        t.setDaemon(true);
        t.start();
    }

    // the stick lights: one thread for every request, and only the newest one waiting (focus moves faster than the
    // daemon may answer: the colours in between are skipped, and no thread is made per move)
    private static final java.util.concurrent.atomic.AtomicReference<String> lightsNext = new java.util.concurrent.atomic.AtomicReference<>();
    private static final java.util.concurrent.ExecutorService lightsThread = java.util.concurrent.Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "hypnos-leds");
        t.setDaemon(true);
        return t;
    });

    /** a request whose newer copy replaces it while it waits (the stick lights' colour), off the main thread */
    static void latest(String line) {
        if (lightsNext.getAndSet(line) != null) return;	// (one is queued already: it sends this line)
        lightsThread.execute(() -> {
            String l = lightsNext.getAndSet(null);
            if (l != null) request(l);
        });
    }

    /** one request on a connection of its own: the daemon's answer after "OK", or null (ERR, or no daemon) */
    static String request(String line) {
        try (LocalSocket s = new LocalSocket()) {
            s.connect(new LocalSocketAddress(SOCKET, LocalSocketAddress.Namespace.FILESYSTEM));
            s.setSoTimeout(1500);
            OutputStream out = s.getOutputStream();
            out.write((line + "\n").getBytes());
            out.flush();
            String r = new BufferedReader(new InputStreamReader(s.getInputStream())).readLine();
            return r != null && r.startsWith("OK") ? r.substring(Math.min(3, r.length())) : null;
        } catch (Exception e) {
            return null;
        }
    }

    private Hwd() { }
}
