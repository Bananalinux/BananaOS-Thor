// DS-Forever's companion on a desktop JVM (an unofficial Linux port). Upstream sources come from ./upstream (fetch-upstream.sh).
pluginManagement { repositories { mavenCentral(); gradlePluginPortal() } }
// Maven Central rate-limits (429) at times: Google's mirror of it is asked first
dependencyResolutionManagement { repositories { maven("https://maven-central.storage-download.googleapis.com/maven2/"); mavenCentral(); google() } }
rootProject.name = "dsf-companion-linux"
include(":shim", ":companion", ":robolectric-compat", ":host", ":apiscan")
// only for regenerating the shim's API list (needs an Android SDK's android.jar: -PandroidJar=...)
if (providers.gradleProperty("androidJar").isPresent) include(":androidref")
