package org.robolectric;

import android.app.Application;
import android.os.Looper;
import android.shim.AppContext;
import android.shim.Clock;
import android.shim.Env;
import android.shim.Prefs;
import android.view.Choreographer;
import org.junit.runner.notification.RunNotifier;
import org.junit.runners.BlockJUnit4ClassRunner;
import org.junit.runners.model.FrameworkMethod;
import org.junit.runners.model.InitializationError;
import org.junit.runners.model.Statement;
import org.robolectric.annotation.Config;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.Comparator;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Robolectric's runner, hosting upstream's tests on the shim instead of android-all: before each test a fresh Application
 * (new private storage, new SharedPreferences) on a display made from @Config's qualifiers (Robolectric's default:
 * w320dp-h470dp mdpi), the manual clock at 100 ms, an empty main looper on the test thread, frames 1 ms after posting.
 */
public class RobolectricTestRunner extends BlockJUnit4ClassRunner {
    static volatile String currentQualifiers = "";

    public RobolectricTestRunner(Class<?> testClass) throws InitializationError { super(testClass); }

    @Override protected Statement methodBlock(FrameworkMethod method) {
        // the app first: JUnit makes the test object inside methodBlock, and field initializers read the Application
        // (private val ctx = RuntimeEnvironment.getApplication()), as under Robolectric
        File dir;
        try { dir = setUp(method); } catch (IOException e) { throw new java.io.UncheckedIOException(e); }
        Statement inner;
        try { inner = super.methodBlock(method); }
        catch (RuntimeException | Error e) { try { tearDown(dir); } catch (IOException ignored) { } throw e; }
        return new Statement() {
            @Override public void evaluate() throws Throwable {
                try { inner.evaluate(); }
                finally { tearDown(dir); }
            }
        };
    }

    @Override protected void runChild(FrameworkMethod method, RunNotifier notifier) { super.runChild(method, notifier); }

    private Config config(FrameworkMethod method) {
        Config m = method.getAnnotation(Config.class);
        if (m != null && !m.qualifiers().isEmpty()) return m;
        Config c = getTestClass().getJavaClass().getAnnotation(Config.class);
        return c != null ? c : m;
    }

    /** the display a qualifier string describes: [width px, height px, density] */
    static float[] display(String qualifiers) {
        float dpi = 160f;
        int wdp = 320, hdp = 470;
        for (String q : qualifiers.split("-")) {
            Matcher w = Pattern.compile("w(\\d+)dp").matcher(q), h = Pattern.compile("h(\\d+)dp").matcher(q), d = Pattern.compile("(\\d+)dpi").matcher(q);
            if (w.matches()) wdp = Integer.parseInt(w.group(1));
            else if (h.matches()) hdp = Integer.parseInt(h.group(1));
            else if (d.matches()) dpi = Integer.parseInt(d.group(1));
            else switch (q) {
                case "ldpi" -> dpi = 120; case "mdpi" -> dpi = 160; case "tvdpi" -> dpi = 213; case "hdpi" -> dpi = 240;
                case "xhdpi" -> dpi = 320; case "xxhdpi" -> dpi = 480; case "xxxhdpi" -> dpi = 640; default -> { }
            }
        }
        float density = dpi / 160f;
        return new float[]{Math.round(wdp * density), Math.round(hdp * density), density};
    }

    private File setUp(FrameworkMethod method) throws IOException {
        Config c = config(method);
        currentQualifiers = c == null ? "" : c.qualifiers();
        float[] d = display(currentQualifiers);
        Clock.useManual(100);
        Looper.resetMainLooperForTest();
        Choreographer.resetForTest();
        org.robolectric.shadows.ShadowChoreographer.reset();
        android.animation.ValueAnimator.robolectricRepeats = true;   // ShadowValueAnimator: an INFINITE animator repeats once
        android.animation.ValueAnimator.setDurationScale(1f);
        Prefs.reset();
        File dir = Files.createTempDirectory("robolectric-compat").toFile();
        Env.setDataDir(dir);
        AppContext ctx = new AppContext(dir, Env.assetsDir(), (int) d[0], (int) d[1], d[2]);
        Application app = new Application();
        app.attach(ctx);
        ctx.setApplication(app);
        RuntimeEnvironment.application = app;
        app.onCreate();
        return dir;
    }

    private void tearDown(File dir) throws IOException {
        RuntimeEnvironment.application = null;
        Env.setDataDir(null);
        try (var w = Files.walk(dir.toPath())) { w.sorted(Comparator.reverseOrder()).forEach(p -> p.toFile().delete()); }
    }
}
