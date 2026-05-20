#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QDebug>
#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QCameraViewfinderSettings>
#include <cmath> // 引入数学库计算距离和角度
#include <QDateTime>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QCameraFocus>
#include <QCameraViewfinderSettings>
#include <QDate>
#include <QInputDialog> // 用于修改姓名
#include <QPainter>

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    #include <QtAndroid>
#endif

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , isCameraRunning(false)
    , isLiveDetecting(false)
    , isRegistering(false)
{
    // 1. 动态申请安卓权限
#ifdef Q_OS_ANDROID
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QStringList permissions;
    permissions << "android.permission.CAMERA"
                << "android.permission.WRITE_EXTERNAL_STORAGE"
                << "android.permission.READ_EXTERNAL_STORAGE";
    QtAndroid::requestPermissionsSync(permissions);
#endif
#endif

    ui->setupUi(this);

    // 2. 拷贝并加载 YOLOv8s 模型
    yolov8 = new Yolo();
    QString appDataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(appDataDir);
    QString yoloParam = appDataDir + "/yolov8s_mask.param";
    QString yoloBin = appDataDir + "/yolov8s_mask.bin";
    if (!QFile::exists(yoloParam)) { QFile::copy("assets:/model/yolov8s_mask.param", yoloParam); QFile::setPermissions(yoloParam, QFile::WriteOwner | QFile::ReadOwner); }
    if (!QFile::exists(yoloBin)) { QFile::copy("assets:/model/yolov8s_mask.bin", yoloBin); QFile::setPermissions(yoloBin, QFile::WriteOwner | QFile::ReadOwner); }
    yolov8->load(yoloParam.toStdString().c_str(), yoloBin.toStdString().c_str(), 640, new float[3]{0,0,0}, new float[3]{1/255.f,1/255.f,1/255.f}, false);

    // 3. 拷贝并加载 MobileFaceNet 模型 (强制改名防缓存)
    face_recognize_net = new FaceNet();
    QString faceParam = appDataDir + "/mobilefacenet_v3.param";
    QString faceBin = appDataDir + "/mobilefacenet_v3.bin";
    if (!QFile::exists(faceParam)) { QFile::copy("assets:/model/mobilefacenet.param", faceParam); QFile::setPermissions(faceParam, QFile::WriteOwner | QFile::ReadOwner); }
    if (!QFile::exists(faceBin)) { QFile::copy("assets:/model/mobilefacenet.bin", faceBin); QFile::setPermissions(faceBin, QFile::WriteOwner | QFile::ReadOwner); }
    face_recognize_net->load(faceParam.toStdString().c_str(), faceBin.toStdString().c_str());

    // 4. 加载 PFLD 模型
    pfld_net = new PfldNet();
    QString pfldParam = appDataDir + "/pfld-sim.param";
    QString pfldBin = appDataDir + "/pfld-sim.bin";
    if (!QFile::exists(pfldParam)) { QFile::copy("assets:/model/pfld-sim.param", pfldParam); QFile::setPermissions(pfldParam, QFile::WriteOwner | QFile::ReadOwner); }
    if (!QFile::exists(pfldBin)) { QFile::copy("assets:/model/pfld-sim.bin", pfldBin); QFile::setPermissions(pfldBin, QFile::WriteOwner | QFile::ReadOwner); }
    pfld_net->load(pfldParam.toStdString().c_str(), pfldBin.toStdString().c_str());

    // 5. 初始化硬件接口
    mediaPicker = new AndroidMediaPicker(this);
    connect(mediaPicker, &AndroidMediaPicker::imagePathSelected, this, &MainWindow::onImagePicked);

    camera = new QCamera(this);
    camera->load();
    QCameraFocus *focus = camera->focus();
        if (focus && focus->isAvailable()) {
            // 设置为连续对焦模式 (适合视频流和人脸追踪)
            focus->setFocusMode(QCameraFocus::ContinuousFocus);
        }
    QCameraViewfinderSettings settings = camera->viewfinderSettings();
    settings.setResolution(640, 480);
    camera->setViewfinderSettings(settings);
    mySurface = new MyVideoSurface(this);
    connect(mySurface, &MyVideoSurface::frameReceived, this, &MainWindow::processVideoFrame);
    camera->setViewfinder(mySurface);

    // ================= [初始化 SQLite 数据库] =================
        dbManager = new DatabaseManager();
        if (dbManager->initDatabase(appDataDir + "/face_attendance.db")) {

            //  临时调用：一键注入假数据！
            //dbManager->injectMockData();
            setupDashboardCharts(); // 搭建图表画布

            setupUserTable();

            face_database = dbManager->loadAllFaces();
            qDebug() << "数据库加载完成，当前总人数：" << face_database.size();
        }
        // =========================================================
}

MainWindow::~MainWindow()
{
    if (camera) camera->stop();
    delete yolov8;
    delete face_recognize_net;
    delete pfld_net;
    delete ui;
}

