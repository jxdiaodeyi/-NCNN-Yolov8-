#include "facedetector.h"
#include <algorithm>
#include <cmath>

#include <android/log.h>
#define TAG "FaceDetector"
#define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

static inline float intersection_area(const FaceObject& a, const FaceObject& b) {
    cv::Rect_<float> inter = a.rect & b.rect;
    return inter.area();
}

static bool compare_prob(const FaceObject& a, const FaceObject& b) {
    return a.prob > b.prob;
}

YoloFaceDetector::YoloFaceDetector() {
    target_size = 640;

    ncnn::Option opt;
    opt.lightmode = true;
    opt.num_threads = 4;
    opt.use_fp16_packed = true;
    opt.use_fp16_storage = true;
    opt.use_fp16_arithmetic = true;

    yolov8.opt = opt;
}

YoloFaceDetector::~YoloFaceDetector() {
    yolov8.clear();
}

bool YoloFaceDetector::loadModel(AAssetManager* mgr, const char* paramPath, const char* binPath) {
    if (!mgr) {
        LOGE("AAssetManager 指针为空，无法读取 assets！");
        return false;
    }
    int ret_param = yolov8.load_param(mgr, paramPath);
    int ret_bin = yolov8.load_model(mgr, binPath);
    if (ret_param != 0 || ret_bin != 0) return false;

    LOGD("YOLOv8 模型完美加载进内存！");
    return true;
}

// 注意：这里传进来的其实是 BGR 图像
std::vector<FaceObject> YoloFaceDetector::detect_face(cv::Mat rgbImage) {
    std::vector<FaceObject> final_face_objects;
    float prob_threshold = 0.45f; // 提高一点门槛，拦截幽灵框
    float nms_threshold = 0.4f;

    if (rgbImage.empty()) return final_face_objects;

    int img_w = rgbImage.cols;
    int img_h = rgbImage.rows;

    // 1. 图像预处理
    int w = img_w;
    int h = img_h;
    float scale = 1.f;
    if (w > h) {
        scale = (float)target_size / w;
        w = target_size;
        h = h * scale;
    } else {
        scale = (float)target_size / h;
        h = target_size;
        w = w * scale;
    }

    // ⭐ 绝杀1：让 NCNN 自动把传进来的 BGR 转成模型需要的 RGB
    ncnn::Mat in = ncnn::Mat::from_pixels_resize(rgbImage.data, ncnn::Mat::PIXEL_BGR2RGB, img_w, img_h, w, h);

    int wpad = target_size - w;
    int hpad = target_size - h;
    ncnn::Mat in_pad;
    ncnn::copy_make_border(in, in_pad, hpad / 2, hpad - hpad / 2, wpad / 2, wpad - wpad / 2, ncnn::BORDER_CONSTANT, 0.f);

    in_pad.substract_mean_normalize(mean_vals, norm_vals);

    // 2. 驱动推理
    ncnn::Extractor ex = yolov8.create_extractor();
    ex.input("in0", in_pad);
    ncnn::Mat out;
    ex.extract("out0", out);

    // 3. 解析输出张量 (绝对安全的内存行列解析法)
    std::vector<FaceObject> proposals;
    const int CLASS_FACE = 0;

    if (out.h >= 5 && out.w > 1000) {
        int num_proposals = out.w;

        // ⭐ 绝杀2：使用官方 API 提取整行指针，彻底规避张量对齐与指针越界陷阱
        const float* cx_ptr = out.row(0);
        const float* cy_ptr = out.row(1);
        const float* bw_ptr = out.row(2);
        const float* bh_ptr = out.row(3);
        const float* prob_ptr = out.row(4 + CLASS_FACE);

        for (int i = 0; i < num_proposals; i++) {
            float face_score = prob_ptr[i];

            if (face_score > prob_threshold) {
                float cx = cx_ptr[i];
                float cy = cy_ptr[i];
                float bw = bw_ptr[i];
                float bh = bh_ptr[i];

                float x0 = cx - bw / 2.0f;
                float y0 = cy - bh / 2.0f;

                float raw_x = (x0 - wpad / 2.0f) / scale;
                float raw_y = (y0 - hpad / 2.0f) / scale;
                float raw_w = bw / scale;
                float raw_h = bh / scale;

                float final_x = std::max(std::min(raw_x, (float)(img_w - 1)), 0.f);
                float final_y = std::max(std::min(raw_y, (float)(img_h - 1)), 0.f);
                float final_w = std::max(std::min(raw_w, (float)(img_w - final_x)), 0.f);
                float final_h = std::max(std::min(raw_h, (float)(img_h - final_y)), 0.f);

                if (final_w > 0 && final_h > 0) {
                    FaceObject obj;
                    obj.rect = cv::Rect_<float>(final_x, final_y, final_w, final_h);
                    obj.prob = face_score;
                    proposals.push_back(obj);
                }
            }
        }
    } else {
        LOGE("张量异常！out.h: %d, out.w: %d", out.h, out.w);
    }

    // 4. 执行 NMS 去重
    std::sort(proposals.begin(), proposals.end(), compare_prob);
    std::vector<int> picked;
    for (size_t i = 0; i < proposals.size(); i++) {
        int keep = 1;
        for (size_t j = 0; j < picked.size(); j++) {
            cv::Rect_<float> inter = proposals[i].rect & proposals[picked[j]].rect;
            float inter_area = inter.area();
            float union_area = proposals[i].rect.area() + proposals[picked[j]].rect.area() - inter_area;
            float iou = inter_area / union_area;

            if (iou > nms_threshold) {
                keep = 0;
                break;
            }
        }
        if (keep) {
            picked.push_back(i);
        }
    }

    for (size_t i = 0; i < picked.size(); i++) {
        final_face_objects.push_back(proposals[picked[i]]);
    }

    return final_face_objects;
}
