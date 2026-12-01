package android.net;

/** Per-app traffic: not counted on Linux (UNSUPPORTED, as on a device that doesn't count it). */
public class TrafficStats {
    public static final int UNSUPPORTED = -1;
    public TrafficStats() {}
    public static long getUidRxBytes(int uid) { return UNSUPPORTED; }
    public static long getUidTxBytes(int uid) { return UNSUPPORTED; }
    public static void setThreadStatsTag(int tag) {}
    public static void clearThreadStatsTag() {}
}
