package android.shim;

import android.view.ViewRootImpl;

/** Where windows go: the Linux host shows them (host/); headless (tests) they only exist. */
public class WindowHost {
    private static volatile WindowHost instance = new WindowHost();
    public static WindowHost get() { return instance; }
    public static void set(WindowHost h) { instance = h == null ? new WindowHost() : h; }

    public void windowAdded(PhoneWindow window, ViewRootImpl root) {}
    public void windowRemoved(PhoneWindow window, ViewRootImpl root) {}
}
