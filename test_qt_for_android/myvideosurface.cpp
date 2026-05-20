//myvideosurface.cpp

#include "myvideosurface.h"

MyVideoSurface::MyVideoSurface(QObject *parent) : QAbstractVideoSurface(parent) {}

QList<QVideoFrame::PixelFormat> MyVideoSurface::supportedPixelFormats(QAbstractVideoBuffer::HandleType type) const
{
    if (type != QAbstractVideoBuffer::NoHandle) {
        return QList<QVideoFrame::PixelFormat>();
    }
    // 告诉安卓系统：这些原生格式我都能接收
    return QList<QVideoFrame::PixelFormat>()
        << QVideoFrame::Format_NV21
        << QVideoFrame::Format_NV12
        << QVideoFrame::Format_YUV420P
        << QVideoFrame::Format_RGB32;
}

bool MyVideoSurface::present(const QVideoFrame &frame)
{
    if (frame.isValid()) {
        // 深拷贝一帧，立刻发射出去，不阻塞底层摄像头
        QVideoFrame cloneFrame(frame);
        emit frameReceived(cloneFrame);
        return true;
    }
    return false;
}
