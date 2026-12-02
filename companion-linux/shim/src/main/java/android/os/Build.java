package android.os;

/**
 * android.os.Build as DS-Forever sees the AYN Thor (Android 13, API 33 on the Thor; tests run with sdk 34 under Robolectric):
 * -Ddsf.sdk overrides SDK_INT. The device strings name the Linux port so nothing mistakes it for a phone.
 */
public class Build {
    public static final String UNKNOWN = "unknown";
    public static final String BOARD, BRAND, DEVICE, DISPLAY, FINGERPRINT, HARDWARE, MANUFACTURER, MODEL, PRODUCT, SOC_MANUFACTURER, SOC_MODEL, TAGS, TYPE, ID, HOST, USER;
    public static final String[] SUPPORTED_ABIS, SUPPORTED_64_BIT_ABIS, SUPPORTED_32_BIT_ABIS;
    public static final long TIME;
    static {
        String arch = System.getProperty("os.arch");
        boolean arm = "aarch64".equals(arch) || "arm64".equals(arch);
        BOARD = System.getProperty("dsf.build.board", "linux");
        BRAND = "BananaOS";
        DEVICE = System.getProperty("dsf.build.device", "linux");
        DISPLAY = "dsf-companion-linux";
        FINGERPRINT = "BananaOS/linux/linux:14/dsf-companion-linux:user/release-keys";
        HARDWARE = System.getProperty("dsf.build.hardware", "linux");
        MANUFACTURER = System.getProperty("dsf.build.manufacturer", "AYN");
        MODEL = System.getProperty("dsf.build.model", "AYN Thor (Linux)");
        PRODUCT = "linux";
        SOC_MANUFACTURER = arm ? "QTI" : UNKNOWN;
        SOC_MODEL = arm ? "SM8550" : UNKNOWN;
        TAGS = "release-keys"; TYPE = "user"; ID = "dsf"; HOST = "localhost"; USER = "dsf";
        SUPPORTED_ABIS = arm ? new String[]{"arm64-v8a"} : new String[]{"x86_64"};
        SUPPORTED_64_BIT_ABIS = SUPPORTED_ABIS;
        SUPPORTED_32_BIT_ABIS = new String[0];
        TIME = 0L;
    }
    public Build() {}
    public static String getSerial() { return UNKNOWN; }

    public static class VERSION {
        public static final int SDK_INT;
        public static final String RELEASE, SECURITY_PATCH, CODENAME, INCREMENTAL;
        public static final int PREVIEW_SDK_INT;
        static {
            SDK_INT = Integer.getInteger("dsf.sdk", 34);
            RELEASE = SDK_INT >= 34 ? "14" : SDK_INT >= 33 ? "13" : "12";
            SECURITY_PATCH = "2026-11-01"; CODENAME = "REL"; INCREMENTAL = "dsf"; PREVIEW_SDK_INT = 0;
        }
        public VERSION() {}
    }

    public static class VERSION_CODES {
        public static final int CUR_DEVELOPMENT = 10000, BASE = 1, KITKAT = 19, LOLLIPOP = 21, M = 23, N = 24, N_MR1 = 25, O = 26, O_MR1 = 27, P = 28, Q = 29,
            R = 30, S = 31, S_V2 = 32, TIRAMISU = 33, UPSIDE_DOWN_CAKE = 34, VANILLA_ICE_CREAM = 35, BAKLAVA = 36;
        public VERSION_CODES() {}
    }
}
