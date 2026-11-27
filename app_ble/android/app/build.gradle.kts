plugins {
    id("com.android.application")
}

android {
    namespace = "com.doline.ble"
    compileSdk = 34

    defaultConfig {
        applicationId = "com.doline.ble"
        minSdk = 23
        targetSdk = 34
        versionCode = 1
        versionName = "1.0"
    }

    buildTypes {
        release {
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
            // Ky bang debug key de cai truc tiep len dien thoai
            signingConfig = signingConfigs.getByName("debug")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
