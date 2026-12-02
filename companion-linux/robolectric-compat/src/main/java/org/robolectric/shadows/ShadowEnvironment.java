package org.robolectric.shadows;

import java.io.File;

public class ShadowEnvironment {
    public static void setExternalStorageState(String state) { System.setProperty("dsf.external.state", state); }
    public static File addExternalDir(String path) { System.setProperty("dsf.external", path); File f = new File(path); f.mkdirs(); return f; }
}
