//myvideosurface.h

#ifndef MYVIDEOSURFACE_H
#define MYVIDEOSURFACE_H

#include <QAbstractVideoSurface>
#include <QVideoFrame>

class MyVideoSurface : public QAbstractVideoSurface
{
    Q_OBJECT
public:
    explicit MyVideoSurface(QObject *parent = nullptr);

    // 支持的底层视频帧格式
    QList<QVideoFrame::PixelFormat> supportedPixelFormats(QAbstractVideoBuffer::HandleType type = QAbstractVideoBuffer::NoHandle) const override;

    // 每一帧画面都会回调到这里
    bool present(const QVideoFrame &frame) override;

signals:
    // 将捕获的帧发射给 MainWindow
    void frameReceived(const QVideoFrame &frame);
};

#endif // MYVIDEOSURFACE_H
