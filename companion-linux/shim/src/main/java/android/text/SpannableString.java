package android.text;

public class SpannableString extends SpannableStringBuilder {
    public SpannableString(CharSequence source) { super(source); }
    public SpannableString(CharSequence source, int start, int end) { super(source, start, end); }
    public static SpannableString valueOf(CharSequence source) { return source instanceof SpannableString s ? s : new SpannableString(source); }
    @Override public CharSequence subSequence(int start, int end) { return new SpannableString(this, start, end); }
}
