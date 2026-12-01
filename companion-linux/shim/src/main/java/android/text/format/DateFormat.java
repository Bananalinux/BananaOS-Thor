package android.text.format;

import android.content.Context;

import java.text.SimpleDateFormat;
import java.util.Locale;

/** android.text.format.DateFormat: 12-hour unless 24-hour time is chosen (-Ddsf.time24=true / $DSF_TIME24=1), as Android's setting. */
public class DateFormat {
    public DateFormat() {}
    public static boolean is24HourFormat(Context context) {
        String p = System.getProperty("dsf.time24", System.getenv("DSF_TIME24"));
        return p != null && (p.equals("1") || p.equalsIgnoreCase("true"));
    }
    public static java.text.DateFormat getTimeFormat(Context context) { return new SimpleDateFormat(is24HourFormat(context) ? "H:mm" : "h:mm a", Locale.getDefault()); }
    public static java.text.DateFormat getDateFormat(Context context) { return java.text.DateFormat.getDateInstance(java.text.DateFormat.SHORT, Locale.getDefault()); }
    public static CharSequence format(CharSequence inFormat, long inTimeInMillis) { return new SimpleDateFormat(inFormat.toString(), Locale.getDefault()).format(new java.util.Date(inTimeInMillis)); }
    public static CharSequence format(CharSequence inFormat, java.util.Date inDate) { return new SimpleDateFormat(inFormat.toString(), Locale.getDefault()).format(inDate); }
    public static String getBestDateTimePattern(Locale locale, String skeleton) { return skeleton; }
}
