package android.view;

public abstract class InputEvent implements android.os.Parcelable {
    InputEvent() {}
    public abstract int getDeviceId();
    public abstract int getSource();
    public abstract void setSource(int source);
    public abstract long getEventTime();
    public final InputDevice getDevice() { return InputDevice.getDevice(getDeviceId()); }
    public boolean isFromSource(int source) { return (getSource() & source) == source; }
}
