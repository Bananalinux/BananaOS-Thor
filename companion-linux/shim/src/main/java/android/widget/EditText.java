package android.widget;

import android.content.Context;
import android.text.Editable;

public class EditText extends TextView {
    protected EditText() { super(); }
    public EditText(Context context) { this(context, null); }
    public EditText(Context context, android.util.AttributeSet attrs) {
        super(context, attrs);
        setFocusable(true);
        setFocusableInTouchMode(true);
        setClickable(true);
        setText("", BufferType.EDITABLE);
    }
    public EditText(Context context, android.util.AttributeSet attrs, int defStyleAttr) { this(context, attrs); }
    @Override protected boolean getDefaultEditable() { return true; }
    @Override public Editable getText() { CharSequence t = super.getText(); if (!(t instanceof Editable)) { setText(t, BufferType.EDITABLE); t = super.getText(); } return (Editable) t; }
    public void setSelection(int start, int stop) { setSelectionInternal(start, stop); }
    public void setSelection(int index) { setSelectionInternal(index, index); }
    public void selectAll() { setSelectionInternal(0, length()); }
    public void extendSelection(int index) { setSelectionInternal(getSelectionStart(), index); }
    @Override public CharSequence getAccessibilityClassName() { return EditText.class.getName(); }
}