// ==========================================
// 按钮槽函数逻辑
// ==========================================
void MainWindow::on_btnGallery_clicked()
{
    if(isCameraRunning) on_btnCamera_clicked();
    isRegistering = false;
    mediaPicker->openGallery();
}

void MainWindow::on_btnRegister_clicked()
{
    //测试
//    if(isCameraRunning) on_btnCamera_clicked();
//    ui->videoLabel->setText("请在相册中选择照片进行注册...");
//    isRegistering = true;
//    mediaPicker->openGallery();

    ui->stackedWidget->setCurrentIndex(1);
}

void MainWindow::on_btnCamera_clicked()
{
    if (camera->state() != QCamera::UnloadedState) {
                camera->stop();
            }

            // 重新关联取景器（防止 Surface 在切页时断开连接）
            camera->setViewfinder(mySurface);
    if(!isCameraRunning) {
        camera->start();
        isCameraRunning = true;
        ui->btnCamera->setText("关闭相机");
    } else {
        camera->stop();
        isCameraRunning = false;
        isLiveDetecting = false;
        ui->videoLabel->clear();
        ui->btnCamera->setText("相机");
        ui->btnDetect->setText("AI检测");
    }
}

void MainWindow::on_btnDetect_clicked()
{
    if(isCameraRunning) {
        isLiveDetecting = !isLiveDetecting;
        if(isLiveDetecting) ui->btnDetect->setText("停止检测");
        else{
            ui->btnDetect->setText("AI检测");
            last_results.clear();
        }
    } else {
        if(currentImage.empty()) return;
        cv::Mat detectImg = currentImage.clone();
        recognizeAndDraw(detectImg);
        displayImage(detectImg);
    }
}

// ==========================================
// 静态图片处理回调 (相册返回)
// ==========================================
void MainWindow::onImagePicked(const QString &path)
{
    if(path.isEmpty() || path == "#") return;
    currentImage = cv::imread(path.toStdString(), cv::IMREAD_COLOR);
    if(currentImage.empty()) return;

    last_results.clear();

    if(isRegistering) {
        // 如果已经存够3张了，不再处理，防止队列无限增长
        if (multi_pose_cache.size() >= 3) {
            QMessageBox::information(this, "提示", "已采集足够特征，请输入姓名并确认。");
            return;
        }

        std::vector<Object> objects;
        yolov8->detect(currentImage, objects, 0.35f, 0.45f);

        if(!objects.empty()) {
            if (objects[0].label == 1) {
                QMessageBox::warning(this, "规范录入提示",
                                     "系统拒绝录入！\n画面有遮挡，请拍摄无遮挡正脸进行注册。");
                return;
            }

            cv::Rect raw_rect = static_cast<cv::Rect>(objects[0].rect);
            int center_x = raw_rect.x + raw_rect.width / 2;
            int center_y = raw_rect.y + raw_rect.height / 2;
            int max_side = std::max(raw_rect.width, raw_rect.height) * 1.1;
            cv::Rect square_rect(center_x - max_side / 2, center_y - max_side / 2, max_side, max_side);
            cv::Rect safe_rect = square_rect & cv::Rect(0, 0, currentImage.cols, currentImage.rows);

            if (safe_rect.width > 50 && safe_rect.height > 50) {
                cv::Mat face_img = currentImage(safe_rect);

                std::vector<cv::Point2f> local_landmarks;
                pfld_net->detect(face_img, local_landmarks);

                std::vector<cv::Point2f> absolute_landmarks;
                for (const auto& pt : local_landmarks) {
                    absolute_landmarks.push_back(cv::Point2f(pt.x + safe_rect.x, pt.y + safe_rect.y));
                }

                cv::Mat aligned_face = alignFace(currentImage, absolute_landmarks);

                if (!aligned_face.empty()) {
                    current_register_face = aligned_face.clone();

                    std::vector<float> single_pose_feature;
                    face_recognize_net->extract_feature(aligned_face, single_pose_feature);

                    // 加入多角度融合队列
                    multi_pose_cache.push_back(single_pose_feature);

                    // 画框和写字反馈
                    cv::rectangle(currentImage, safe_rect, cv::Scalar(0, 255, 0), 3);
                    QString progressMsg = QString("Collected: %1/3").arg(multi_pose_cache.size());
                    cv::putText(currentImage, progressMsg.toStdString(), cv::Point(safe_rect.x, safe_rect.y - 10),
                             cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(0, 255, 255), 2);
                }
            }
        } else {
            // 如果没有检测到人脸，给个弱提示
            QMessageBox::warning(this, "提示", "未检测到有效人脸，请重试。");
        }

        QImage outImage = MatToQImage(currentImage);
        QSize labelSize = ui->registerImageLabel->size();
        if (labelSize.width() < 100) {
            labelSize = QSize(this->width() * 0.8, this->height() * 0.4);
        }

        ui->registerImageLabel->setPixmap(QPixmap::fromImage(outImage).scaled(
            labelSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));

        //  更新 UI 文本状态
        if (multi_pose_cache.size() < 3) {
            ui->nameLineEdit->setPlaceholderText(QString("请继续采集第 %1 张不同角度的照片...").arg(multi_pose_cache.size() + 1));
        } else {
            ui->nameLineEdit->setPlaceholderText("采集完成！请输入姓名并点击确认");
        }
        return;
    }

    displayImage(currentImage);
}

