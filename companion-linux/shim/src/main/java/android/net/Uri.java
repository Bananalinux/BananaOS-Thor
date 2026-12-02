package android.net;

import java.io.File;
import java.util.List;

/** android.net.Uri on java.net.URI (opaque strings kept as given). */
public abstract class Uri implements Comparable<Uri>, android.os.Parcelable {
    public static final Uri EMPTY = parse("");

    public Uri() {}
    public abstract String getScheme();
    public abstract String getPath();
    public abstract String getLastPathSegment();
    public abstract List<String> getPathSegments();
    public abstract String getHost();
    public abstract String getQuery();
    public abstract String getQueryParameter(String key);
    public abstract String getAuthority();
    public abstract String getFragment();
    public abstract int getPort();
    public abstract String getEncodedPath();

    public static Uri parse(String s) { return new StringUri(s); }
    public static Uri fromFile(File f) { return new StringUri("file://" + f.getAbsolutePath()); }
    public static String encode(String s) { return java.net.URLEncoder.encode(s, java.nio.charset.StandardCharsets.UTF_8).replace("+", "%20"); }
    public static String decode(String s) { return java.net.URLDecoder.decode(s, java.nio.charset.StandardCharsets.UTF_8); }
    public Builder buildUpon() { return new Builder(toString()); }

    @Override public int compareTo(Uri other) { return toString().compareTo(other.toString()); }
    @Override public boolean equals(Object o) { return o instanceof Uri u && u.toString().equals(toString()); }
    @Override public int hashCode() { return toString().hashCode(); }

    public static final class Builder {
        private final StringBuilder s;
        public Builder() { s = new StringBuilder(); }
        Builder(String base) { s = new StringBuilder(base); }
        public Builder scheme(String scheme) { s.insert(0, scheme + ":"); return this; }
        public Builder authority(String a) { s.append("//").append(a); return this; }
        public Builder path(String p) { s.append(p); return this; }
        public Builder appendPath(String p) { if (s.length() > 0 && s.charAt(s.length() - 1) != '/') s.append('/'); s.append(encode(p)); return this; }
        public Builder appendQueryParameter(String k, String v) { s.append(s.indexOf("?") < 0 ? '?' : '&').append(encode(k)).append('=').append(encode(v)); return this; }
        public Uri build() { return parse(s.toString()); }
    }

    static final class StringUri extends Uri {
        private final String s;
        private java.net.URI u;
        StringUri(String s) { this.s = s; try { u = new java.net.URI(s.replace(" ", "%20")); } catch (Exception e) { u = null; } }
        @Override public String getScheme() { return u != null ? u.getScheme() : (s.contains(":") ? s.substring(0, s.indexOf(':')) : null); }
        @Override public String getPath() { return u != null ? u.getPath() : null; }
        @Override public String getEncodedPath() { return u != null ? u.getRawPath() : null; }
        @Override public String getLastPathSegment() { List<String> l = getPathSegments(); return l.isEmpty() ? null : l.get(l.size() - 1); }
        @Override public List<String> getPathSegments() {
            String p = getPath();
            if (p == null) return List.of();
            return java.util.Arrays.stream(p.split("/")).filter(x -> !x.isEmpty()).toList();
        }
        @Override public String getHost() { return u != null ? u.getHost() : null; }
        @Override public String getAuthority() { return u != null ? u.getAuthority() : null; }
        @Override public String getQuery() { return u != null ? u.getQuery() : null; }
        @Override public String getFragment() { return u != null ? u.getFragment() : null; }
        @Override public int getPort() { return u != null ? u.getPort() : -1; }
        @Override public String getQueryParameter(String key) {
            String q = u != null ? u.getRawQuery() : null;
            if (q == null) return null;
            for (String kv : q.split("&")) { int e = kv.indexOf('='); String k = decode(e < 0 ? kv : kv.substring(0, e)); if (k.equals(key)) return e < 0 ? "" : decode(kv.substring(e + 1)); }
            return null;
        }
        @Override public String toString() { return s; }
    }
}
