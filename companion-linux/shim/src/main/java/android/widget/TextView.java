package android.widget;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.os.SystemClock;
import android.text.*;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.inputmethod.EditorInfo;

import java.util.ArrayList;
import java.util.List;

/**
 * android.widget.TextView: text laid out by StaticLayout at the content width (AOSP's onMeasure: wrap = the desired width,
 * height = the layout's to maxLines), drawn at the gravity's offset inside the padding; hint, colours, typeface, size in sp,
 * single line / maxLines / ellipsize, line spacing, all caps. Editable text (EditText) takes keys and keeps a selection.
 */
public class TextView extends View implements android.view.ViewTreeObserver.OnPreDrawListener {
    public enum BufferType { NORMAL, SPANNABLE, EDITABLE }
    public interface OnEditorActionListener { boolean onEditorAction(TextView v, int actionId, KeyEvent event); }

    /** Material's default text appearance: 14sp, textColorPrimary (light theme) and the secondary colour for hints */
    private static final float DEFAULT_SP = 14f;
    private static final int DEFAULT_COLOR = 0xDE000000, DEFAULT_HINT = 0x61000000;

    final TextPaint mTextPaint = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    CharSequence mText = "";
    private CharSequence mHint;
    private ColorStateList mTextColor = ColorStateList.valueOf(DEFAULT_COLOR), mHintTextColor = ColorStateList.valueOf(DEFAULT_HINT);
    private int mCurTextColor = DEFAULT_COLOR, mCurHintTextColor = DEFAULT_HINT;
    private int mGravity = Gravity.TOP | Gravity.START;
    private int mMaxLines = Integer.MAX_VALUE, mMinLines = 0, mMaxWidth = Integer.MAX_VALUE, mMinWidth = 0, mMaxHeight = Integer.MAX_VALUE;
    private boolean mSingleLine, mHorizontallyScrolling, mIncludePad = true, mAllCaps, mCursorVisible = true, mEditable, mTextIsSelectable;
    private TextUtils.TruncateAt mEllipsize;
    private float mSpacingMult = 1f, mSpacingAdd = 0f;
    private Layout mLayout, mHintLayout;
    private int mLayoutWidth = -1;
    private int mInputType = EditorInfo.TYPE_CLASS_TEXT, mImeOptions;
    private OnEditorActionListener mEditorListener;
    private final List<TextWatcher> mListeners = new ArrayList<>();
    private int mSelStart, mSelEnd;
    private Drawable[] mCompound = new Drawable[4];
    private int mDrawablePadding;
    private InputFilter[] mFilters = new InputFilter[0];

    protected TextView() { super(); }
    public TextView(Context context) { this(context, null); }
    public TextView(Context context, android.util.AttributeSet attrs) {
        super(context);
        float sd = context == null ? 1f : context.getResources().getDisplayMetrics().scaledDensity;
        mTextPaint.density = context == null ? 1f : context.getResources().getDisplayMetrics().density;
        mTextPaint.setTextSize(DEFAULT_SP * sd);
        setFocusable(false);
    }
    public TextView(Context context, android.util.AttributeSet attrs, int defStyleAttr) { this(context, attrs); }

    protected boolean getDefaultEditable() { return false; }

