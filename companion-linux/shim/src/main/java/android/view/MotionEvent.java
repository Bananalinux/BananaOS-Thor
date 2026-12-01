package android.view;

import android.graphics.Matrix;

import java.util.Arrays;

/** android.view.MotionEvent: pointers (id, x, y, axes), with the local transform views apply while dispatching. */
public final class MotionEvent extends InputEvent {
    public static final int ACTION_MASK = 0xff, ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_CANCEL = 3, ACTION_OUTSIDE = 4,
        ACTION_POINTER_DOWN = 5, ACTION_POINTER_UP = 6, ACTION_HOVER_MOVE = 7, ACTION_SCROLL = 8, ACTION_HOVER_ENTER = 9, ACTION_HOVER_EXIT = 10,
        ACTION_BUTTON_PRESS = 11, ACTION_BUTTON_RELEASE = 12;
    public static final int ACTION_POINTER_INDEX_MASK = 0xff00, ACTION_POINTER_INDEX_SHIFT = 8;
    public static final int FLAG_WINDOW_IS_OBSCURED = 0x1, FLAG_WINDOW_IS_PARTIALLY_OBSCURED = 0x2, FLAG_CANCELED = 0x20;
    public static final int EDGE_TOP = 1, EDGE_BOTTOM = 2, EDGE_LEFT = 4, EDGE_RIGHT = 8;
    public static final int AXIS_X = 0, AXIS_Y = 1, AXIS_PRESSURE = 2, AXIS_SIZE = 3, AXIS_TOUCH_MAJOR = 4, AXIS_TOUCH_MINOR = 5, AXIS_ORIENTATION = 8,
        AXIS_VSCROLL = 9, AXIS_HSCROLL = 10, AXIS_Z = 11, AXIS_RX = 12, AXIS_RY = 13, AXIS_RZ = 14, AXIS_HAT_X = 15, AXIS_HAT_Y = 16,
        AXIS_LTRIGGER = 17, AXIS_RTRIGGER = 18, AXIS_THROTTLE = 19, AXIS_RUDDER = 20, AXIS_WHEEL = 21, AXIS_GAS = 22, AXIS_BRAKE = 23;
    public static final int BUTTON_PRIMARY = 1, BUTTON_SECONDARY = 2, BUTTON_TERTIARY = 4;
    public static final int TOOL_TYPE_UNKNOWN = 0, TOOL_TYPE_FINGER = 1, TOOL_TYPE_STYLUS = 2, TOOL_TYPE_MOUSE = 3;
    public static final int INVALID_POINTER_ID = -1;

    public static final class PointerProperties {
        public int id, toolType = TOOL_TYPE_FINGER;
        public PointerProperties() {}
        public PointerProperties(PointerProperties o) { id = o.id; toolType = o.toolType; }
        public void clear() { id = INVALID_POINTER_ID; toolType = TOOL_TYPE_UNKNOWN; }
        public void copyFrom(PointerProperties o) { id = o.id; toolType = o.toolType; }
    }

    public static final class PointerCoords {
        public float x, y, pressure = 1f, size, touchMajor, touchMinor, toolMajor, toolMinor, orientation;
        final float[] axes = new float[64];
        public PointerCoords() {}
        public PointerCoords(PointerCoords o) { copyFrom(o); }
        public void clear() { x = y = pressure = size = touchMajor = touchMinor = toolMajor = toolMinor = orientation = 0; Arrays.fill(axes, 0); }
        public void copyFrom(PointerCoords o) {
            x = o.x; y = o.y; pressure = o.pressure; size = o.size; touchMajor = o.touchMajor; touchMinor = o.touchMinor;
            toolMajor = o.toolMajor; toolMinor = o.toolMinor; orientation = o.orientation; System.arraycopy(o.axes, 0, axes, 0, 64);
        }
        public float getAxisValue(int axis) { return axis == AXIS_X ? x : axis == AXIS_Y ? y : axis == AXIS_PRESSURE ? pressure : axis == AXIS_SIZE ? size : axes[axis]; }
        public void setAxisValue(int axis, float v) { if (axis == AXIS_X) x = v; else if (axis == AXIS_Y) y = v; else if (axis == AXIS_PRESSURE) pressure = v; else if (axis == AXIS_SIZE) size = v; else axes[axis] = v; }
    }

