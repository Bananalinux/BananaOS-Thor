package android.shim;

/** A window token (an IBinder that is only an identity). */
public final class Token implements android.os.IBinder {
    @Override public String toString() { return "Token{" + Integer.toHexString(System.identityHashCode(this)) + "}"; }
}