    // ------------------------------------------------------------------ text
    public CharSequence getText() { return mText; }
    public int length() { return mText.length(); }
    public final void setText(CharSequence text) { setText(text, BufferType.NORMAL); }
    public void setText(CharSequence text, BufferType type) {
        if (text == null) text = "";
        for (InputFilter f : mFilters) { CharSequence out = f.filter(text, 0, text.length(), new SpannableStringBuilder(), 0, 0); if (out != null) text = out; }
        CharSequence old = mText;
        sendBeforeTextChanged(old, 0, old.length(), text.length());
        if (getDefaultEditable() || type == BufferType.EDITABLE) {
            SpannableStringBuilder e = new SpannableStringBuilder(text);
            e.setFilters(mFilters);
            mText = e;
            mEditable = true;
        } else if (type == BufferType.SPANNABLE || text instanceof Spanned) mText = new SpannableString(text);
        else mText = text.toString();
        if (mSelStart > mText.length() || mSelEnd > mText.length()) { mSelStart = mSelEnd = mText.length(); }
        sendOnTextChanged(mText, 0, old.length(), text.length());
        sendAfterTextChanged();
        checkForRelayout();
    }
    public final void setText(int resid) { setText(getContext().getResources().getText(resid)); }
    public final void setText(char[] text, int start, int len) { setText(new String(text, start, len)); }
    public final void append(CharSequence text) { append(text, 0, text.length()); }
    public void append(CharSequence text, int start, int end) {
        if (!(mText instanceof Editable)) setText(mText, BufferType.EDITABLE);
        ((Editable) mText).append(text, start, end);
        checkForRelayout();
    }
    public CharSequence getHint() { return mHint; }
    public final void setHint(CharSequence hint) { mHint = hint; mHintLayout = null; if (mText.length() == 0) checkForRelayout(); }
    public final void setHint(int resid) { setHint(getContext().getResources().getText(resid)); }
    public void setAllCaps(boolean allCaps) { mAllCaps = allCaps; checkForRelayout(); }
    public boolean isAllCaps() { return mAllCaps; }
    public void setFilters(InputFilter[] filters) { mFilters = filters == null ? new InputFilter[0] : filters; if (mText instanceof Editable e) e.setFilters(mFilters); }
    public InputFilter[] getFilters() { return mFilters; }

    void sendBeforeTextChanged(CharSequence text, int start, int before, int after) { for (TextWatcher w : new ArrayList<>(mListeners)) w.beforeTextChanged(text, start, before, after); }
    void sendOnTextChanged(CharSequence text, int start, int before, int after) { for (TextWatcher w : new ArrayList<>(mListeners)) w.onTextChanged(text, start, before, after); }
    void sendAfterTextChanged() { if (mText instanceof Editable e) for (TextWatcher w : new ArrayList<>(mListeners)) w.afterTextChanged(e); }
    public void addTextChangedListener(TextWatcher watcher) { mListeners.add(watcher); }
    public void removeTextChangedListener(TextWatcher watcher) { mListeners.remove(watcher); }