// ==========================================
// 实时视频流处理回调
// ==========================================
void MainWindow::processVideoFrame(const QVideoFrame &frame)
{
    QVideoFrame cloneFrame(frame);
    if (!cloneFrame.map(QAbstractVideoBuffer::ReadOnly)) return;

    cv::Mat cvFrame;
    QVideoFrame::PixelFormat fmt = cloneFrame.pixelFormat();

    if (fmt == QVideoFrame::Format_NV21) {
        cv::Mat yuv(cloneFrame.height() * 3 / 2, cloneFrame.width(), CV_8UC1, (void*)cloneFrame.bits());
        cv::cvtColor(yuv, cvFrame, cv::COLOR_YUV2BGR_NV21);
    } else {
        QImage::Format qtFormat = QVideoFrame::imageFormatFromPixelFormat(fmt);
        if (qtFormat != QImage::Format_Invalid) {
            QImage image(cloneFrame.bits(), cloneFrame.width(), cloneFrame.height(), cloneFrame.bytesPerLine(), qtFormat);
            image = image.convertToFormat(QImage::Format_RGB888);
            cv::Mat temp(image.height(), image.width(), CV_8UC3, (void*)image.bits(), image.bytesPerLine());
            cv::cvtColor(temp, cvFrame, cv::COLOR_RGB2BGR);
        }
    }
    cloneFrame.unmap();
    if (cvFrame.empty()) return;

    cv::rotate(cvFrame, cvFrame, cv::ROTATE_90_CLOCKWISE);

    if(isLiveDetecting) {
        static int frameCounter = 0;
        if (frameCounter++ % 3 == 0) {
             recognizeAndDraw(cvFrame);
        } else {
             for(const auto& res : last_results) {
                 cv::Scalar color = (res.name == "Unknown") ? cv::Scalar(0,0,255) : cv::Scalar(0,255,0);
                 cv::rectangle(cvFrame, res.rect, color, 2);
                 //QString text = (res.score < 0) ? res.name : QString("%1 (%2)").arg(res.name).arg(QString::number(res.score, 'f', 3));
                 //cv::putText(cvFrame, text.toStdString(), cv::Point(res.rect.x, res.rect.y - 10), cv::FONT_HERSHEY_SIMPLEX, 0.8, color, 2);
             }
        }
    }

    displayImage(cvFrame);
}

// ==========================================
// 零畸变刚性变换 (Similarity Transform)
// ==========================================
cv::Mat MainWindow::alignFace(const cv::Mat& original_image, const std::vector<cv::Point2f>& absolute_landmarks) {
    if (absolute_landmarks.size() < 98) {
        return cv::Mat();
    }

    // 采用眼部轮廓多点求均值的方式定位真实瞳孔中心
    // 规避单点外眼角导致的缩放过度与实时流检测跳动
    cv::Point2f left_eye(0.0f, 0.0f);
    for (int i = 60; i <= 67; i++) {
        left_eye += absolute_landmarks[i];
    }
    left_eye.x /= 8.0f;
    left_eye.y /= 8.0f;

    cv::Point2f right_eye(0.0f, 0.0f);
    for (int i = 68; i <= 75; i++) {
        right_eye += absolute_landmarks[i];
    }
    right_eye.x /= 8.0f;
    right_eye.y /= 8.0f;

    // 计算当前真实双眼中心点和瞳孔距离
    cv::Point2f current_center((left_eye.x + right_eye.x) / 2.0f, (left_eye.y + right_eye.y) / 2.0f);
    float dx = right_eye.x - left_eye.x;
    float dy = right_eye.y - left_eye.y;
    float current_eye_dist = std::sqrt(dx * dx + dy * dy);

    if (current_eye_dist < 1.0f) return cv::Mat();

    // 标准对齐目标常量保持不变
    cv::Point2f target_center(55.91f, 51.69f);
    float target_eye_dist = 35.24f;

    // 计算纯粹的旋转角度和均匀缩放比例
    float scale = target_eye_dist / current_eye_dist;
    float angle = std::atan2(dy, dx) * 180.0f / CV_PI;

    // 组装仿射变换矩阵并平移对齐到 112x112 画布中心
    cv::Mat rot_mat = cv::getRotationMatrix2D(current_center, angle, scale);
    rot_mat.at<double>(0, 2) += target_center.x - current_center.x;
    rot_mat.at<double>(1, 2) += target_center.y - current_center.y;

    cv::Mat aligned_face;
    cv::warpAffine(original_image, aligned_face, rot_mat, cv::Size(112, 112));

    return aligned_face;
}

