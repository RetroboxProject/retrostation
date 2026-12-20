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

// What the CI (and anyone) can set from the command line; the defaults are the ones for a local build:
//   -Prs.abis=armeabi-v7a        the ABIs to build, separated by commas (the default is the Switch and the emulator)
//   -Prs.versionName=0.3.1       the name of the version (the APK shows it)
//   -Prs.versionCode=1790000000  its number (the system installs only a higher one over another)
val rsAbis = providers.gradleProperty("rs.abis").map { value -> value.split(",").map { it.trim() }.filter { it.isNotEmpty() } }
    .orElse(listOf("arm64-v8a", "x86_64")).get()
val rsVersionName = providers.gradleProperty("rs.versionName").orElse("0.1.0").get()
val rsVersionCode = providers.gradleProperty("rs.versionCode").map { it.toInt() }.orElse(1).get()

// The signature of the release builds, from the environment (the CI puts it there; see CI.md). Without it
// the release APK is not signed, and Android does not install an APK that is not.
val rsKeystore: String? = providers.environmentVariable("RS_KEYSTORE").orNull

android {
    namespace = "org.retrobox.retrostation"
    compileSdk = 35

    // The one the project is built with: the CI installs exactly this
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "org.retrobox.retrostation"
        minSdk = 30 // Android 11
        targetSdk = 34
        versionCode = rsVersionCode
        versionName = rsVersionName

        ndk {
            // arm64-v8a: Switch (Tegra X1) and any current phone. armeabi-v7a: 32 bit systems (what Linux calls armhf).
            // x86_64: the emulator. The CI builds one ABI per APK (rs.abis).
            abiFilters += rsAbis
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

    signingConfigs {
        if (rsKeystore != null) {
            create("release") {
                storeFile = file(rsKeystore)
                storePassword = providers.environmentVariable("RS_KEYSTORE_PASSWORD").get()
                keyAlias = providers.environmentVariable("RS_KEY_ALIAS").get()
                keyPassword = providers.environmentVariable("RS_KEY_PASSWORD").get()
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            if (rsKeystore != null) {
                signingConfig = signingConfigs.getByName("release")
            }
        }
    }

    // A release build must not stop on a warning of lint: the CI makes it, and has nobody to look at the report
    lint {
        checkReleaseBuilds = false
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