    private long downTime, eventTime;
    private int action, metaState, buttonState, flags, edgeFlags, deviceId, source = InputDevice.SOURCE_TOUCHSCREEN, displayId;
    private int[] ids;
    private int[] toolTypes;
    private float[] xs, ys, rawXs, rawYs;
    private float[][] axes;
    private float xPrecision = 1f, yPrecision = 1f;

    private MotionEvent() {}

    public static MotionEvent obtain(long downTime, long eventTime, int action, float x, float y, int metaState) {
        return obtain(downTime, eventTime, action, x, y, 1f, 1f, metaState, 1f, 1f, 0, 0);
    }
    public static MotionEvent obtain(long downTime, long eventTime, int action, float x, float y, float pressure, float size, int metaState,
                                     float xPrecision, float yPrecision, int deviceId, int edgeFlags) {
        MotionEvent e = new MotionEvent();
        e.downTime = downTime; e.eventTime = eventTime; e.action = action; e.metaState = metaState; e.deviceId = deviceId; e.edgeFlags = edgeFlags;
        e.xPrecision = xPrecision; e.yPrecision = yPrecision;
        e.ids = new int[]{0}; e.toolTypes = new int[]{TOOL_TYPE_FINGER};
        e.xs = new float[]{x}; e.ys = new float[]{y}; e.rawXs = new float[]{x}; e.rawYs = new float[]{y};
        e.axes = new float[1][64];
        e.axes[0][AXIS_PRESSURE] = pressure; e.axes[0][AXIS_SIZE] = size;
        return e;
    }
    public static MotionEvent obtain(long downTime, long eventTime, int action, int pointerCount, PointerProperties[] props, PointerCoords[] coords,
                                     int metaState, int buttonState, float xPrecision, float yPrecision, int deviceId, int edgeFlags, int source, int flags) {
        MotionEvent e = new MotionEvent();
        e.downTime = downTime; e.eventTime = eventTime; e.action = action; e.metaState = metaState; e.buttonState = buttonState;
        e.xPrecision = xPrecision; e.yPrecision = yPrecision; e.deviceId = deviceId; e.edgeFlags = edgeFlags; e.source = source; e.flags = flags;
        e.ids = new int[pointerCount]; e.toolTypes = new int[pointerCount];
        e.xs = new float[pointerCount]; e.ys = new float[pointerCount]; e.rawXs = new float[pointerCount]; e.rawYs = new float[pointerCount];
        e.axes = new float[pointerCount][64];
        for (int i = 0; i < pointerCount; i++) {
            e.ids[i] = props[i].id; e.toolTypes[i] = props[i].toolType;
            e.xs[i] = e.rawXs[i] = coords[i].x; e.ys[i] = e.rawYs[i] = coords[i].y;
            System.arraycopy(coords[i].axes, 0, e.axes[i], 0, 64);
            e.axes[i][AXIS_PRESSURE] = coords[i].pressure; e.axes[i][AXIS_SIZE] = coords[i].size;
        }
        return e;
    }
    public static MotionEvent obtain(long downTime, long eventTime, int action, int pointerCount, PointerProperties[] props, PointerCoords[] coords,
                                     int metaState, int buttonState, float xPrecision, float yPrecision, int deviceId, int edgeFlags, int source, int displayId, int flags) {
        MotionEvent e = obtain(downTime, eventTime, action, pointerCount, props, coords, metaState, buttonState, xPrecision, yPrecision, deviceId, edgeFlags, source, flags);
        e.displayId = displayId;
        return e;
    }
    public static MotionEvent obtain(MotionEvent o) {
        MotionEvent e = new MotionEvent();
        e.downTime = o.downTime; e.eventTime = o.eventTime; e.action = o.action; e.metaState = o.metaState; e.buttonState = o.buttonState;
        e.flags = o.flags; e.edgeFlags = o.edgeFlags; e.deviceId = o.deviceId; e.source = o.source; e.displayId = o.displayId;
        e.xPrecision = o.xPrecision; e.yPrecision = o.yPrecision;
        e.ids = o.ids.clone(); e.toolTypes = o.toolTypes.clone(); e.xs = o.xs.clone(); e.ys = o.ys.clone(); e.rawXs = o.rawXs.clone(); e.rawYs = o.rawYs.clone();
        e.axes = new float[o.axes.length][];
        for (int i = 0; i < o.axes.length; i++) e.axes[i] = o.axes[i].clone();
        return e;
    }
    public static MotionEvent obtainNoHistory(MotionEvent o) { return obtain(o); }

