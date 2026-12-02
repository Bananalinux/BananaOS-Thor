package android.app;

import java.util.ArrayList;
import java.util.List;

/** Memory and process state from Linux (/proc): what the companion's memory watch reads. */
public class ActivityManager {
    public static final int PROCESS_STATE_TOP = 2;
    public static final int MOVE_TASK_WITH_HOME = 1, MOVE_TASK_NO_USER_ACTION = 2;

    public static class MemoryInfo implements android.os.Parcelable {
        public long availMem, totalMem, threshold;
        public boolean lowMemory;
        public MemoryInfo() {}
    }

    public static class RunningAppProcessInfo implements android.os.Parcelable {
        public static final int IMPORTANCE_FOREGROUND = 100, IMPORTANCE_FOREGROUND_SERVICE = 125, IMPORTANCE_VISIBLE = 200, IMPORTANCE_PERCEPTIBLE = 230,
            IMPORTANCE_SERVICE = 300, IMPORTANCE_CACHED = 400, IMPORTANCE_GONE = 1000;
        public String processName;
        public int pid, uid, importance = IMPORTANCE_FOREGROUND, lastTrimLevel, importanceReasonCode;
        public String[] pkgList;
        public RunningAppProcessInfo() {}
        public RunningAppProcessInfo(String processName, int pid, String[] pkgList) { this.processName = processName; this.pid = pid; this.pkgList = pkgList; }
    }

    public static class RecentTaskInfo extends TaskInfo implements android.os.Parcelable {
        public RecentTaskInfo() {}
    }

    public static class AppTask {
        private final RecentTaskInfo info = new RecentTaskInfo();
        public AppTask() {}
        public RecentTaskInfo getTaskInfo() { return info; }
        public void finishAndRemoveTask() {}
        public void moveToFront() {}
        public void setExcludeFromRecents(boolean exclude) {}
    }

    private List<RunningAppProcessInfo> processes;

    public ActivityManager() {}

    private static long meminfo(String key) {
        try {
            for (String l : java.nio.file.Files.readAllLines(java.nio.file.Path.of("/proc/meminfo"))) {
                if (l.startsWith(key + ":")) return Long.parseLong(l.replaceAll("[^0-9]", "")) * 1024L;
            }
        } catch (Exception ignored) { }
        return 0;
    }

    public void getMemoryInfo(MemoryInfo out) {
        out.totalMem = meminfo("MemTotal");
        out.availMem = meminfo("MemAvailable");
        out.threshold = out.totalMem / 16;
        out.lowMemory = out.availMem > 0 && out.availMem < out.threshold;
    }
    public static void getMyMemoryState(RunningAppProcessInfo out) { out.importance = RunningAppProcessInfo.IMPORTANCE_FOREGROUND; out.pid = android.os.Process.myPid(); }
    public List<RunningAppProcessInfo> getRunningAppProcesses() {
        if (processes != null) return processes;
        RunningAppProcessInfo me = new RunningAppProcessInfo(android.shim.AppContext.PACKAGE, android.os.Process.myPid(), new String[]{android.shim.AppContext.PACKAGE});
        List<RunningAppProcessInfo> l = new ArrayList<>(); l.add(me); return l;
    }
    /** test hook (ShadowActivityManager.setProcesses) */
    public void setProcesses(List<RunningAppProcessInfo> p) { processes = p; }
    public List<AppTask> getAppTasks() { List<AppTask> l = new ArrayList<>(); l.add(new AppTask()); return l; }
    public List<ApplicationExitInfo> getHistoricalProcessExitReasons(String packageName, int pid, int maxNum) { return new ArrayList<>(); }
    public void setProcessStateSummary(byte[] state) {}
    public void moveTaskToFront(int taskId, int flags) {}
    public boolean isLowRamDevice() { return false; }
    public int getMemoryClass() { return 512; }
    public int getLargeMemoryClass() { return 512; }
    public static boolean isUserAMonkey() { return false; }
    public static boolean isRunningInTestHarness() { return false; }
}
