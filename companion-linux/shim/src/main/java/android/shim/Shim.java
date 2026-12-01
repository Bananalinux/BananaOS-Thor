package android.shim;

/** Shared bits of the Android-on-Skia shim. */
public final class Shim {
    private Shim() {}

    /** The body of every generated (not yet implemented) framework member: the parity tests find these. */
    public static UnsupportedOperationException todo(String what) {
        return new UnsupportedOperationException("shim: not implemented: " + what);
    }
}
