package org.bananaos.thormenu;

import android.app.Application;
import android.os.Process;
import android.os.UserHandle;
import android.util.Log;

/**
 * ThorMenu's process: persistent (android:persistent, a privileged app on /system_ext), started by the system at
 * boot and restarted by it if it dies, so the Thor key always finds it warm: opening the menu never waits for a
 * process to start. It holds the one Menu.
 */
public final class App extends Application {
    private static Menu menu;

    static Menu menu() { return menu; }

    @Override
    public void onCreate() {
        super.onCreate();
        // (only the system user's instance: a second user's copy of a persistent app would fight over the key)
        if (!Process.myUserHandle().equals(UserHandle.getUserHandleForUid(Process.SYSTEM_UID))) {
            Log.i(Menu.TAG, "not the system user: idle");
            menu = new Menu(this);
            return;
        }
        menu = new Menu(this);
        menu.start();
    }
}
