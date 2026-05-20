#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QImage>
#include <QCamera>
#include <opencv2/opencv.hpp>
#include <map>
#include <vector>
#include <QMessageBox>
#include "yolo.h"
#include "facenet.h"
#include "androidmediapicker.h"
#include "myvideosurface.h"
#include "pfld.h"
#include "databasemanager.h"
#include <QPropertyAnimation>

#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QPieSeries>
#include <QtCharts/QChart>
#include <QtCharts/QBarCategoryAxis>
#include <QtCharts/QValueAxis>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

QT_CHARTS_USE_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void on_btnGallery_clicked();
    void on_btnCamera_clicked();
    void on_btnDetect_clicked();
    void on_btnRegister_clicked(); // 新增的注册按钮

    void onImagePicked(const QString &path);
    void processVideoFrame(const QVideoFrame &frame);

    void on_btnRegBack_clicked();

    void on_btnRegGallery_clicked();

    void on_btnRegCamera_clicked();

    void on_btnRegConfirm_clicked();

    void on_btnDashboard_clicked();

    void on_btnNavMgmt_clicked();

    void on_btnNavStats_clicked();

    void on_btnMenu_clicked();

    void on_btnExitBackend_clicked();

    void on_btnPrevPage_clicked();

    void on_btnNextPage_clicked();

private:
    Ui::MainWindow *ui;

    // AI 模型
    Yolo *yolov8;
    FaceNet *face_recognize_net;
    PfldNet *pfld_net;

    // 底层硬件接口
    AndroidMediaPicker *mediaPicker;
    QCamera *camera;
    MyVideoSurface *mySurface;

    DatabaseManager *dbManager;
    cv::Mat current_register_face;
    std::map<QString, qint64> last_checkin_time;

    cv::Mat currentImage;
    cv::Mat alignFace(const cv::Mat& original_image, const std::vector<cv::Point2f>& absolute_landmarks);

    // 状态控制开关
    bool isCameraRunning;
    bool isLiveDetecting;
    bool isRegistering;

    // ⭐ 完美修正：独立多实例底库映射表
    // Key(姓名) -> Value(严格包含3个128维特征向量的容器)
    std::map<QString, std::vector<std::vector<float>>> face_database;

    // ⭐ 清理冗余：仅保留唯一一份多姿态采集缓存队列，彻底删除重复声明和废弃变量
    std::vector<std::vector<float>> multi_pose_cache;

    // 缓存结果结构体
    struct DetectionResult {
        cv::Rect rect;
        QString name;
        float score;
    };
    std::vector<DetectionResult> last_results;

    // 核心函数
    QImage MatToQImage(const cv::Mat& mat);
    void displayImage(const cv::Mat& mat);
    void recognizeAndDraw(cv::Mat& image); // 统一的检测、识别与画框流水线

    void loadDashboardData();

    QChartView *lineChartView;
    QLineSeries *lineSeries;
    QBarCategoryAxis *axisX;
    QValueAxis *axisY;

    QChartView *pieChartView;
    QPieSeries *pieSeries;

    //初始化和刷新图表
    void setupDashboardCharts();
    void refreshDashboardStats();

    int currentPage = 1;
    const int itemsPerPage = 10;
    int totalPages=1;
    QString currentSearchFilter = "";

    void setupUserTable();      // 初始化表格样式
    void refreshUserTable();    // 核心：从数据库刷数据到表格

};

#endif // MAINWINDOW_H
