#pragma once

#include <opencv2/opencv.hpp>
#include <ncnn/net.h>
#include <vector>

// 引入 Android 的资产管理器，这是在移动端读取打包在 APK 内的模型的关键
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>

// ==========================================
// 1. 定义数据结构：用于存放检测出来的人脸信息
// ==========================================
struct FaceObject {
    cv::Rect_<float> rect;  // 人脸的边界框 (x, y, width, height)
    float prob;             // 置信度 (模型认为这有多大几率是张人脸，通常在 0~1 之间)
};

// ==========================================
// 2. 核心检测类：遵循 RAII 原则管理模型生命周期
// ==========================================
class YoloFaceDetector {
public:
    // 构造函数与析构函数
    YoloFaceDetector();
    ~YoloFaceDetector();

    // 加载模型 (专为 Android 设计的接口)
    // mgr: Android 传过来的资产管理器指针
    // paramPath / binPath: 模型在 assets 文件夹中的相对路径
    bool loadModel(AAssetManager* mgr, const char* paramPath, const char* binPath);

    // 核心推理函数
    // rgbImage: 手机摄像头传来的当前帧画面 (OpenCV Mat 格式，必须是 RGB 颜色空间)
    // faceObjects: 用于接收检测结果的动态数组
    // prob_threshold: 置信度阈值
    // nms_threshold: 非极大值抑制阈值 (用于去重叠框)
    // 核心推理函数 (采用极简签名，彻底规避编译器解析 bug)
    // 抛弃引用，采用现代 C++ 的返回模式，极其干净！
    std::vector<FaceObject> detect_face(cv::Mat rgbImage);

private:
    ncnn::Net yolov8;           // NCNN 底层网络对象 (只初始化一次)
    int target_size;            // 模型训练时要求的输入尺寸 (通常是 640)
    const float mean_vals[3] = {0.f, 0.f, 0.f};
    const float norm_vals[3] = {1/255.f, 1/255.f, 1/255.f};

    // 如果后续需要手写 NMS 去重逻辑，保留这个函数
    // void nms(std::vector<FaceObject>& input_faces, std::vector<FaceObject>& output_faces, float nms_threshold);
};