    /** the event with only the pointers in idBits (ViewGroup's split touch) */
    MotionEvent split(int idBits) {
        int n = 0;
        for (int id : ids) if ((idBits & (1 << id)) != 0) n++;
        MotionEvent e = obtain(this);
        e.ids = new int[n]; e.toolTypes = new int[n]; e.xs = new float[n]; e.ys = new float[n]; e.rawXs = new float[n]; e.rawYs = new float[n]; e.axes = new float[n][];
        int j = 0, newActionIndex = -1;
        int am = getActionMasked(), ai = getActionIndex();
        for (int i = 0; i < ids.length; i++) {
            if ((idBits & (1 << ids[i])) == 0) continue;
            if (i == ai) newActionIndex = j;
            e.ids[j] = ids[i]; e.toolTypes[j] = toolTypes[i]; e.xs[j] = xs[i]; e.ys[j] = ys[i]; e.rawXs[j] = rawXs[i]; e.rawYs[j] = rawYs[i]; e.axes[j] = axes[i].clone();
            j++;
        }
        if (am == ACTION_POINTER_DOWN || am == ACTION_POINTER_UP) {
            if (newActionIndex < 0) e.action = ACTION_MOVE;
            else if (n == 1) e.action = am == ACTION_POINTER_DOWN ? ACTION_DOWN : ACTION_UP;
            else e.action = am | (newActionIndex << ACTION_POINTER_INDEX_SHIFT);
        }
        return e;
    }

