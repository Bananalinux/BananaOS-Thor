package android.text;

public final class SpannedString extends SpannableStringBuilder {
    public SpannedString(CharSequence source) { super(source); }
    public static SpannedString valueOf(CharSequence source) { return source instanceof SpannedString s ? s : new SpannedString(source); }
}
