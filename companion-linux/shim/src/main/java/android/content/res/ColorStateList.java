package android.content.res;

public class ColorStateList implements android.os.Parcelable {
    private final int[][] states;
    private final int[] colors;
    public ColorStateList(int[][] states, int[] colors) { this.states = states; this.colors = colors; }
    public static ColorStateList valueOf(int color) { return new ColorStateList(new int[][]{new int[0]}, new int[]{color}); }
    public int getDefaultColor() { return colors[0]; }
    public boolean isStateful() { return states.length > 1; }
    public int getColorForState(int[] stateSet, int defaultColor) {
        for (int i = 0; i < states.length; i++) {
            boolean all = true;
            for (int s : states[i]) { boolean found = false; if (stateSet != null) for (int t : stateSet) if (t == s) { found = true; break; } if (!found) { all = false; break; } }
            if (all) return colors[i];
        }
        return defaultColor;
    }
    public ColorStateList withAlpha(int alpha) {
        int[] c = colors.clone();
        for (int i = 0; i < c.length; i++) c[i] = (c[i] & 0xFFFFFF) | (alpha << 24);
        return new ColorStateList(states, c);
    }
}
