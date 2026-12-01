package android.content;

import android.net.Uri;
import android.os.Bundle;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.Set;

/** android.content.Intent: the data only (the Linux host decides what starting one means: see android.shim.Launcher). */
public class Intent implements Cloneable, android.os.Parcelable {
    public static final String ACTION_MAIN = "android.intent.action.MAIN";
    public static final String ACTION_VIEW = "android.intent.action.VIEW";
    public static final String ACTION_SEND = "android.intent.action.SEND";
    public static final String ACTION_OPEN_DOCUMENT = "android.intent.action.OPEN_DOCUMENT";
    public static final String ACTION_OPEN_DOCUMENT_TREE = "android.intent.action.OPEN_DOCUMENT_TREE";
    public static final String ACTION_GET_CONTENT = "android.intent.action.GET_CONTENT";
    public static final String ACTION_SCREEN_ON = "android.intent.action.SCREEN_ON";
    public static final String ACTION_SCREEN_OFF = "android.intent.action.SCREEN_OFF";
    public static final String ACTION_BATTERY_CHANGED = "android.intent.action.BATTERY_CHANGED";
    public static final String ACTION_USER_PRESENT = "android.intent.action.USER_PRESENT";
    public static final String CATEGORY_LAUNCHER = "android.intent.category.LAUNCHER";
    public static final String CATEGORY_HOME = "android.intent.category.HOME";
    public static final String CATEGORY_DEFAULT = "android.intent.category.DEFAULT";
    public static final String CATEGORY_OPENABLE = "android.intent.category.OPENABLE";
    public static final String EXTRA_ALLOW_MULTIPLE = "android.intent.extra.ALLOW_MULTIPLE";
    public static final String EXTRA_MIME_TYPES = "android.intent.extra.MIME_TYPES";
    public static final String EXTRA_TEXT = "android.intent.extra.TEXT";
    public static final String EXTRA_STREAM = "android.intent.extra.STREAM";
    public static final int FLAG_GRANT_READ_URI_PERMISSION = 0x00000001;
    public static final int FLAG_GRANT_WRITE_URI_PERMISSION = 0x00000002;
    public static final int FLAG_GRANT_PERSISTABLE_URI_PERMISSION = 0x00000040;
    public static final int FLAG_ACTIVITY_NO_ANIMATION = 0x00010000;
    public static final int FLAG_ACTIVITY_REORDER_TO_FRONT = 0x00020000;
    public static final int FLAG_ACTIVITY_NO_USER_ACTION = 0x00040000;
    public static final int FLAG_ACTIVITY_CLEAR_TOP = 0x04000000;
    public static final int FLAG_ACTIVITY_MULTIPLE_TASK = 0x08000000;
    public static final int FLAG_ACTIVITY_NEW_TASK = 0x10000000;
    public static final int FLAG_ACTIVITY_SINGLE_TOP = 0x20000000;
    public static final int FLAG_ACTIVITY_CLEAR_TASK = 0x00008000;
    public static final int FLAG_ACTIVITY_LAUNCH_ADJACENT = 0x00001000;

    private String action, type, pkg;
    private Uri data;
    private ComponentName component;
    private int flags;
    private Set<String> categories;
    private Bundle extras;
    private ClipData clip;

    public Intent() {}
    public Intent(String action) { this.action = action; }
    public Intent(String action, Uri uri) { this.action = action; this.data = uri; }
    public Intent(Context packageContext, Class<?> cls) { component = new ComponentName(packageContext.getPackageName(), cls.getName()); }
    public Intent(Intent o) {
        action = o.action; type = o.type; pkg = o.pkg; data = o.data; component = o.component; flags = o.flags;
        categories = o.categories == null ? null : new HashSet<>(o.categories);
        extras = o.extras == null ? null : new Bundle(o.extras);
        clip = o.clip;
    }
    @Override public Object clone() { return new Intent(this); }

