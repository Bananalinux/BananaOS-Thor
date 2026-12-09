// Compile-only stand-in (tests/build.sh; never packaged): frameworks/base lineage-24.0
// core/java/android/app/IActivityTaskManager.aidl (hidden); startActivityFromRecents needs START_TASKS_FROM_RECENTS
// (ActivityTaskManagerService.startActivityFromRecents)
package android.app;

public interface IActivityTaskManager {
    int startActivityFromRecents(int taskId, android.os.Bundle options) throws android.os.RemoteException;
}
