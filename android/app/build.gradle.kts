plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// SDL2 is cloned (not vendored): its Java activity classes and its CMake project both come from it.
val sdlDir: File = rootProject.file("third_party/SDL2")

if (!sdlDir.resolve("CMakeLists.txt").exists()) {
    // Done while configuring so that the first Gradle sync already finds it: the native
    // configuration of the sync needs the sources before any task runs.
    val exitCode = ProcessBuilder("bash", rootProject.file("scripts/fetch-sdl.sh").absolutePath)
        .inheritIO()
        .start()
        .waitFor()
    check(exitCode == 0) { "scripts/fetch-sdl.sh failed (exit code $exitCode)" }
}

// What EmulationStation opens as ":/name": the resources folder of the repository, with the fonts
// of Nunito (android/fonts) in place of the ones the desktop builds carry. Android already has
// fonts for the other scripts, and those would add about 8 MB to the app.
val desktopFonts = listOf(
    "NotoSans-Condensed.ttf",
    "DroidSansFallbackFull.ttf",
    "PyeojinGothic-Medium.ttf",
    "Vazirmatn-Regular.ttf",
    "Rubik-Regular.ttf",
)
val bundledResources = layout.buildDirectory.dir("generated/rs-assets")

val syncResources = tasks.register<Sync>("syncResources") {
    from(rootProject.file("../resources")) {
        exclude(desktopFonts)
    }
    from(rootProject.file("fonts")) {
        include("*.ttf")
    }
    into(bundledResources.map { it.dir("resources") })
}

android {
    namespace = "org.retrobox.retrostation"
    compileSdk = 35

    defaultConfig {
        applicationId = "org.retrobox.retrostation"
        minSdk = 30 // Android 11
        targetSdk = 34
        versionCode = 1
        versionName = "0.1.0"

        ndk {
            // arm64-v8a: Switch (Tegra X1) and any current phone. x86_64: the emulator.
            abiFilters += listOf("arm64-v8a", "x86_64")
        }

        externalNativeBuild {
            cmake {
                arguments += listOf(
                    // Static: the NDK ships libc++_shared.so without 16 KB alignment before r28
                    "-DANDROID_STL=c++_static",
                    "-DSDL2_SOURCE_DIR=${sdlDir.absolutePath}",
                )
                cppFlags += "-std=c++17"
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    sourceSets {
        getByName("main") {
            java.srcDir(sdlDir.resolve("android-project/app/src/main/java"))
            // A File, not the Provider: the Android source set does not take providers. The task
            // dependency is the one on preBuild at the end of this file.
            assets.srcDir(bundledResources.get().asFile)
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }
}

// The assets are copied before anything else is built
tasks.named("preBuild") {
    dependsOn(syncResources)
}
