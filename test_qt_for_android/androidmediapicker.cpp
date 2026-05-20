//androidmediapicker.cpp

#include "androidmediapicker.h"
#include <QDebug>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    #include <QtAndroid>
    #include <QAndroidJniObject>
#endif

// 初始化静态指针
AndroidMediaPicker* AndroidMediaPicker::m_instance = nullptr;

AndroidMediaPicker::AndroidMediaPicker(QObject *parent) : QObject(parent)
{
    m_instance = this;
}

AndroidMediaPicker* AndroidMediaPicker::getInstance()
{
    return m_instance;
}

void AndroidMediaPicker::openGallery()
{
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>("com/amin/QtAndroidGallery/QtAndroidGallery", "openAnImage", "()V");
#else
    qDebug() << "非 Android 环境，无法打开相册";
#endif
}

void AndroidMediaPicker::openCamera()
{
#ifdef Q_OS_ANDROID
    QAndroidJniObject::callStaticMethod<void>("com/amin/QtAndroidGallery/QtAndroidGallery", "captureAnImage", "()V");
#else
    qDebug() << "非 Android 环境，无法打开相机";
#endif
}

// ==========================================
// 全局 JNI 回调：接收 Java 传回的路径
// ==========================================
#ifdef __cplusplus
extern "C" {
#endif

JNIEXPORT void JNICALL Java_com_amin_QtAndroidGallery_QtAndroidGallery_fileSelected(JNIEnv *env, jobject obj, jstring results)
{
    Q_UNUSED(obj);
    const char *nativeString = env->GetStringUTFChars(results, 0);
    QString path = QString(nativeString);
    env->ReleaseStringUTFChars(results, nativeString);

    qDebug() << "AndroidMediaPicker 接收到 Java 图片路径:" << path;

    // 通过单例对象，将路径作为“信号”发射出去
    if (AndroidMediaPicker::getInstance()) {
        emit AndroidMediaPicker::getInstance()->imagePathSelected(path);
    }
}

#ifdef __cplusplus
}
#endif