    // ------------------------------------------------------------------ appearance
    public TextPaint getPaint() { return mTextPaint; }
    public float getTextSize() { return mTextPaint.getTextSize(); }
    public void setTextSize(float size) { setTextSize(TypedValue.COMPLEX_UNIT_SP, size); }
    public void setTextSize(int unit, float size) {
        float px = getContext() == null ? size : TypedValue.applyDimension(unit, size, getContext().getResources().getDisplayMetrics());
        if (px != mTextPaint.getTextSize()) { mTextPaint.setTextSize(px); nullLayouts(); requestLayout(); invalidate(); }
    }
    public float getTextScaleX() { return mTextPaint.getTextScaleX(); }
    public void setTextScaleX(float size) { mTextPaint.setTextScaleX(size); nullLayouts(); requestLayout(); invalidate(); }
    public Typeface getTypeface() { return mTextPaint.getTypeface(); }
    public void setTypeface(Typeface tf) { if (mTextPaint.getTypeface() != tf) { mTextPaint.setTypeface(tf); nullLayouts(); requestLayout(); invalidate(); } }
    public void setTypeface(Typeface tf, int style) {
        if (style > 0) {
            tf = tf == null ? Typeface.defaultFromStyle(style) : Typeface.create(tf, style);
            setTypeface(tf);
            int typefaceStyle = tf != null ? tf.getStyle() : 0;
            int need = style & ~typefaceStyle;
            mTextPaint.setFakeBoldText((need & Typeface.BOLD) != 0);
            mTextPaint.setTextSkewX((need & Typeface.ITALIC) != 0 ? -0.25f : 0);
        } else {
            mTextPaint.setFakeBoldText(false);
            mTextPaint.setTextSkewX(0);
            setTypeface(tf);
        }
    }
    public void setLetterSpacing(float ls) { mTextPaint.setLetterSpacing(ls); nullLayouts(); requestLayout(); invalidate(); }
    public float getLetterSpacing() { return mTextPaint.getLetterSpacing(); }
    public void setTextColor(int color) { setTextColor(ColorStateList.valueOf(color)); }
    public void setTextColor(ColorStateList colors) { mTextColor = colors; updateTextColors(); }
    public final ColorStateList getTextColors() { return mTextColor; }
    public final int getCurrentTextColor() { return mCurTextColor; }
    public final void setHintTextColor(int color) { setHintTextColor(ColorStateList.valueOf(color)); }
    public final void setHintTextColor(ColorStateList colors) { mHintTextColor = colors; updateTextColors(); }
    public final int getCurrentHintTextColor() { return mCurHintTextColor; }
    public final void setLinkTextColor(int color) {}
    public void setHighlightColor(int color) {}
    private void updateTextColors() {
        int[] st = getDrawableState();
        boolean inval = false;
        int c = mTextColor.getColorForState(st, mTextColor.getDefaultColor());
        if (c != mCurTextColor) { mCurTextColor = c; inval = true; }
        int h = mHintTextColor.getColorForState(st, mHintTextColor.getDefaultColor());
        if (h != mCurHintTextColor) { mCurHintTextColor = h; inval = mText.length() == 0 || inval; }
        if (inval) invalidate();
    }
    @Override protected void drawableStateChanged() { super.drawableStateChanged(); if (mTextColor != null) updateTextColors(); }
    public void setShadowLayer(float radius, float dx, float dy, int color) { mTextPaint.setShadowLayer(radius, dx, dy, color); invalidate(); }
    public void setPaintFlags(int flags) { if (mTextPaint.getFlags() != flags) { mTextPaint.setFlags(flags); nullLayouts(); requestLayout(); invalidate(); } }
    public int getPaintFlags() { return mTextPaint.getFlags(); }
    public void setGravity(int gravity) {
        if ((gravity & Gravity.RELATIVE_HORIZONTAL_GRAVITY_MASK) == 0) gravity |= Gravity.START;
        if ((gravity & Gravity.VERTICAL_GRAVITY_MASK) == 0) gravity |= Gravity.TOP;
        if (gravity != mGravity) { boolean h = (gravity & Gravity.RELATIVE_HORIZONTAL_GRAVITY_MASK) != (mGravity & Gravity.RELATIVE_HORIZONTAL_GRAVITY_MASK); mGravity = gravity; if (h) nullLayouts(); requestLayout(); invalidate(); }
    }
    public int getGravity() { return mGravity; }
    public void setIncludeFontPadding(boolean includepad) { mIncludePad = includepad; nullLayouts(); requestLayout(); invalidate(); }
    public boolean getIncludeFontPadding() { return mIncludePad; }
    public void setLineSpacing(float add, float mult) { mSpacingAdd = add; mSpacingMult = mult; nullLayouts(); requestLayout(); invalidate(); }
    public float getLineSpacingExtra() { return mSpacingAdd; }
    public float getLineSpacingMultiplier() { return mSpacingMult; }
    public void setLineHeight(int lineHeight) {
        int fontHeight = mTextPaint.getFontMetricsInt(null);
        if (lineHeight != fontHeight) setLineSpacing(lineHeight - fontHeight, 1f);
    }
    public int getLineHeight() { return Math.round(mTextPaint.getFontMetricsInt(null) * mSpacingMult + mSpacingAdd); }
    public void setMaxLines(int maxLines) { mMaxLines = maxLines; requestLayout(); invalidate(); }
    public int getMaxLines() { return mMaxLines; }
    public void setMinLines(int minLines) { mMinLines = minLines; requestLayout(); invalidate(); }
    public void setLines(int lines) { mMaxLines = mMinLines = lines; requestLayout(); invalidate(); }
    public void setMaxWidth(int maxPixels) { mMaxWidth = maxPixels; requestLayout(); invalidate(); }
    public void setMinWidth(int minPixels) { mMinWidth = minPixels; requestLayout(); invalidate(); }
    public void setWidth(int pixels) { mMaxWidth = mMinWidth = pixels; requestLayout(); invalidate(); }
    public void setMaxHeight(int maxPixels) { mMaxHeight = maxPixels; requestLayout(); invalidate(); }
    public void setEms(int ems) {}
    public void setMaxEms(int ems) {}
    public void setSingleLine() { setSingleLine(true); }
    public void setSingleLine(boolean singleLine) {
        mSingleLine = singleLine;
        mHorizontallyScrolling = singleLine;
        if (singleLine) setLines(1); else { mMaxLines = Integer.MAX_VALUE; mMinLines = 0; }
        nullLayouts(); requestLayout(); invalidate();
    }
    public boolean isSingleLine() { return mSingleLine; }
    public void setHorizontallyScrolling(boolean whether) { mHorizontallyScrolling = whether; nullLayouts(); requestLayout(); invalidate(); }
    public void setEllipsize(TextUtils.TruncateAt where) { if (mEllipsize != where) { mEllipsize = where; nullLayouts(); requestLayout(); invalidate(); } }
    public TextUtils.TruncateAt getEllipsize() { return mEllipsize; }
    public void setMarqueeRepeatLimit(int marqueeLimit) {}
    public void setTextIsSelectable(boolean selectable) { mTextIsSelectable = selectable; }
    public boolean isTextSelectable() { return mTextIsSelectable; }
    public void setTextAppearance(int resId) {}
    public void setBreakStrategy(int breakStrategy) {}
    public void setHyphenationFrequency(int f) {}
    public void setJustificationMode(int mode) {}
    public void setAutoSizeTextTypeWithDefaults(int autoSizeTextType) {}
    public void setElegantTextHeight(boolean elegant) {}
    public void setFontFeatureSettings(String fs) { mTextPaint.setFontFeatureSettings(fs); nullLayouts(); requestLayout(); invalidate(); }

