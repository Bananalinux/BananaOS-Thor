package org.bananaos.launcher;

import java.text.Collator;
import java.util.Comparator;

/**
 * The decisions Apps and Switcher make that need no Android: which tasks the switcher hides, how its rows and the app
 * list are ordered, what startActivityFromRecents' result means. Plain Java so the host tests (tests/java) cover them.
 */
final class TaskRules {
    private TaskRules() {}

    static final String SELF = "org.bananaos.launcher";
    static final String THORMENU = "org.bananaos.thormenu";
    static final String SYSTEMUI = "com.android.systemui";
    /** Settings' boot-time HOME stand-in: hidden by its class, not its package (Settings itself is a normal task) */
    static final String FALLBACK_HOME = "com.android.settings.FallbackHome";

    // WindowConfiguration.ACTIVITY_TYPE_* (frameworks/base core/java/android/app/WindowConfiguration.java)
    static final int TYPE_UNDEFINED = 0, TYPE_STANDARD = 1;

    /**
     * true: the switcher does not show this task. pkg/cls: the task's base component (null when the task has no base
     * intent); homePkg: the package HOME resolves to now (may be null); topType: TaskInfo.topActivityType, or
     * TYPE_UNDEFINED when unknown (home, recents, assistant and dream tasks are hidden).
     */
    static boolean hide(String pkg, String cls, String homePkg, int topType) {
        if (pkg == null || pkg.isEmpty()) return true;
        if (pkg.equals(SELF) || pkg.equals(THORMENU) || pkg.equals(SYSTEMUI)) return true;
        if (homePkg != null && pkg.equals(homePkg)) return true;
        if (FALLBACK_HOME.equals(cls)) return true;
        return topType != TYPE_UNDEFINED && topType != TYPE_STANDARD;
    }

    /** newest first; equal times keep their order (List.sort is stable) */
    static int newestFirst(long a, long b) { return Long.compare(b, a); }

    /** ActivityManager.START_*: >= 0 is a start (0 success, 2 task to front, 3 delivered to top), < 0 an error */
    static boolean started(int startResult) { return startResult >= 0; }

    /**
     * The app list's order over {label, package, activity} rows: by label as the current locale sorts it (case is
     * ignored, accents count second), then package, then class, so the order is total and stable.
     */
    static Comparator<String[]> labelOrder() {
        final Collator c = Collator.getInstance();
        c.setStrength(Collator.SECONDARY);
        return (a, b) -> {
            int r = c.compare(a[0] == null ? "" : a[0], b[0] == null ? "" : b[0]);
            if (r != 0) return r;
            r = a[1].compareTo(b[1]);
            return r != 0 ? r : a[2].compareTo(b[2]);
        };
    }
}