    public String getAction() { return action; }
    public Intent setAction(String action) { this.action = action; return this; }
    public Uri getData() { return data; }
    public Intent setData(Uri data) { this.data = data; this.type = null; return this; }
    public String getType() { return type; }
    public Intent setType(String type) { this.type = type; this.data = null; return this; }
    public Intent setDataAndType(Uri data, String type) { this.data = data; this.type = type; return this; }
    public String getPackage() { return pkg; }
    public Intent setPackage(String packageName) { pkg = packageName; return this; }
    public ComponentName getComponent() { return component; }
    public Intent setComponent(ComponentName c) { component = c; return this; }
    public Intent setClassName(String packageName, String className) { component = new ComponentName(packageName, className); return this; }
    public Intent setClass(Context packageContext, Class<?> cls) { component = new ComponentName(packageContext.getPackageName(), cls.getName()); return this; }
    public int getFlags() { return flags; }
    public Intent setFlags(int flags) { this.flags = flags; return this; }
    public Intent addFlags(int flags) { this.flags |= flags; return this; }
    public Intent addCategory(String category) { if (categories == null) categories = new HashSet<>(); categories.add(category); return this; }
    public Set<String> getCategories() { return categories; }
    public boolean hasCategory(String category) { return categories != null && categories.contains(category); }
    public ClipData getClipData() { return clip; }
    public void setClipData(ClipData clip) { this.clip = clip; }

    private Bundle ex() { if (extras == null) extras = new Bundle(); return extras; }
    public Bundle getExtras() { return extras == null ? null : new Bundle(extras); }
    public boolean hasExtra(String name) { return extras != null && extras.containsKey(name); }
    public Intent putExtras(Bundle b) { ex().putAll(b); return this; }
    public Intent replaceExtras(Bundle b) { extras = b == null ? null : new Bundle(b); return this; }
    public void removeExtra(String name) { if (extras != null) extras.remove(name); }
    public Intent putExtra(String name, boolean value) { ex().putBoolean(name, value); return this; }
    public Intent putExtra(String name, int value) { ex().putInt(name, value); return this; }
    public Intent putExtra(String name, long value) { ex().putLong(name, value); return this; }
    public Intent putExtra(String name, float value) { ex().putFloat(name, value); return this; }
    public Intent putExtra(String name, double value) { ex().putDouble(name, value); return this; }
    public Intent putExtra(String name, String value) { ex().putString(name, value); return this; }
    public Intent putExtra(String name, CharSequence value) { ex().putCharSequence(name, value); return this; }
    public Intent putExtra(String name, String[] value) { ex().putStringArray(name, value); return this; }
    public Intent putExtra(String name, int[] value) { ex().putIntArray(name, value); return this; }
    public Intent putExtra(String name, byte[] value) { ex().putByteArray(name, value); return this; }
    public Intent putExtra(String name, Bundle value) { ex().putBundle(name, value); return this; }
    public Intent putExtra(String name, android.os.Parcelable value) { ex().putParcelable(name, value); return this; }
    public Intent putExtra(String name, java.io.Serializable value) { ex().putSerializable(name, value); return this; }
    public Intent putStringArrayListExtra(String name, ArrayList<String> value) { ex().putStringArrayList(name, value); return this; }
    public boolean getBooleanExtra(String name, boolean def) { return extras == null ? def : extras.getBoolean(name, def); }
    public int getIntExtra(String name, int def) { return extras == null ? def : extras.getInt(name, def); }
    public long getLongExtra(String name, long def) { return extras == null ? def : extras.getLong(name, def); }
    public float getFloatExtra(String name, float def) { return extras == null ? def : extras.getFloat(name, def); }
    public String getStringExtra(String name) { if (extras == null) return null; Object o = extras.get(name); return o == null ? null : o.toString(); }
    public String[] getStringArrayExtra(String name) { return extras == null ? null : extras.getStringArray(name); }
    public ArrayList<String> getStringArrayListExtra(String name) { return extras == null ? null : extras.getStringArrayList(name); }
    public CharSequence getCharSequenceExtra(String name) { return extras == null ? null : extras.getCharSequence(name); }
    public byte[] getByteArrayExtra(String name) { return extras == null ? null : extras.getByteArray(name); }
    public Bundle getBundleExtra(String name) { return extras == null ? null : extras.getBundle(name); }
    @SuppressWarnings("unchecked")
    public <T extends android.os.Parcelable> T getParcelableExtra(String name) { return extras == null ? null : (T) extras.getParcelable(name); }

    public static Intent createChooser(Intent target, CharSequence title) { return target; }
    @Override public String toString() { return "Intent { act=" + action + (data != null ? " dat=" + data : "") + (component != null ? " cmp=" + component : "") + (extras != null ? " " + extras : "") + " }"; }
}
