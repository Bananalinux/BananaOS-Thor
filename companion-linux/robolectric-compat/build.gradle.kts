// Robolectric's test-facing API (runner, RuntimeEnvironment, ShadowLooper, ShadowSystemClock, annotations) on the shim, so upstream's
// Robolectric tests run unchanged with the shim as their Android.
plugins { `java-library` }
java { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
dependencies { api(project(":shim")); api("junit:junit:4.13.2") }
