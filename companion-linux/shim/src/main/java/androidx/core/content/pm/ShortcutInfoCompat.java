package androidx.core.content.pm;

import android.content.Context;
import android.content.Intent;
import androidx.core.graphics.drawable.IconCompat;

/** Home-screen shortcuts: kept only so the companion compiles; ShortcutManagerCompat says they are unsupported. */
public class ShortcutInfoCompat {
    public static class Builder {
        public Builder(Context context, String id) {}
        public Builder setShortLabel(CharSequence s) { return this; }
        public Builder setLongLabel(CharSequence s) { return this; }
        public Builder setIcon(IconCompat icon) { return this; }
        public Builder setIntent(Intent intent) { return this; }
        public ShortcutInfoCompat build() { return new ShortcutInfoCompat(); }
    }
}
