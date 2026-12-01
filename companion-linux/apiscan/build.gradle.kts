// Lists exactly which Android API the companion (and its tests) use, from the class files of :androidref, and writes the shim's
// generated skeletons (shim/src/gen/java) for every used class that shim/src/main/java does not implement by hand.
plugins { application; java }
java { sourceCompatibility = JavaVersion.VERSION_17; targetCompatibility = JavaVersion.VERSION_17 }
dependencies { implementation("org.ow2.asm:asm:9.7.1"); implementation("org.ow2.asm:asm-tree:9.7.1") }
application { mainClass.set("dsf.apiscan.ApiScan") }