    // ------------------------------------------------------------------ compound drawables
    public void setCompoundDrawables(Drawable left, Drawable top, Drawable right, Drawable bottom) { mCompound = new Drawable[]{left, top, right, bottom}; requestLayout(); invalidate(); }
    public void setCompoundDrawablesWithIntrinsicBounds(Drawable left, Drawable top, Drawable right, Drawable bottom) {
        for (Drawable d : new Drawable[]{left, top, right, bottom}) if (d != null) d.setBounds(0, 0, d.getIntrinsicWidth(), d.getIntrinsicHeight());
        setCompoundDrawables(left, top, right, bottom);
    }
    public void setCompoundDrawablesRelativeWithIntrinsicBounds(Drawable start, Drawable top, Drawable end, Drawable bottom) { setCompoundDrawablesWithIntrinsicBounds(start, top, end, bottom); }
    public void setCompoundDrawablesRelative(Drawable start, Drawable top, Drawable end, Drawable bottom) { setCompoundDrawables(start, top, end, bottom); }
    public Drawable[] getCompoundDrawables() { return mCompound.clone(); }
    public Drawable[] getCompoundDrawablesRelative() { return mCompound.clone(); }
    public void setCompoundDrawablePadding(int pad) { mDrawablePadding = pad; requestLayout(); invalidate(); }
    public int getCompoundDrawablePadding() { return mDrawablePadding; }
    private int dw(int i) { Drawable d = mCompound[i]; return d == null ? 0 : d.getBounds().width(); }
    private int dh(int i) { Drawable d = mCompound[i]; return d == null ? 0 : d.getBounds().height(); }
    public int getCompoundPaddingLeft() { return getPaddingLeft() + (mCompound[0] == null ? 0 : dw(0) + mDrawablePadding); }
    public int getCompoundPaddingRight() { return getPaddingRight() + (mCompound[2] == null ? 0 : dw(2) + mDrawablePadding); }
    public int getCompoundPaddingTop() { return getPaddingTop() + (mCompound[1] == null ? 0 : dh(1) + mDrawablePadding); }
    public int getCompoundPaddingBottom() { return getPaddingBottom() + (mCompound[3] == null ? 0 : dh(3) + mDrawablePadding); }
    public int getExtendedPaddingTop() {
        if (mMaxLines == Integer.MAX_VALUE || mLayout == null || mLayout.getLineCount() <= mMaxLines) return getCompoundPaddingTop();
        int top = getCompoundPaddingTop(), bottom = getCompoundPaddingBottom();
        int viewht = getHeight() - top - bottom, layoutht = mLayout.getLineTop(mMaxLines);
        if (layoutht >= viewht) return top;
        int gravity = mGravity & Gravity.VERTICAL_GRAVITY_MASK;
        if (gravity == Gravity.TOP) return top;
        if (gravity == Gravity.BOTTOM) return top + viewht - layoutht;
        return top + (viewht - layoutht) / 2;
    }
    public int getExtendedPaddingBottom() { return getCompoundPaddingBottom(); }
    public int getTotalPaddingLeft() { return getCompoundPaddingLeft(); }
    public int getTotalPaddingRight() { return getCompoundPaddingRight(); }
    public int getTotalPaddingTop() { return getExtendedPaddingTop() + getVerticalOffset(true); }
    public int getTotalPaddingBottom() { return getExtendedPaddingBottom() + getBottomVerticalOffset(true); }
    @Override public void setPadding(int left, int top, int right, int bottom) {
        if (left != getPaddingLeft() || right != getPaddingRight() || top != getPaddingTop() || bottom != getPaddingBottom()) nullLayouts();
        super.setPadding(left, top, right, bottom);
        invalidate();
    }