    public void recycle() {}
    public final long getDownTime() { return downTime; }
    public final void setDownTime(long t) { downTime = t; }
    @Override public final long getEventTime() { return eventTime; }
    public final long getEventTimeNanos() { return eventTime * 1_000_000L; }
    public final int getAction() { return action; }
    public final void setAction(int action) { this.action = action; }
    public final int getActionMasked() { return action & ACTION_MASK; }
    public final int getActionIndex() { return (action & ACTION_POINTER_INDEX_MASK) >> ACTION_POINTER_INDEX_SHIFT; }
    public final int getPointerCount() { return ids.length; }
    public final int getPointerId(int index) { return ids[index]; }
    public final int getToolType(int index) { return toolTypes[index]; }
    public final int findPointerIndex(int id) { for (int i = 0; i < ids.length; i++) if (ids[i] == id) return i; return -1; }
    public final float getX() { return xs[0]; }
    public final float getY() { return ys[0]; }
    public final float getX(int index) { return xs[index]; }
    public final float getY(int index) { return ys[index]; }
    public final float getRawX() { return rawXs[0]; }
    public final float getRawY() { return rawYs[0]; }
    public float getRawX(int index) { return rawXs[index]; }
    public float getRawY(int index) { return rawYs[index]; }
    public final float getPressure() { return axes[0][AXIS_PRESSURE]; }
    public final float getPressure(int index) { return axes[index][AXIS_PRESSURE]; }
    public final float getSize() { return axes[0][AXIS_SIZE]; }
    public final float getSize(int index) { return axes[index][AXIS_SIZE]; }
    public final float getTouchMajor() { return axes[0][AXIS_TOUCH_MAJOR]; }
    public final float getAxisValue(int axis) { return getAxisValue(axis, 0); }
    public final float getAxisValue(int axis, int index) { return axis == AXIS_X ? xs[index] : axis == AXIS_Y ? ys[index] : axes[index][axis]; }
    public final void getPointerCoords(int index, PointerCoords out) {
        out.x = xs[index]; out.y = ys[index]; System.arraycopy(axes[index], 0, out.axes, 0, 64);
        out.pressure = axes[index][AXIS_PRESSURE]; out.size = axes[index][AXIS_SIZE];
    }
    public final void getPointerProperties(int index, PointerProperties out) { out.id = ids[index]; out.toolType = toolTypes[index]; }
    public final int getHistorySize() { return 0; }
    public final float getHistoricalX(int pos) { return xs[0]; }
    public final float getHistoricalY(int pos) { return ys[0]; }
    public final float getHistoricalX(int index, int pos) { return xs[index]; }
    public final float getHistoricalY(int index, int pos) { return ys[index]; }
    public final long getHistoricalEventTime(int pos) { return eventTime; }
    public final int getMetaState() { return metaState; }
    public final int getButtonState() { return buttonState; }
    public final boolean isButtonPressed(int button) { return (buttonState & button) == button; }
    public final int getFlags() { return flags; }
    public final int getEdgeFlags() { return edgeFlags; }
    public final void setEdgeFlags(int f) { edgeFlags = f; }
    public final float getXPrecision() { return xPrecision; }
    public final float getYPrecision() { return yPrecision; }
    @Override public final int getDeviceId() { return deviceId; }
    @Override public final int getSource() { return source; }
    @Override public final void setSource(int source) { this.source = source; }
    public int getDisplayId() { return displayId; }
    public final void setLocation(float x, float y) { offsetLocation(x - xs[0], y - ys[0]); }
    public final void offsetLocation(float dx, float dy) { for (int i = 0; i < xs.length; i++) { xs[i] += dx; ys[i] += dy; } }
    public final void transform(Matrix m) {
        float[] p = new float[2];
        for (int i = 0; i < xs.length; i++) { p[0] = xs[i]; p[1] = ys[i]; m.mapPoints(p); xs[i] = p[0]; ys[i] = p[1]; }
    }
    public final void setCanceled() { flags |= FLAG_CANCELED; }
    public final boolean isCanceled() { return (flags & FLAG_CANCELED) != 0; }

    public static String actionToString(int action) {
        switch (action) {
            case ACTION_DOWN: return "ACTION_DOWN";
            case ACTION_UP: return "ACTION_UP";
            case ACTION_CANCEL: return "ACTION_CANCEL";
            case ACTION_OUTSIDE: return "ACTION_OUTSIDE";
            case ACTION_MOVE: return "ACTION_MOVE";
            default: {
                int index = (action & ACTION_POINTER_INDEX_MASK) >> ACTION_POINTER_INDEX_SHIFT;
                switch (action & ACTION_MASK) {
                    case ACTION_POINTER_DOWN: return "ACTION_POINTER_DOWN(" + index + ")";
                    case ACTION_POINTER_UP: return "ACTION_POINTER_UP(" + index + ")";
                    default: return Integer.toString(action);
                }
            }
        }
    }

    @Override public String toString() {
        StringBuilder b = new StringBuilder("MotionEvent { action=").append(actionToString(action));
        for (int i = 0; i < ids.length; i++) b.append(", id[").append(i).append("]=").append(ids[i]).append(", x[").append(i).append("]=").append(xs[i]).append(", y[").append(i).append("]=").append(ys[i]);
        return b.append(", eventTime=").append(eventTime).append(", downTime=").append(downTime).append(" }").toString();
    }
}
