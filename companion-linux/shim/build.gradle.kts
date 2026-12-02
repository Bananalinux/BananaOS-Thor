// The Android-on-Skia shim: the part of the Android framework DS-Forever's companion uses (api-used.txt), on Skiko (Skia for the JVM).
// src/main/java: implemented by hand. src/gen/java: apiscan's skeletons for the rest (their bodies throw "shim: not implemented").
plugins { `java-library` }
java { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
sourceSets["main"].java.srcDirs("src/main/java", "src/androidx/java", "src/libcore/java", "src/gen/java")   // libcore: Android's own org.json
val skiko = "0.9.37.4"   // a version also used by Compose Multiplatform 1.8 (Skia m132)
val os = System.getProperty("os.name").lowercase()
val arch = System.getProperty("os.arch").let { if (it == "aarch64" || it == "arm64") "arm64" else "x64" }
val skikoTarget = (findProperty("skikoTarget") as String?) ?: "${if (os.contains("mac")) "macos" else "linux"}-$arch"
dependencies {
    api("org.jetbrains.skiko:skiko-awt:$skiko")
    runtimeOnly("org.jetbrains.skiko:skiko-awt-runtime-$skikoTarget:$skiko")
    compileOnly("org.jetbrains.kotlin:kotlin-stdlib:2.1.21")
}
tasks.withType<JavaCompile>().configureEach { options.encoding = "UTF-8"; options.compilerArgs.add("-Xlint:-options") }