    // ------------------------------------------------------------------ editing
    public int getSelectionStart() { return mSelStart; }
    public int getSelectionEnd() { return mSelEnd; }
    public boolean hasSelection() { return mSelStart != mSelEnd; }
    void setSelectionInternal(int start, int stop) {
        int len = mText.length();
        mSelStart = Math.max(0, Math.min(start, len)); mSelEnd = Math.max(0, Math.min(stop, len));
        invalidate();
    }
    public void setInputType(int type) { mInputType = type; boolean multi = (type & EditorInfo.TYPE_TEXT_FLAG_MULTI_LINE) != 0; if ((type & EditorInfo.TYPE_MASK_CLASS) == EditorInfo.TYPE_CLASS_TEXT && !multi && getDefaultEditable()) setSingleLine(true); }
    public int getInputType() { return mInputType; }
    public void setRawInputType(int type) { mInputType = type; }
    public void setImeOptions(int imeOptions) { mImeOptions = imeOptions; }
    public int getImeOptions() { return mImeOptions; }
    public void setImeActionLabel(CharSequence label, int actionId) {}
    public void setOnEditorActionListener(OnEditorActionListener l) { mEditorListener = l; }
    public void onEditorAction(int actionCode) { if (mEditorListener != null) mEditorListener.onEditorAction(this, actionCode, null); }
    public void setCursorVisible(boolean visible) { mCursorVisible = visible; invalidate(); }
    public boolean isCursorVisible() { return mCursorVisible; }
    public void setShowSoftInputOnFocus(boolean show) {}
    public boolean onCheckIsTextEditor() { return getDefaultEditable(); }
    public void setKeyListener(Object input) {}
    public void setMovementMethod(Object m) {}
    public void setHorizontalFadingEdgeEnabled(boolean b) {}

