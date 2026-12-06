package org.bananaos.thormenu;

import android.app.TaskInfo;
import android.content.ContentResolver;
import android.content.Context;
import android.hardware.input.InputManager;
import android.hardware.usb.UsbManager;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;

import java.lang.reflect.Method;

/**
 * The few framework calls ThorMenu needs that the public SDK doesn't have, each read in frameworks/base lineage-24.0
 * (paths below). ThorMenu is signed with the platform key, so the hidden-API checks don't apply to it, and each call
 * needs a signature permission the platform key grants (AndroidManifest.xml). In the ROM's build (Soong,
 * platform_apis: true) most could be direct calls; they go through reflection here only where the class is in the
 * public android.jar without the method, so the same source also compiles against the SDK (tests/build.sh). Every one
 * fails soft: false or -1, logged, and the menu shows the row as unavailable.
 */
final class Sys {
    private static final String TAG = "ThorMenu";

    /** TaskInfo.displayId (hidden field; core/java/android/app/TaskInfo.java) or -1 */
    static int taskDisplay(TaskInfo t) {
        try {
            return TaskInfo.class.getField("displayId").getInt(t);
        } catch (Throwable e) {
            return -1;
        }
    }

    /** TaskInfo.topActivityType == ACTIVITY_TYPE_HOME (2) (hidden; WindowConfiguration.ACTIVITY_TYPE_HOME) */
    static boolean taskIsHome(TaskInfo t) {
        try {
            return TaskInfo.class.getField("topActivityType").getInt(t) == 2;
        } catch (Throwable e) {
            return false;
        }
    }

    /**
     * The controller tied to one display, or free (uniqueId null): InputManager.addUniqueIdAssociationByDescriptor /
     * removeUniqueIdAssociationByDescriptor (core/java/android/hardware/input/InputManager.java, @TestApi,
     * ASSOCIATE_INPUT_DEVICE_TO_DISPLAY), exactly as AynParts' DisplayUtils does (hardware/ayn).
     */
    static boolean associateInput(Context c, String descriptor, String displayUniqueId) {
        try {
            InputManager im = c.getSystemService(InputManager.class);
            if (displayUniqueId == null) {
                InputManager.class.getMethod("removeUniqueIdAssociationByDescriptor", String.class).invoke(im, descriptor);
            } else {
                InputManager.class.getMethod("addUniqueIdAssociationByDescriptor", String.class, String.class)
                    .invoke(im, descriptor, displayUniqueId);
            }
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "input association", e);
            return false;
        }
    }

    private static Object windowManager() throws Exception {
        return Class.forName("android.view.WindowManagerGlobal").getMethod("getWindowManagerService").invoke(null);
    }

    /**
     * Force landscape on a display: IWindowManager.setIgnoreOrientationRequest(displayId, true) and
     * freezeDisplayRotation(displayId, rotation, caller) (core/java/android/view/IWindowManager.aidl; SET_ORIENTATION),
     * or both undone. rotation is Surface.ROTATION_* of the display's landscape.
     */
    static boolean forceLandscape(int displayId, boolean on, int rotation) {
        try {
            Object wm = windowManager();
            Class<?> c = Class.forName("android.view.IWindowManager");
            c.getMethod("setIgnoreOrientationRequest", int.class, boolean.class).invoke(wm, displayId, on);
            if (on) c.getMethod("freezeDisplayRotation", int.class, int.class, String.class).invoke(wm, displayId, rotation, "ThorMenu");
            else c.getMethod("thawDisplayRotation", int.class, String.class).invoke(wm, displayId, "ThorMenu");
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "force landscape", e);
            return false;
        }
    }

    // UsbManager's functions (core/java/android/hardware/usb/UsbManager.java: FUNCTION_NONE 0, FUNCTION_MTP 1 << 2)
    static final long USB_NONE = 0, USB_MTP = 1L << 2;

    /** UsbManager.getCurrentFunctions() (@SystemApi, MANAGE_USB), or -1 */
    static long usbFunctions(Context c) {
        try {
            UsbManager u = c.getSystemService(UsbManager.class);
            return (Long) UsbManager.class.getMethod("getCurrentFunctions").invoke(u);
        } catch (Throwable e) {
            return -1;
        }
    }

    static boolean setUsbFunctions(Context c, long f) {
        try {
            UsbManager u = c.getSystemService(UsbManager.class);
            UsbManager.class.getMethod("setCurrentFunctions", long.class).invoke(u, f);
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "usb", e);
            return false;
        }
    }

    // LineageSettings.System through its provider's call() methods, without linking the Lineage SDK: the same
    // calls LineageSettings.NameValueCache makes (lineage-sdk sdk/src/java/lineageos/providers/LineageSettings.java:
    // authority "lineagesettings", "GET_system" / "PUT_system", the value under Settings.NameValueTable.VALUE)
    private static final Uri LINEAGE_SYSTEM = Uri.parse("content://lineagesettings/system");

    static String lineageGet(ContentResolver cr, String name) {
        try {
            Bundle b = cr.call(LINEAGE_SYSTEM, "GET_system", name, null);
            return b == null ? null : b.getString("value");
        } catch (Throwable e) {
            return null;
        }
    }

    static boolean lineagePut(ContentResolver cr, String name, String value) {
        try {
            Bundle arg = new Bundle();
            arg.putString("value", value);
            cr.call(LINEAGE_SYSTEM, "PUT_system", name, arg);
            return true;
        } catch (Throwable e) {
            Log.w(TAG, "lineage setting " + name, e);
            return false;
        }
    }

    /**
     * An external display (USB-C DisplayPort, HDMI): Display.getType() == TYPE_EXTERNAL (2), a hidden getter. Without
     * it: a public display that is neither private nor the default one and can show presentations.
     */
    static boolean isExternal(android.view.Display d) {
        try {
            return (Integer) android.view.Display.class.getMethod("getType").invoke(d) == 2;
        } catch (Throwable e) {
            int f = d.getFlags();
            return d.getDisplayId() != android.view.Display.DEFAULT_DISPLAY
                && (f & android.view.Display.FLAG_PRIVATE) == 0 && (f & android.view.Display.FLAG_PRESENTATION) != 0;
        }
    }

    /** a method by name, or null (for capability checks) */
    static Method method(Class<?> c, String name, Class<?>... args) {
        try { return c.getMethod(name, args); } catch (Throwable e) { return null; }
    }

    private Sys() { }
}
