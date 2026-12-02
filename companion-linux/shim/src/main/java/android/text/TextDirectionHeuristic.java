package android.text;

public interface TextDirectionHeuristic {
    boolean isRtl(CharSequence cs, int start, int count);
}
