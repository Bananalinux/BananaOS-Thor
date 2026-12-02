package android.content.res;

import android.util.DisplayMetrics;

public class Resources {
    public static class NotFoundException extends RuntimeException {
        public NotFoundException() {}
        public NotFoundException(String name) { super(name); }
    }
    public final class Theme {}

    private final DisplayMetrics metrics;
    private final Configuration config;
    private final AssetManager assets;

    public Resources(AssetManager assets, DisplayMetrics metrics, Configuration config) { this.assets = assets; this.metrics = metrics; this.config = config; }

    public static Resources getSystem() { return android.shim.AppContext.systemResources(); }
    public DisplayMetrics getDisplayMetrics() { return metrics; }
    public Configuration getConfiguration() { return config; }
    public final AssetManager getAssets() { return assets; }
    public String getString(int id) { throw new NotFoundException("String resource ID #0x" + Integer.toHexString(id)); }
    public CharSequence getText(int id) { return getString(id); }
    public int getIdentifier(String name, String defType, String defPackage) { return 0; }
    public int getDimensionPixelSize(int id) { throw new NotFoundException("Resource ID #0x" + Integer.toHexString(id)); }
    public void updateConfiguration(Configuration config, DisplayMetrics metrics) { if (config != null) this.config.setTo(config); if (metrics != null) this.metrics.setTo(metrics); }
    public final Theme newTheme() { return new Theme(); }
}
