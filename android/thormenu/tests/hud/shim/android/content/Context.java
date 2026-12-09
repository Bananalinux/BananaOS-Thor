// Host stand-in (tests/hud only, never packaged): just enough of the Android class for HudView, drawn with Java2D,
// so its onDraw runs unchanged on the host (the renders and the allocation check). g == null: nothing is drawn.
package android.content;
public class Context { }