// ==========================================
// YOLO -> PFLD -> Rigid Affine -> FaceNet
// ==========================================
void MainWindow::recognizeAndDraw(cv::Mat& image)
{
    std::vector<Object> objects;
    yolov8->detect(image, objects, 0.35f, 0.45f);

    last_results.clear();

    for (const auto& obj : objects) {
        cv::Rect raw_rect = static_cast<cv::Rect>(obj.rect);

        int center_x = raw_rect.x + raw_rect.width / 2;
        int center_y = raw_rect.y + raw_rect.height / 2;
        int max_side = std::max(raw_rect.width, raw_rect.height) * 1.1;

        cv::Rect square_rect(center_x - max_side / 2, center_y - max_side / 2, max_side, max_side);
        cv::Rect safe_rect = square_rect & cv::Rect(0, 0, image.cols, image.rows);

        // 保留放宽后的尺寸过滤门槛
        if (safe_rect.width < 30 || safe_rect.height < 30) continue;

        cv::Mat face_img = image(safe_rect);

        // 1. PFLD 提取关键点并还原绝对坐标
        std::vector<cv::Point2f> local_landmarks;
        pfld_net->detect(face_img, local_landmarks);

        std::vector<cv::Point2f> absolute_landmarks;
        for (const auto& pt : local_landmarks) {
            absolute_landmarks.push_back(cv::Point2f(pt.x + safe_rect.x, pt.y + safe_rect.y));
        }

        // 2. 刚性变换对齐
        cv::Mat aligned_face = alignFace(image, absolute_landmarks);
        if (aligned_face.empty()) continue;

        // =========================================================
        // 让特征网络直接看真实的口罩画面，利用平滑过渡的轮廓代替锐利假边缘
        // =========================================================
        /*
        if (obj.label == 1) {
            cv::Rect lower_face_rect(0, 62, 112, 50);
            aligned_face(lower_face_rect).setTo(cv::Scalar(128, 128, 128));
        }
        */

        // 3. 特征提取与识别
        std::vector<float> current_embedding;
        face_recognize_net->extract_feature(aligned_face, current_embedding);

        float max_similarity = -1.0f;
        QString matched_true_name = "";

        QString person_name = (obj.label == 1) ? "陌生人 [戴口罩]" : "陌生人 [未戴口罩]";

        float pass_threshold = (obj.label == 1) ? 0.45f : 0.58f;
        if (!face_database.empty()) {
            for (auto const& [name, db_embs] : face_database) {
                // 遍历多实例取顶峰响应
                for (const auto& single_target_emb : db_embs) {
                    float sim = FaceNet::calculate_cosine_similarity(current_embedding, single_target_emb);
                    if (sim > max_similarity) {
                        max_similarity = sim;
                        matched_true_name = name;
                    }
                }
            }
         }

         // 达标判定同步更新
         if (max_similarity > pass_threshold && !matched_true_name.isEmpty()) {
             QString status_str = (obj.label == 1) ? " [戴口罩]" : " [未戴口罩]";
             person_name = matched_true_name + status_str; // 此时作用域完全合法

             qint64 currentTime = QDateTime::currentMSecsSinceEpoch();
             if (last_checkin_time.find(matched_true_name) == last_checkin_time.end() ||
                  (currentTime - last_checkin_time[matched_true_name] > 60000)) {
                    dbManager->recordAttendance(matched_true_name);
                    last_checkin_time[matched_true_name] = currentTime;
             }
         }

        // 硬核调试辅助 —— 实时打印每一帧的最高匹配得分
        // 无论屏幕上识别成了谁，您都能在 Qt Creator 底层输出流清晰看到真实的余弦得分！
        qDebug() << "状态:" << (obj.label == 1 ? "戴口罩" : "未戴口罩")
                 << "| 最相似底库:" << (matched_true_name.isEmpty() ? "无" : matched_true_name)
                 << "| 实际相似度得分:" << max_similarity
                 << "| 当前设定阈值:" << pass_threshold;

        DetectionResult res = {safe_rect, person_name, max_similarity};
        last_results.push_back(res);
    }

    // 保留红绿边框绘制逻辑
    for(const auto& res : last_results) {
        cv::Scalar color = res.name.startsWith("陌生人") ? cv::Scalar(0, 0, 255) : cv::Scalar(0, 255, 0);
        cv::rectangle(image, res.rect, color, 2);
    }
}


