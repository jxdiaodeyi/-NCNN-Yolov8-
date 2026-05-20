QT       += core gui multimedia multimediawidgets sql charts

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++11

# 引入 Android JNI 附加库 (兼容 Qt5)
lessThan(QT_MAJOR_VERSION, 6): QT += androidextras

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS

# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    #facedetector.cpp \
    androidmediapicker.cpp \
    databasemanager.cpp \
    facenet.cpp \
    main.cpp \
    mainwindow.cpp \
    myvideosurface.cpp \
    pfld.cpp \
    yolo.cpp

HEADERS += \
    #facedetector.h \
    androidmediapicker.h \
    databasemanager.h \
    facenet.h \
    mainwindow.h \
    myvideosurface.h \
    pfld.h \
    yolo.h

FORMS += \
    mainwindow.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target


# =========================================================================
# 现代版 OpenCV + NCNN 配置
# =========================================================================

# 1. 强制提升 NDK 编译版本到 Android 7.0 (API 24)
ANDROID_NDK_PLATFORM = android-24

OPENCV_PATH = D:/work/BiShe/env/OpenCV-android-sdk
#NCNN_PATH   = D:/work/BiShe/env/ncnn-20211208-android-vulkan
NCNN_PATH   = D:/work/BiShe/env/ncnn-20240410-android-vulkan
android {
    # 无视所有 UI 设置，强制只打包 64 位 (arm64-v8a)！
    ANDROID_ABIS = arm64-v8a

    # 2. 动态匹配架构
    contains(ANDROID_TARGET_ARCH, arm64-v8a) {
        ARCH_DIR = arm64-v8a
    } else {
        ARCH_DIR = armeabi-v7a
    }

    # 3. OpenCV 配置
    INCLUDEPATH += $$OPENCV_PATH/sdk/native/jni/include
    LIBS += -L"$$OPENCV_PATH/sdk/native/libs/$$ARCH_DIR" \
            -lopencv_java4
    ANDROID_EXTRA_LIBS += $$OPENCV_PATH/sdk/native/libs/$$ARCH_DIR/libopencv_java4.so

    # 4. NCNN 配置
    INCLUDEPATH += D:/work/BiShe/env/ncnn-20240410-android-vulkan/arm64-v8a/include

    # 强制告诉链接器 Vulkan 库在 NDK 里的绝对物理路径
    LIBS += -L"D:/Work/BiShe/env/android-ndk/android-ndk-r21e/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/lib/aarch64-linux-android/24"

    # glslang 全家桶
    LIBS += -L"$$NCNN_PATH/$$ARCH_DIR/lib" \
            -lncnn \
            -lvulkan \
            -lglslang \
            -lMachineIndependent \
            -lOSDependent \
            -lOGLCompiler \
            -lGenericCodeGen \
            -lSPIRV

    QMAKE_LFLAGS += -fopenmp -static-openmp
    LIBS += -fopenmp -static-openmp

    # 5. 链接 Android 系统底层库
    LIBS += -landroid -llog
}

DISTFILES += \
    android/AndroidManifest.xml \
    android/build.gradle \
    android/gradle/wrapper/gradle-wrapper.jar \
    android/gradle/wrapper/gradle-wrapper.properties \
    android/gradlew \
    android/gradlew.bat \
    android/res/values/libs.xml

ANDROID_PACKAGE_SOURCE_DIR = $$PWD/android
