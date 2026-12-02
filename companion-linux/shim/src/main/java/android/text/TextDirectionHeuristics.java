package android.text;

public class TextDirectionHeuristics {
    public static final TextDirectionHeuristic LTR = (cs, s, c) -> false, RTL = (cs, s, c) -> true, FIRSTSTRONG_LTR = (cs, s, c) -> false;
}
