package org.robolectric.shadows;

import android.app.ActivityManager;

import java.util.List;

public class ShadowActivityManager {
    private final ActivityManager am;
    public ShadowActivityManager(ActivityManager am) { this.am = am; }
    public void setProcesses(List<ActivityManager.RunningAppProcessInfo> processes) { am.setProcesses(processes); }
}
