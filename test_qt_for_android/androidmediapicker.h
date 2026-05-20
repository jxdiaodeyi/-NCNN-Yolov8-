//androidmediapicker.h

#ifndef ANDROIDMEDIAPICKER_H
#define ANDROIDMEDIAPICKER_H

#include <QObject>
#include <QString>

class AndroidMediaPicker : public QObject
{
    Q_OBJECT
public:
    explicit AndroidMediaPicker(QObject *parent = nullptr);

    // 获取单例对象（用于在 C++ 的全局 JNI 回调中触发信号）
    static AndroidMediaPicker* getInstance();

    // 两个公共接口，供 MainWindow 调用
    void openGallery();
    void openCamera();

signals:
    // 当相册或相机成功返回图片路径时，发射这个信号
    void imagePathSelected(const QString &path);

private:
    static AndroidMediaPicker* m_instance;
};

#endif // ANDROIDMEDIAPICKER_H
