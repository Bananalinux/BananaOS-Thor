package android.util;

/** android.util.Base64 with Android's flags on java.util.Base64. */
public class Base64 {
    public static final int DEFAULT = 0, NO_PADDING = 1, NO_WRAP = 2, CRLF = 4, URL_SAFE = 8, NO_CLOSE = 16;
    public Base64() {}

    public static byte[] decode(String str, int flags) { return decode(str.getBytes(java.nio.charset.StandardCharsets.US_ASCII), flags); }
    public static byte[] decode(byte[] input, int flags) { return decode(input, 0, input.length, flags); }
    public static byte[] decode(byte[] input, int offset, int len, int flags) {
        String s = new String(input, offset, len, java.nio.charset.StandardCharsets.US_ASCII).replaceAll("[\\s]", "");
        if ((flags & URL_SAFE) != 0) s = s.replace('-', '+').replace('_', '/');
        int pad = (4 - s.length() % 4) % 4;
        if (pad != 3) s = s + "==".substring(0, pad);
        try { return java.util.Base64.getDecoder().decode(s); }
        catch (IllegalArgumentException e) { throw new IllegalArgumentException("bad base-64"); }
    }
    public static String encodeToString(byte[] input, int flags) { return new String(encode(input, flags), java.nio.charset.StandardCharsets.US_ASCII); }
    public static String encodeToString(byte[] input, int offset, int len, int flags) { return new String(encode(input, offset, len, flags), java.nio.charset.StandardCharsets.US_ASCII); }
    public static byte[] encode(byte[] input, int flags) { return encode(input, 0, input.length, flags); }
    public static byte[] encode(byte[] input, int offset, int len, int flags) {
        byte[] slice = java.util.Arrays.copyOfRange(input, offset, offset + len);
        java.util.Base64.Encoder enc = (flags & URL_SAFE) != 0 ? java.util.Base64.getUrlEncoder() : java.util.Base64.getEncoder();
        if ((flags & NO_PADDING) != 0) enc = enc.withoutPadding();
        String s = enc.encodeToString(slice);
        if ((flags & NO_WRAP) == 0) {
            StringBuilder b = new StringBuilder();
            String nl = (flags & CRLF) != 0 ? "\r\n" : "\n";
            for (int i = 0; i < s.length(); i += 76) b.append(s, i, Math.min(s.length(), i + 76)).append(nl);
            s = b.toString();
        }
        return s.getBytes(java.nio.charset.StandardCharsets.US_ASCII);
    }
}
