//main.cpp

#include "mainwindow.h"
#include <QApplication>
#include <QFile>

int main(int argc, char *argv[])
{
    // 适配高分屏（对于现代 Android 手机很重要）
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);

    QApplication a(argc, argv);



    // 启动主窗口
    MainWindow w;
    w.show();

    // 进入 Qt 的事件循环（这一步会卡住程序，不让它退出，直到你手动关掉 App）
    return a.exec();
}
