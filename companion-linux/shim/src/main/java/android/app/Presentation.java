package android.app;

import android.content.Context;
import android.view.Display;

/** A dialog on another display: on Linux the companion owns one display, so a presentation shows where it is asked to. */
public class Presentation extends Dialog {
    private final Display display;
    public Presentation(Context outerContext, Display display) { this(outerContext, display, 0); }
    public Presentation(Context outerContext, Display display, int theme) { super(outerContext, theme); this.display = display; }
    public Display getDisplay() { return display; }
    @Override public Display displayFor() { return display; }
    public android.content.res.Resources getResources() { return getContext().getResources(); }
}