// ==========================================
// 显示工具函数
// ==========================================
// ==========================================
// 显示工具函数 (增强自适应高清排版版)
// ==========================================
void MainWindow::displayImage(const cv::Mat& mat)
{
    QImage outImage = MatToQImage(mat);
    QPixmap pixmap = QPixmap::fromImage(outImage);

    if (!last_results.empty()) {
        QPainter painter(&pixmap);
        // 开启平滑文本渲染抗锯齿，使放大的字体极其锐利清晰
        painter.setRenderHint(QPainter::TextAntialiasing);

        for (const auto& res : last_results) {
            bool isUnknown = res.name.startsWith("陌生人");
            QColor color = isUnknown ? Qt::red : Qt::green;
            painter.setPen(color);

            QString text;
            if (isUnknown) {
                text = res.name;
            } else {
                text = QString("%1 (%2)").arg(res.name).arg(QString::number(res.score, 'f', 3));
            }

            // 基于检测框的物理宽度动态计算字号
            // 设定基准：让人脸框宽度的 12% 作为字体大小，最低保底字号设为 18 像素
            int dynamicFontSize = std::max(18, static_cast<int>(res.rect.width * 0.12f));

            QFont font("Arial", dynamicFontSize, QFont::Bold);
            painter.setFont(font);

            // 动态计算该字号下的文本绝对高度，防止文字顶到天花板外面
            QFontMetrics fontMetrics(font);
            int textHeight = fontMetrics.height();

            // 确保文本绘制的 Y 轴锚点距离框顶部有足够的安全距离
            int safeY = std::max(textHeight + 5, res.rect.y - 10);

            // 执行极清文本渲染
            painter.drawText(res.rect.x, safeY, text);
        }
    }

    ui->videoLabel->setPixmap(pixmap.scaled(
        ui->videoLabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}


QImage MainWindow::MatToQImage(const cv::Mat& mat)
{
    cv::Mat rgb;
    cv::cvtColor(mat, rgb, cv::COLOR_BGR2RGB);
    return QImage((const unsigned char*)(rgb.data), rgb.cols, rgb.rows, rgb.step, QImage::Format_RGB888).copy();
}

void MainWindow::on_btnRegBack_clicked()
{
    if (camera && camera->state() == QCamera::ActiveState) {
        camera->stop();
    }

    isCameraRunning = false;
    isLiveDetecting = false;
    isRegistering = false;

    ui->btnCamera->setText("相机");
    ui->btnDetect->setText("AI检测");
    ui->videoLabel->clear();

    // 离开注册页强制释放采集池，杜绝下一次注册被污染
    multi_pose_cache.clear();

    ui->stackedWidget->setCurrentIndex(0);
}

void MainWindow::on_btnRegGallery_clicked()
{
    isRegistering = true;        // 开启注册标记
    mediaPicker->openGallery();  // 呼叫 JNI 打开相册
}

void MainWindow::on_btnRegCamera_clicked()
{
    // 在离开 App 跳转原生相机服务前，必须彻底停止内部的 QCamera
    if (camera && isCameraRunning) {
        camera->stop();
        isCameraRunning = false;
        ui->btnCamera->setText("相机");
    }

    isRegistering = true;
    mediaPicker->openCamera();   // 呼叫 JNI 打开系统相机
}

void MainWindow::on_btnRegConfirm_clicked()
{
    QString name = ui->nameLineEdit->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, "提示", "注册失败：请输入姓名！");
        return;
    }

    if (multi_pose_cache.empty()) {
        QMessageBox::warning(this, "提示", "注册失败：尚未采集到特征！");
        return;
    }

    // 1. 文本撞名校验
    if (face_database.find(name) != face_database.end()) {
        QMessageBox::warning(this, "提示", "注册失败：该姓名已被注册！");
        return;
    }

    // 2. 多实例交叉撞库校验
    float max_similarity = -1.0f;
    QString conflict_name = "";

    for (const auto& new_emb : multi_pose_cache) {
        for (auto const& [db_name, db_embs] : face_database) {
            for (const auto& target_emb : db_embs) {
                float sim = FaceNet::calculate_cosine_similarity(new_emb, target_emb);
                if (sim > max_similarity) {
                    max_similarity = sim;
                    conflict_name = db_name;
                }
            }
        }
    }

    if (max_similarity > 0.68f) {
        QString msg = QString("注册失败：特征高度重合！\n疑似为：[%1]\n相似度：%2").arg(conflict_name).arg(max_similarity);
        QMessageBox::warning(this, "防重警告", msg);
        return;
    }

    // 3. 存储展示用系统头像
    QString faceDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/faces/";
    QDir().mkpath(faceDir);
    QString imgPath = faceDir + name + ".jpg";
    if (!current_register_face.empty()) {
        cv::imwrite(imgPath.toStdString(), current_register_face);
    }

    // 4. 调用持久化引擎物理写入数据库，同步刷新内存，彻底告别重启丢数据
    if (dbManager->registerUser(name, multi_pose_cache, imgPath)) {
        face_database[name] = multi_pose_cache;
        QMessageBox::information(this, "成功", "独立多实例底库同步建立成功！");

        // 现场善后清理
        ui->nameLineEdit->clear();
        ui->registerImageLabel->clear();
        ui->nameLineEdit->setPlaceholderText("请输入姓名");
        if (!current_register_face.empty()) current_register_face.release();
        multi_pose_cache.clear();
        ui->stackedWidget->setCurrentIndex(0);
    } else {
        QMessageBox::critical(this, "严重错误", "底层数据库物理持久化失败！");
    }
}

