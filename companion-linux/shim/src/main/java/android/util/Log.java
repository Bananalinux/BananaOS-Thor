package android.util;

import java.io.PrintWriter;
import java.io.StringWriter;

/** android.util.Log to stderr (logcat's format), at -Ddsf.log=V|D|I|W|E (default I; tests: W). */
public final class Log {
    public static final int VERBOSE = 2, DEBUG = 3, INFO = 4, WARN = 5, ERROR = 6, ASSERT = 7;
    private static final int MIN;
    static {
        String l = System.getProperty("dsf.log", "I");
        MIN = switch (l.isEmpty() ? 'I' : Character.toUpperCase(l.charAt(0))) { case 'V' -> 2; case 'D' -> 3; case 'W' -> 5; case 'E' -> 6; case 'S' -> 8; default -> 4; };
    }
    private Log() {}

    public static boolean isLoggable(String tag, int level) { return level >= MIN; }
    public static int println(int priority, String tag, String msg) {
        if (priority < MIN) return 0;
        String p = "VVVDIWEA".substring(priority, priority + 1);
        String line = p + "/" + tag + ": " + msg;
        System.err.println(line);
        return line.length();
    }
    public static String getStackTraceString(Throwable tr) {
        if (tr == null) return "";
        StringWriter sw = new StringWriter();
        tr.printStackTrace(new PrintWriter(sw));
        return sw.toString();
    }
    private static String with(String msg, Throwable tr) { return tr == null ? msg : msg + '\n' + getStackTraceString(tr); }
    public static int v(String tag, String msg) { return println(VERBOSE, tag, msg); }
    public static int v(String tag, String msg, Throwable tr) { return println(VERBOSE, tag, with(msg, tr)); }
    public static int d(String tag, String msg) { return println(DEBUG, tag, msg); }
    public static int d(String tag, String msg, Throwable tr) { return println(DEBUG, tag, with(msg, tr)); }
    public static int i(String tag, String msg) { return println(INFO, tag, msg); }
    public static int i(String tag, String msg, Throwable tr) { return println(INFO, tag, with(msg, tr)); }
    public static int w(String tag, String msg) { return println(WARN, tag, msg); }
    public static int w(String tag, String msg, Throwable tr) { return println(WARN, tag, with(msg, tr)); }
    public static int w(String tag, Throwable tr) { return println(WARN, tag, getStackTraceString(tr)); }
    public static int e(String tag, String msg) { return println(ERROR, tag, msg); }
    public static int e(String tag, String msg, Throwable tr) { return println(ERROR, tag, with(msg, tr)); }
    public static int wtf(String tag, String msg) { return println(ASSERT, tag, msg); }
    public static int wtf(String tag, String msg, Throwable tr) { return println(ASSERT, tag, with(msg, tr)); }
}
