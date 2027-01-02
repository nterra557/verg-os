plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.plugin.compose")
}

android {
    namespace = "org.vergos.link"
    compileSdk = 37
    buildToolsVersion = "37.0.0"

    defaultConfig {
        applicationId = "org.vergos.link"
        minSdk = 30
        targetSdk = 36
        versionCode = 9
        versionName = "0.1.8-alpha"
    }

    // Android only updates an app signed with the same key, so the release
    // key lives outside the repo and has to be kept.
    val store = providers.gradleProperty("VERGOS_STORE_FILE").orNull
    signingConfigs {
        if (store != null) create("vergos") {
            storeFile = file(store)
            storePassword = providers.gradleProperty("VERGOS_STORE_PASSWORD").get()
            keyAlias = providers.gradleProperty("VERGOS_KEY_ALIAS").get()
            keyPassword = providers.gradleProperty("VERGOS_KEY_PASSWORD").get()
        }
    }

    buildTypes {
        debug {
            applicationIdSuffix = ".debug"
        }
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            signingConfig = signingConfigs.findByName("vergos") ?: signingConfigs.getByName("debug")
        }
    }

    buildFeatures { compose = true }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    packaging {
        resources.excludes += listOf("/META-INF/{AL2.0,LGPL2.1}", "/META-INF/versions/**", "/META-INF/LICENSE.md", "/META-INF/NOTICE.md", "/META-INF/*.kotlin_module", "/org/bouncycastle/**")
    }
}

kotlin { jvmToolchain(17) }

dependencies {
    implementation(project(":link"))
    implementation(platform("androidx.compose:compose-bom:2024.12.01"))
    implementation("androidx.compose.foundation:foundation")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.activity:activity-compose:1.9.3")
}
