package android.content;

public final class ComponentName implements Cloneable, Comparable<ComponentName>, android.os.Parcelable {
    private final String pkg, cls;
    public ComponentName(String pkg, String cls) { this.pkg = pkg; this.cls = cls; }
    public ComponentName(Context pkg, Class<?> cls) { this(pkg.getPackageName(), cls.getName()); }
    public String getPackageName() { return pkg; }
    public String getClassName() { return cls; }
    public String getShortClassName() { return cls.startsWith(pkg + ".") ? cls.substring(pkg.length()) : cls; }
    public String flattenToString() { return pkg + "/" + cls; }
    public String flattenToShortString() { return pkg + "/" + getShortClassName(); }
    @Override public int compareTo(ComponentName o) { int c = pkg.compareTo(o.pkg); return c != 0 ? c : cls.compareTo(o.cls); }
    @Override public boolean equals(Object o) { return o instanceof ComponentName c && pkg.equals(c.pkg) && cls.equals(c.cls); }
    @Override public int hashCode() { return pkg.hashCode() + cls.hashCode(); }
    @Override public ComponentName clone() { return new ComponentName(pkg, cls); }
    @Override public String toString() { return "ComponentInfo{" + pkg + "/" + cls + "}"; }
}
