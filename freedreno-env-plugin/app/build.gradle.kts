plugins {
    id("com.android.application")
}
android {
    namespace = "org.pad7.freedrenoenv"
    compileSdk = 35
    defaultConfig {
        applicationId = "org.pad7.freedrenoenv"
        minSdk = 26
        targetSdk = 28
        versionCode = 1
        versionName = "1.0"
    }
    buildTypes {
        getByName("release") {
            isMinifyEnabled = false
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