void MainWindow::on_btnDashboard_clicked() {
    refreshDashboardStats(); // 每次进入后台前，强制去数据库拉取最新鲜的数据喂给图表！

    ui->stackedWidget->setCurrentIndex(2); // 切换到后台主页
    ui->dashboardStackedWidget->setCurrentIndex(0); // 默认显示统计页面
    loadDashboardData();

    // 确保每次进去抽屉是关着的
    ui->drawerWidget->setMaximumWidth(0);
}

// 退出后台
void MainWindow::on_btnExitBackend_clicked() {
    ui->stackedWidget->setCurrentIndex(0); // 回到刷脸主页
}

// 核心：点击 ☰ 呼出/收回侧边栏
void MainWindow::on_btnMenu_clicked() {
    int currentWidth = ui->drawerWidget->maximumWidth();

    // 创建针对 maximumWidth 属性的动画
    QPropertyAnimation *animation = new QPropertyAnimation(ui->drawerWidget, "maximumWidth");
    animation->setDuration(250); // 动画时长 250 毫秒

    if (currentWidth == 0) {
        // 当前是关的，展开到 200 像素
        animation->setStartValue(0);
        animation->setEndValue(200);
    } else {
        // 当前是开的，缩回到 0
        animation->setStartValue(currentWidth);
        animation->setEndValue(0);
    }

    // 启动动画并设置结束自动销毁
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

// 点击侧边栏：“数据统计”
void MainWindow::on_btnNavStats_clicked() {
    ui->dashboardStackedWidget->setCurrentIndex(0);
    on_btnMenu_clicked(); // 切页后自动收回抽屉
}

// 点击侧边栏：“信息管理”
void MainWindow::on_btnNavMgmt_clicked() {
    ui->dashboardStackedWidget->setCurrentIndex(1);

    refreshUserTable();
    on_btnMenu_clicked(); // 切页后自动收回抽屉
}
void MainWindow::loadDashboardData() {
    // 1. 获取基础数据
    int totalUsers = dbManager->getTotalUserCount();
    int todayCheckedIn = dbManager->getTodayCheckinCount();

    // 2. 为【饼图】准备数据
    int todayUncheckedIn = totalUsers - todayCheckedIn;
    if (todayUncheckedIn < 0) todayUncheckedIn = 0; // 防御性编程

    qDebug() << "饼图数据 -> 已打卡:" << todayCheckedIn << " 未打卡:" << todayUncheckedIn;

    // 3. 为【折线图】准备数据
    std::map<QString, int> weeklyData = dbManager->getLast7DaysCheckinCounts();

    qDebug() << "折线图数据 ->";
    for (auto const& [date, count] : weeklyData) {
        // 计算每日打卡率
        double rate = 0.0;
        if (totalUsers > 0) {
            rate = ((double)count / totalUsers) * 100.0;
        }
        qDebug() << "日期:" << date << " 人数:" << count << " 完成率:" << QString::number(rate, 'f', 1) << "%";
    }

    // 接下来，就是用 QtCharts 把这些数字画成图形了！
}

void MainWindow::setupDashboardCharts() {
    // 1. 清理掉 Qt Designer 里的占位 Label
    QLayoutItem *child;
    while ((child = ui->verticalLayout_stats->takeAt(0)) != nullptr) {
        delete child->widget(); // 删除 lblStatsPlaceholder
        delete child;
    }

    // ==========================================
    //  初始化折线图 (近7日打卡率)
    // ==========================================
    lineSeries = new QLineSeries();
    QPen pen(QColor("#3b82f6")); // 优雅的蓝色线条
    pen.setWidth(3);
    lineSeries->setPen(pen);
    lineSeries->setPointsVisible(true); // 显示数据点

    // ==========================================
        // 开启数据点标签
        // ==========================================
        lineSeries->setPointLabelsVisible(true);           // 显示标签
        lineSeries->setPointLabelsFormat("@yPoint %");     // 格式化为 "数字 %" (自带空格更美观)
        QFont labelFont = lineSeries->pointLabelsFont();
        labelFont.setPointSize(10);                        // 字号大小
        labelFont.setBold(true);
        lineSeries->setPointLabelsFont(labelFont);
        lineSeries->setPointLabelsColor(QColor("#1e293b")); // 深灰色文字
        lineSeries->setPointLabelsClipping(false);         // 防止最高点(100%)的数字被边缘切掉
        // ==========================================

    QChart *lineChart = new QChart();
    lineChart->addSeries(lineSeries);
    lineChart->setTitle("近七日打卡完成率 (%)");
    lineChart->setAnimationOptions(QChart::SeriesAnimations); // 开启炫酷动画
    lineChart->legend()->hide(); // 隐藏图例

    // 设置 X 轴 (日期)
    axisX = new QBarCategoryAxis();
    lineChart->addAxis(axisX, Qt::AlignBottom);
    lineSeries->attachAxis(axisX);

    // 设置 Y 轴 (0% - 100%)
    axisY = new QValueAxis();
    axisY->setRange(0, 100);
    axisY->setLabelFormat("%d");
    lineChart->addAxis(axisY, Qt::AlignLeft);
    lineSeries->attachAxis(axisY);

    lineChartView = new QChartView(lineChart);
    lineChartView->setRenderHint(QPainter::Antialiasing); // 抗锯齿，极其重要

    // ==========================================
    //  初始化饼图 (今日打卡情况)
    // ==========================================
    pieSeries = new QPieSeries();
    pieSeries->setHoleSize(0.4); // 中间挖空变成环形图，更现代

    QChart *pieChart = new QChart();
    pieChart->addSeries(pieSeries);
    pieChart->setTitle("今日打卡实时监控");
    pieChart->setAnimationOptions(QChart::SeriesAnimations);
    pieChart->legend()->setAlignment(Qt::AlignBottom); // 图例放下面

    pieChartView = new QChartView(pieChart);
    pieChartView->setRenderHint(QPainter::Antialiasing);

    // ==========================================
    // 将图表加入页面布局 (按 1:1 比例分上下两半)
    // ==========================================
    ui->verticalLayout_stats->addWidget(lineChartView);
    ui->verticalLayout_stats->addWidget(pieChartView);
}

void MainWindow::refreshDashboardStats() {
    int totalUsers = dbManager->getTotalUserCount();
    int todayCheckedIn = dbManager->getTodayCheckinCount();

    // ==========================================
    // 刷新饼图数据
    // ==========================================
    pieSeries->clear();
    int todayUncheckedIn = totalUsers - todayCheckedIn;
    if (todayUncheckedIn < 0) todayUncheckedIn = 0;

    QPieSlice *sliceChecked = pieSeries->append(QString("已打卡 (%1人)").arg(todayCheckedIn), todayCheckedIn);
    sliceChecked->setBrush(QColor("#10b981")); // 绿色
    if (todayCheckedIn > 0) sliceChecked->setLabelVisible(true);

    QPieSlice *sliceUnchecked = pieSeries->append(QString("未打卡 (%1人)").arg(todayUncheckedIn), todayUncheckedIn);
    sliceUnchecked->setBrush(QColor("#f43f5e")); // 红色
    if (todayUncheckedIn > 0) sliceUnchecked->setLabelVisible(true);

    // ==========================================
    // 刷新折线图数据
    // ==========================================
    lineSeries->clear();
    axisX->clear();

    std::map<QString, int> weeklyData = dbManager->getLast7DaysCheckinCounts();
    QStringList categories;

    int index = 0;
    // std::map 默认按 Key (日期) 升序排列，刚好符合从左到右的时间线
    for (auto const& [date, count] : weeklyData) {
        double rate = 0.0;
        if (totalUsers > 0) {
            rate = ((double)count / totalUsers) * 100.0;
        }

        lineSeries->append(index, rate);
        QDate d = QDate::fromString(date, "yyyy-MM-dd");
                if (d.isValid()) {
                    categories << d.toString("M.d"); // M.d 格式会自动去掉前导零，变成 5.5
                } else {
                    categories << date; // 防止解析失败的备用方案
                }
        index++;
    }
    axisX->append(categories);
}



void MainWindow::on_btnPrevPage_clicked()
{
    // 上一页逻辑
    if (currentPage > 1) {
        currentPage--;
        refreshUserTable();
    }
}

void MainWindow::on_btnNextPage_clicked()
{
    // 下一页逻辑
    if (currentPage < totalPages) {
        currentPage++;
        refreshUserTable();
    }
}


void MainWindow::setupUserTable() {
    // 设置 Android 下更宽的表头
    ui->tableUsers->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->tableUsers->setEditTriggers(QAbstractItemView::NoEditTriggers); // 禁止双击单元格修改

    ui->tableUsers->setFocusPolicy(Qt::NoFocus);
    // 绑定搜索框实时变动信号
    connect(ui->editSearch, &QLineEdit::textChanged, [this](const QString &text){
        currentSearchFilter = text;
        currentPage = 1; // 搜索时重置回第一页
        refreshUserTable();
    });
}

void MainWindow::refreshUserTable() {
    // 1. 获取过滤后的所有姓名
    QStringList allNames;
    QSqlQuery query;
    if(currentSearchFilter.isEmpty())
        query.exec("SELECT name FROM users ORDER BY reg_time DESC");
    else {
        query.prepare("SELECT name FROM users WHERE name LIKE :search ORDER BY reg_time DESC");
        query.bindValue(":search", "%" + currentSearchFilter + "%");
        query.exec();
    }
    while(query.next()) allNames << query.value(0).toString();

    // 2. 分页计算
    int totalUsers = allNames.size();
    totalPages = std::max(1, (totalUsers + itemsPerPage - 1) / itemsPerPage);
    if(currentPage > totalPages) currentPage = totalPages;

    ui->lblPageInfo->setText(QString("%1 / %2").arg(currentPage).arg(totalPages));
    ui->tableUsers->setRowCount(0); // 清空

    int startIdx = (currentPage - 1) * itemsPerPage;
    int endIdx = std::min(startIdx + itemsPerPage, totalUsers);

    // 3. 循环填表
    for (int i = startIdx; i < endIdx; ++i) {
        QString name = allNames[i];
        int row = ui->tableUsers->rowCount();
        ui->tableUsers->insertRow(row);

        // 列1: 姓名
        // 设置文字居中对齐，让表格看起来更整齐
        QTableWidgetItem *nameItem = new QTableWidgetItem(name);
        nameItem->setTextAlignment(Qt::AlignCenter);
        ui->tableUsers->setItem(row, 0, nameItem);

        // 列2: 今日状态 (动态颜色标签)
        bool signedIn = dbManager->isUserCheckedToday(name);
        QLabel *lblStatus = new QLabel(signedIn ? "已打卡" : "未打卡");
        lblStatus->setAlignment(Qt::AlignCenter);
        lblStatus->setStyleSheet(signedIn ? "color: #10b981; font-weight: bold;" : "color: #f43f5e;");
        ui->tableUsers->setCellWidget(row, 1, lblStatus);

        // 列3: 7日率
        double rate = dbManager->getUser7DayRate(name);
        QTableWidgetItem *rateItem = new QTableWidgetItem(QString::number(rate, 'f', 0) + "%");
        rateItem->setTextAlignment(Qt::AlignCenter);
        ui->tableUsers->setItem(row, 2, rateItem);

        // 列4: 操作按钮 (修改/删除)
        QWidget *actionWidget = new QWidget();
        QHBoxLayout *layout = new QHBoxLayout(actionWidget);
        QPushButton *btnEdit = new QPushButton("改");
        QPushButton *btnDel = new QPushButton("删");

        btnEdit->setFixedWidth(40); btnDel->setFixedWidth(40);
        btnEdit->setStyleSheet("background-color: #3b82f6; color: white; border-radius: 5px;");
        btnDel->setStyleSheet("background-color: #ef4444; color: white; border-radius: 5px;");

        layout->addWidget(btnEdit); layout->addWidget(btnDel);
        layout->setContentsMargins(2, 2, 2, 2);
        ui->tableUsers->setCellWidget(row, 3, actionWidget);

        // --- 绑定按钮点击事件 ---

        // 【删除逻辑】
        connect(btnDel, &QPushButton::clicked, [this, name](){
            if(QMessageBox::question(this, "警告", "确定要彻底删除用户 ["+name+"] 吗？\n所有打卡记录也会一并删除！") == QMessageBox::Yes) {
                dbManager->deleteUser(name);
                face_database.erase(name); // 同步清理内存
                refreshUserTable(); // 刷新表格
            }
        });

        // 【修改逻辑】 (补全了核心更新操作)
        connect(btnEdit, &QPushButton::clicked, [this, name](){
            bool ok;
            QString newName = QInputDialog::getText(this, "修改姓名",
                                                    "新姓名:",
                                                    QLineEdit::Normal,
                                                    name, &ok);
            // 严谨校验：用户点了确定，且清除了首尾空格后名字不为空，且确实发生了改变
            QString trimmedNewName = newName.trimmed();
            if (ok && !trimmedNewName.isEmpty() && trimmedNewName != name) {

                // 1. 调用数据库管家执行事务级更新
                if (dbManager->updateUserName(name, trimmedNewName)) {

                    // 2. 数据库更新成功后，同步更新内存中的特征 Map
                    face_database[trimmedNewName] = face_database[name];
                    face_database.erase(name);

                    // 3. 提示成功
                    QMessageBox::information(this, "成功", "人员姓名修改成功！");

                    // 4. 刷新前端表格展示
                    refreshUserTable();

                } else {
                    QMessageBox::warning(this, "修改失败", "修改失败！可能是该名字已被其他人注册。");
                }
            }
        });
    }
}

