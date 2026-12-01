package android.util;

/** XML attributes: the companion builds every view in code, so none are ever passed. */
public interface AttributeSet {
    default int getAttributeCount() { return 0; }
}