    @Override public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (getDefaultEditable() && mText instanceof Editable e && isEnabled()) {
            int s = Math.min(mSelStart, mSelEnd), en = Math.max(mSelStart, mSelEnd);
            if (keyCode == KeyEvent.KEYCODE_DEL) {
                if (s != en) { replaceText(e, s, en, ""); return true; }
                if (s > 0) { int st = Character.isLowSurrogate(e.charAt(s - 1)) && s > 1 ? s - 2 : s - 1; replaceText(e, st, s, ""); return true; }
                return true;
            }
            if (keyCode == KeyEvent.KEYCODE_ENTER || keyCode == KeyEvent.KEYCODE_DPAD_CENTER) {
                if (mSingleLine || (mInputType & EditorInfo.TYPE_TEXT_FLAG_MULTI_LINE) == 0) {
                    int action = mImeOptions & EditorInfo.IME_MASK_ACTION;
                    if (mEditorListener != null && mEditorListener.onEditorAction(this, action == 0 ? EditorInfo.IME_ACTION_DONE : action, event)) return true;
                    return true;
                }
                replaceText(e, s, en, "\n");
                return true;
            }
            if (keyCode == KeyEvent.KEYCODE_DPAD_LEFT) { setSelectionInternal(Math.max(0, s - 1), Math.max(0, s - 1)); return true; }
            if (keyCode == KeyEvent.KEYCODE_DPAD_RIGHT) { setSelectionInternal(Math.min(e.length(), en + 1), Math.min(e.length(), en + 1)); return true; }
            int ch = event.getUnicodeChar();
            if (ch != 0) { replaceText(e, s, en, new String(Character.toChars(ch))); return true; }
        }
        return super.onKeyDown(keyCode, event);
    }
    void replaceText(Editable e, int st, int en, CharSequence with) {
        sendBeforeTextChanged(e, st, en - st, with.length());
        e.replace(st, en, with);
        int caret = Math.min(e.length(), st + with.length());
        mSelStart = mSelEnd = caret;
        sendOnTextChanged(e, st, en - st, with.length());
        sendAfterTextChanged();
        checkForRelayout();
    }
    /** text typed by the host's input (the companion's own keyboard sends keys; a desktop IME sends committed text) */
    public void commitText(CharSequence text) {
        if (mText instanceof Editable e) replaceText(e, Math.min(mSelStart, mSelEnd), Math.max(mSelStart, mSelEnd), text);
    }

    @Override public boolean onTouchEvent(MotionEvent event) {
        boolean superResult = super.onTouchEvent(event);
        if (getDefaultEditable() && isEnabled()) {
            if (event.getActionMasked() == MotionEvent.ACTION_UP) {
                if (!isFocused()) requestFocus();
                int off = getOffsetForPosition(event.getX(), event.getY());
                setSelectionInternal(off, off);
            }
            return true;
        }
        return superResult;
    }
    @Override public void onVisibilityAggregated(boolean isVisible) { super.onVisibilityAggregated(isVisible); }
    @Override public void setEnabled(boolean enabled) { if (enabled == isEnabled()) return; super.setEnabled(enabled); updateTextColors(); }
    @Override public boolean onPreDraw() { return true; }

    // ------------------------------------------------------------------ layout
    private void nullLayouts() { mLayout = null; mHintLayout = null; mLayoutWidth = -1; }
    private void checkForRelayout() { nullLayouts(); requestLayout(); invalidate(); }
    public final Layout getLayout() { return mLayout; }
    public int getLineCount() { return mLayout != null ? mLayout.getLineCount() : 0; }
    public int getLineBounds(int line, Rect bounds) {
        if (mLayout == null) { if (bounds != null) bounds.set(0, 0, 0, 0); return 0; }
        mLayout.getLineBounds(line, bounds);
        return mLayout.getLineBaseline(line) + getExtendedPaddingTop() + getVerticalOffset(true);
    }
    public int getBaseline() { return mLayout == null ? super.getBaseline() : getExtendedPaddingTop() + getVerticalOffset(true) + mLayout.getLineBaseline(0); }

    private CharSequence displayText() { return mAllCaps ? mText.toString().toUpperCase() : mText; }

    private Layout.Alignment alignment() {
        switch (Gravity.getAbsoluteGravity(mGravity, getLayoutDirection()) & Gravity.HORIZONTAL_GRAVITY_MASK) {
            case Gravity.CENTER_HORIZONTAL: return Layout.Alignment.ALIGN_CENTER;
            case Gravity.RIGHT: return Layout.Alignment.ALIGN_OPPOSITE;
            default: return Layout.Alignment.ALIGN_NORMAL;
        }
    }

    private Layout makeLayout(CharSequence text, int width, int ellipsisWidth, boolean ellipsize) {
        int w = Math.max(0, width);
        StaticLayout.Builder b = StaticLayout.Builder.obtain(text, 0, text.length(), mTextPaint, w)
            .setAlignment(alignment()).setLineSpacing(mSpacingAdd, mSpacingMult).setIncludePad(mIncludePad);
        if (ellipsize && mEllipsize != null) b.setEllipsize(mEllipsize).setEllipsizedWidth(ellipsisWidth).setMaxLines(mMaxLines);
        else if (mSingleLine) b.setMaxLines(1);
        return b.build();
    }

    void makeNewLayout(int wantWidth, int hintWidth, int ellipsisWidth) {
        CharSequence t = displayText();
        int w = mHorizontallyScrolling ? Math.max(wantWidth, (int) Math.ceil(Layout.getDesiredWidth(t, mTextPaint))) : wantWidth;
        boolean shouldEllipsize = mEllipsize != null;
        mLayout = makeLayout(t, mHorizontallyScrolling && !shouldEllipsize ? w : wantWidth, ellipsisWidth, shouldEllipsize);
        mLayoutWidth = wantWidth;
        mHintLayout = mHint == null ? null : makeLayout(mHint, hintWidth, ellipsisWidth, shouldEllipsize);
    }

    @Override protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int widthMode = MeasureSpec.getMode(widthMeasureSpec), heightMode = MeasureSpec.getMode(heightMeasureSpec);
        int widthSize = MeasureSpec.getSize(widthMeasureSpec), heightSize = MeasureSpec.getSize(heightMeasureSpec);
        int width, height;
        CharSequence t = displayText();
        int des = -1;
        if (widthMode == MeasureSpec.EXACTLY) width = widthSize;
        else {
            des = (int) Math.ceil(Layout.getDesiredWidth(t, mTextPaint));
            width = des;
            if (mHint != null) width = Math.max(width, (int) Math.ceil(Layout.getDesiredWidth(mHint, mTextPaint)));
            width += getCompoundPaddingLeft() + getCompoundPaddingRight();
            width = Math.min(width, mMaxWidth);
            width = Math.max(width, mMinWidth);
            width = Math.max(width, getSuggestedMinimumWidth());
            if (widthMode == MeasureSpec.AT_MOST) width = Math.min(widthSize, width);
        }
        int want = width - getCompoundPaddingLeft() - getCompoundPaddingRight();
        int unpaddedWidth = want;
        if (mHorizontallyScrolling) want = 1 << 20;
        if (mLayout == null || mLayoutWidth != want) makeNewLayout(mHorizontallyScrolling ? Math.max(unpaddedWidth, (int) Math.ceil(Layout.getDesiredWidth(t, mTextPaint))) : want, want, unpaddedWidth);
        if (heightMode == MeasureSpec.EXACTLY) height = heightSize;
        else {
            height = getDesiredHeight();
            if (heightMode == MeasureSpec.AT_MOST) height = Math.min(height, heightSize);
        }
        setMeasuredDimension(width, height);
    }

    private int getDesiredHeight() {
        int a = getDesiredHeight(mLayout, true), b = mText.length() == 0 && mHintLayout != null ? getDesiredHeight(mHintLayout, false) : 0;
        return Math.max(a, b);
    }
    private int getDesiredHeight(Layout layout, boolean cap) {
        if (layout == null) return 0;
        int desired = layout.getHeight();
        int linecount = layout.getLineCount();
        int padding = getCompoundPaddingTop() + getCompoundPaddingBottom();
        desired += padding;
        if (mMaxLines != Integer.MAX_VALUE && linecount > mMaxLines) {
            desired = layout.getLineTop(mMaxLines);
            desired += padding;
            linecount = mMaxLines;
        }
        if (linecount < mMinLines) desired += getLineHeight() * (mMinLines - linecount);
        desired = Math.max(desired, getSuggestedMinimumHeight());
        desired = Math.min(desired, mMaxHeight);
        return desired;
    }

    int getVerticalOffset(boolean forceNormal) {
        int voffset = 0;
        int gravity = mGravity & Gravity.VERTICAL_GRAVITY_MASK;
        Layout l = mLayout;
        if (!forceNormal && mText.length() == 0 && mHintLayout != null) l = mHintLayout;
        if (gravity != Gravity.TOP && l != null) {
            int boxht = getHeight() - getExtendedPaddingTop() - getExtendedPaddingBottom();
            int textht = l.getHeight();
            if (textht < boxht) voffset = gravity == Gravity.BOTTOM ? boxht - textht : (boxht - textht) >> 1;
        }
        return voffset;
    }
    private int getBottomVerticalOffset(boolean forceNormal) {
        int voffset = 0;
        int gravity = mGravity & Gravity.VERTICAL_GRAVITY_MASK;
        Layout l = mLayout;
        if (gravity != Gravity.BOTTOM && l != null) {
            int boxht = getHeight() - getExtendedPaddingTop() - getExtendedPaddingBottom();
            int textht = l.getHeight();
            if (textht < boxht) voffset = gravity == Gravity.TOP ? boxht - textht : (boxht - textht) >> 1;
        }
        return voffset;
    }

    @Override protected void onLayout(boolean changed, int left, int top, int right, int bottom) {
        super.onLayout(changed, left, top, right, bottom);
        int want = right - left - getCompoundPaddingLeft() - getCompoundPaddingRight();
        if (mLayout == null || (!mHorizontallyScrolling && mLayoutWidth != want)) makeNewLayout(want, want, want);
    }

    public int getOffsetForPosition(float x, float y) {
        if (mLayout == null) return -1;
        float ly = y - getTotalPaddingTop() + getScrollY();
        int line = mLayout.getLineForVertical((int) Math.max(0, Math.min(ly, getHeight())));
        float lx = x - getTotalPaddingLeft() + getScrollX();
        return mLayout.getOffsetForHorizontal(line, lx);
    }

    // ------------------------------------------------------------------ draw
    @Override protected void onDraw(Canvas canvas) {
        if (mLayout == null) {
            int want = getWidth() - getCompoundPaddingLeft() - getCompoundPaddingRight();
            makeNewLayout(want, want, want);
        }
        int compoundPaddingLeft = getCompoundPaddingLeft(), compoundPaddingTop = getCompoundPaddingTop();
        int compoundPaddingRight = getCompoundPaddingRight(), compoundPaddingBottom = getCompoundPaddingBottom();
        int scrollX = getScrollX(), scrollY = getScrollY();
        int right = getRight(), left = getLeft(), bottom = getBottom(), top = getTop();
        int vspace = bottom - top - compoundPaddingBottom - compoundPaddingTop;
        int hspace = right - left - compoundPaddingRight - compoundPaddingLeft;
        // compound drawables
        if (mCompound[0] != null) { canvas.save(); canvas.translate(scrollX + getPaddingLeft(), scrollY + compoundPaddingTop + (vspace - dh(0)) / 2); mCompound[0].draw(canvas); canvas.restore(); }
        if (mCompound[2] != null) { canvas.save(); canvas.translate(scrollX + right - left - getPaddingRight() - dw(2), scrollY + compoundPaddingTop + (vspace - dh(2)) / 2); mCompound[2].draw(canvas); canvas.restore(); }
        if (mCompound[1] != null) { canvas.save(); canvas.translate(scrollX + compoundPaddingLeft + (hspace - dw(1)) / 2, scrollY + getPaddingTop()); mCompound[1].draw(canvas); canvas.restore(); }
        if (mCompound[3] != null) { canvas.save(); canvas.translate(scrollX + compoundPaddingLeft + (hspace - dw(3)) / 2, scrollY + bottom - top - getPaddingBottom() - dh(3)); mCompound[3].draw(canvas); canvas.restore(); }

        int color = mCurTextColor;
        Layout layout = mLayout;
        if (mText.length() == 0 && mHintLayout != null) { layout = mHintLayout; color = mCurHintTextColor; }
        mTextPaint.setColor(color);
        mTextPaint.drawableState = getDrawableState();
        canvas.save();
        int extendedPaddingTop = getExtendedPaddingTop(), extendedPaddingBottom = getExtendedPaddingBottom();
        int maxScrollY = mLayout.getHeight() - vspace;
        float clipLeft = compoundPaddingLeft + scrollX, clipTop = (scrollY == 0) ? 0 : extendedPaddingTop + scrollY;
        float clipRight = right - left - compoundPaddingRight + scrollX, clipBottom = bottom - top + scrollY - ((scrollY == maxScrollY) ? 0 : extendedPaddingBottom);
        if (mTextPaint.getShadowLayerRadius() != 0) {
            clipLeft += Math.min(0, mTextPaint.getShadowLayerDx() - mTextPaint.getShadowLayerRadius());
            clipRight += Math.max(0, mTextPaint.getShadowLayerDx() + mTextPaint.getShadowLayerRadius());
            clipTop += Math.min(0, mTextPaint.getShadowLayerDy() - mTextPaint.getShadowLayerRadius());
            clipBottom += Math.max(0, mTextPaint.getShadowLayerDy() + mTextPaint.getShadowLayerRadius());
        }
        canvas.clipRect(clipLeft, clipTop, clipRight, clipBottom);
        int voffsetText = 0;
        if ((mGravity & Gravity.VERTICAL_GRAVITY_MASK) != Gravity.TOP) voffsetText = getVerticalOffset(false);
        canvas.translate(compoundPaddingLeft, extendedPaddingTop + voffsetText);
        layout.draw(canvas);
        if (getDefaultEditable() && mCursorVisible && isFocused() && hasWindowFocus() && mText instanceof Editable && blinkOn()) {
            float x = mLayout.getPrimaryHorizontal(mSelEnd);
            int line = mLayout.getLineForOffset(mSelEnd);
            Paint cp = new Paint();
            cp.setColor(mCurTextColor);
            canvas.drawRect((float) Math.floor(x), mLayout.getLineTop(line), (float) Math.floor(x) + 2f * mTextPaint.density, mLayout.getLineBottom(line), cp);
            postInvalidateDelayed(500 - SystemClock.uptimeMillis() % 500);
        }
        canvas.restore();
    }
    private boolean blinkOn() { return (SystemClock.uptimeMillis() % 1000) < 500; }

    @Override public CharSequence getAccessibilityClassName() { return TextView.class.getName(); }
}
