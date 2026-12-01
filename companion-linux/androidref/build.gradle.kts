// The companion compiled against the real android.jar, only so apiscan can list exactly which Android API it uses.
import org.jetbrains.kotlin.gradle.dsl.JvmTarget
plugins { kotlin("jvm") }
val up = rootProject.file("upstream")
val androidJar = files(providers.gradleProperty("androidJar").get())
java { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
kotlin { compilerOptions { jvmTarget.set(JvmTarget.JVM_17) } }
val mainDirs = listOf("$up/companion/app/src/main/java", "$up/dsforever/src/main/java", rootProject.file("companion/src/buildconfig").path,
    rootProject.file("shim/src/main/java/androidx").parentFile.path)
sourceSets["main"].java.setSrcDirs(mainDirs); sourceSets["main"].java.include("com/**", "androidx/**")
sourceSets["main"].kotlin.setSrcDirs(mainDirs)
sourceSets["test"].java.setSrcDirs(listOf("$up/app/src/test/java"))
sourceSets["test"].kotlin.setSrcDirs(listOf("$up/app/src/test/java"))
sourceSets["test"].java.include("com/jrees/**"); sourceSets["test"].kotlin.include("com/jrees/**")
val dsfTest by sourceSets.creating {
    java.setSrcDirs(listOf("$up/dsforever/src/test/java")); kotlin.setSrcDirs(listOf("$up/dsforever/src/test/java"))
    compileClasspath += sourceSets["main"].output + configurations["testCompileClasspath"]
}
dependencies {
    compileOnly(androidJar)
    implementation("org.json:json:20231013")
    testCompileOnly(androidJar)
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.robolectric:robolectric:4.14")
    testImplementation("org.mockito:mockito-core:5.14.2")
    testImplementation("org.mockito.kotlin:mockito-kotlin:5.3.1")
    testImplementation("io.mockk:mockk:1.13.5")
    testImplementation("com.squareup.okhttp3:mockwebserver:5.1.0")
    testImplementation("com.github.luben:zstd-jni:1.5.7-5")
}
kotlin.target.compilations["dsfTest"].associateWith(kotlin.target.compilations["main"])
