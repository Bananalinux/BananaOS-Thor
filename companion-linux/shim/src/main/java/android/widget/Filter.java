package android.widget;

public abstract class Filter {
    public interface FilterListener { void onFilterComplete(int count); }
    public static class FilterResults { public Object values; public int count; public FilterResults() {} }
    public Filter() {}
    protected abstract FilterResults performFiltering(CharSequence constraint);
    protected abstract void publishResults(CharSequence constraint, FilterResults results);
    public final void filter(CharSequence constraint) { publishResults(constraint, performFiltering(constraint)); }
}
