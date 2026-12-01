package org.robolectric.shadows;

import java.io.PrintStream;

/** ShadowLog.stream: android.util.Log goes to stderr at -Ddsf.log; a test asking for a stream gets everything there too. */
public class ShadowLog {
    public static PrintStream stream;
}
