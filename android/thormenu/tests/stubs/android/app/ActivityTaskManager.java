// Compile-only stand-in (tests/build.sh; never packaged): frameworks/base lineage-24.0
// core/java/android/app/ActivityTaskManager.java (hidden class; removeTask and registerTaskStackListener need
// MANAGE_ACTIVITY_TASKS: ActivityTaskManagerService.enforceTaskPermission)
package android.app;

public class ActivityTaskManager {
    public static ActivityTaskManager getInstance() { throw new RuntimeException("stub"); }
    public static IActivityTaskManager getService() { throw new RuntimeException("stub"); }
    public boolean removeTask(int taskId) { throw new RuntimeException("stub"); }
    public void registerTaskStackListener(TaskStackListener listener) { throw new RuntimeException("stub"); }
    public void unregisterTaskStackListener(TaskStackListener listener) { throw new RuntimeException("stub"); }
}
