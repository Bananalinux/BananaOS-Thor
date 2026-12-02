// The Linux launcher seam: runs DS-Forever's CompanionHost in one window on the bottom screen (SDL3 through LWJGL, Skia on GL),
// with the game input (InputSink) going to the game's X display through XTest. See README.md "Launching".
import org.jetbrains.kotlin.gradle.dsl.JvmTarget
plugins { kotlin("jvm"); application }
java { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
kotlin { compilerOptions { jvmTarget.set(JvmTarget.JVM_17) } }
val lwjgl = "3.4.3"
val natives = listOf("natives-linux", "natives-linux-arm64")
dependencies {
    implementation(project(":companion"))
    implementation(project(":shim"))
    implementation("org.lwjgl:lwjgl:$lwjgl")
    implementation("org.lwjgl:lwjgl-sdl:$lwjgl")
    for (n in natives) { runtimeOnly("org.lwjgl:lwjgl:$lwjgl:$n"); runtimeOnly("org.lwjgl:lwjgl-sdl:$lwjgl:$n") }
    implementation("net.java.dev.jna:jna:5.17.0")
    testImplementation("junit:junit:4.13.2")
}
application {
    mainClass.set("dsf.host.MainKt")
    applicationName = "dsf-companion"
    applicationDefaultJvmArgs = listOf("-Xmx320m", "-XX:+UseSerialGC", "-XX:TieredStopAtLevel=1", "-Dfile.encoding=UTF-8")
}
tasks.test {
    systemProperty("dsf.fonts", rootProject.file("fonts").path)
    systemProperty("dsf.assets", rootProject.file("upstream/companion/app/src/main/assets").path)
}
