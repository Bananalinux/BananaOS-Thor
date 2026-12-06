// Compile-only stand-in (tests/build.sh; never packaged): frameworks/base lineage-24.0
// core/java/android/app/TaskStackListener.java (hidden; the real one extends ITaskStackListener.Stub)
package android.app;

import android.os.RemoteException;

public abstract class TaskStackListener {
    public TaskStackListener() { }
    public void onTaskStackChanged() throws RemoteException { }
    public void onTaskMovedToFront(ActivityManager.RunningTaskInfo taskInfo) throws RemoteException { }
    public void onTaskRemoved(int taskId) throws RemoteException { }
}
