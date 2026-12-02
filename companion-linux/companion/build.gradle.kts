// DS-Forever's companion, built unchanged from ./upstream (the pinned commit) against the shim instead of android.jar.
//   main:    companion/app/src/main/java (every file, as dsforever's syncShared takes them but MainActivity) + dsforever/src/main/java
//   test:    dsforever/src/test/java   (upstream's plain-JVM suite)
//   appTest: app/src/test/java/com/jrees (the Robolectric suite, incl. the *ShotsTest renders) on :robolectric-compat
import org.jetbrains.kotlin.gradle.dsl.JvmTarget
plugins { kotlin("jvm") }
val up = rootProject.file("upstream")
java { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
kotlin { compilerOptions { jvmTarget.set(JvmTarget.JVM_17); suppressWarnings.set(true) } }
val companionSrc = "$up/companion/app/src/main/java"
sourceSets["main"].apply {
    java.setSrcDirs(listOf("$up/dsforever/src/main/java"))
    kotlin.setSrcDirs(listOf(companionSrc, "$up/dsforever/src/main/java", "src/buildconfig"))
    kotlin.exclude("com/jrees/wowcompanion/MainActivity.kt")
    resources.setSrcDirs(emptyList<String>())
}
sourceSets["test"].apply {
    java.setSrcDirs(listOf("$up/dsforever/src/test/java")); kotlin.setSrcDirs(listOf("$up/dsforever/src/test/java"))
    resources.setSrcDirs(listOf("$up/dsforever/src/test/resources"))
}
val appTest by sourceSets.creating {
    java.setSrcDirs(listOf("$up/app/src/test/java")); kotlin.setSrcDirs(listOf("$up/app/src/test/java"))
    java.include("com/jrees/**"); kotlin.include("com/jrees/**")
    for (f in file("excluded-tests.txt").readLines().map { it.trim() }.filter { it.isNotEmpty() && !it.startsWith("#") }) kotlin.exclude("**/$f")
    resources.setSrcDirs(listOf("$up/app/src/test/resources"))
    compileClasspath += sourceSets["main"].output
    runtimeClasspath += sourceSets["main"].output
}
kotlin.target.compilations["appTest"].associateWith(kotlin.target.compilations["main"])
configurations["appTestImplementation"].extendsFrom(configurations["testImplementation"])
configurations["appTestRuntimeOnly"].extendsFrom(configurations["testRuntimeOnly"])
dependencies {
    implementation(project(":shim"))
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.mockito:mockito-core:5.14.2")
    testImplementation("org.mockito.kotlin:mockito-kotlin:5.3.1")
    testImplementation("io.mockk:mockk:1.13.5")
    testImplementation("com.squareup.okhttp3:mockwebserver:5.1.0")
    testImplementation("com.github.luben:zstd-jni:1.5.7-5")
    "appTestImplementation"(project(":robolectric-compat"))
}
tasks.test { workingDir = file("$up/dsforever"); jvmArgs("-XX:ErrorFile=${layout.buildDirectory.get().asFile}/hs_err_pid%p.log"); systemProperty("dsf.fonts", rootProject.file("fonts").path); maxHeapSize = "4g"; testLogging { events("failed"); exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.SHORT } }

// upstream's Robolectric suite (app/src/test) on robolectric-compat + the shim, run as upstream runs it (from app/)
val appTestTask = tasks.register<Test>("appTest") {
    description = "upstream's Robolectric tests (incl. the *ShotsTest renders) on the shim"
    group = "verification"
    testClassesDirs = sourceSets["appTest"].output.classesDirs
    classpath = sourceSets["appTest"].runtimeClasspath
    workingDir = file("$up/app")
    systemProperty("dsf.fonts", rootProject.file("fonts").path)
    systemProperty("dsf.assets", "$up/companion/app/src/main/assets")
    systemProperty("dsf.log", "W")
    for (k in listOf("dsf.text.draw", "dsf.text.hinting")) (findProperty(k) as String?)?.let { systemProperty(k, it) }   // -Pdsf.text.draw=floor etc.
    jvmArgs("-XX:ErrorFile=${layout.buildDirectory.get().asFile}/hs_err_pid%p.log")   // a JVM crash log never lands in upstream/
    // Skia's native memory goes only when the heap's cleaners run: a small heap collects often, and a fresh JVM every 10 classes
    // lets the rest go (single-JVM runs with a 3 GB heap were ended by the OOM killer)
    forkEvery = (findProperty("forkEvery") as String?)?.toLong() ?: 10L   // -PforkEvery=0: one JVM (to chase order-dependent tests)
    maxHeapSize = "1536m"
    testLogging { events("failed"); exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.SHORT }
}
