#include "facenet.h"
#include <cmath>

FaceNet::FaceNet() {
    net.opt.use_vulkan_compute = false;
    net.opt.num_threads = 2; // 维持稳定线程数
}

FaceNet::~FaceNet() {
    net.clear();
}

bool FaceNet::load(const char* param_path, const char* bin_path) {
    int ret_param = net.load_param(param_path);
    int ret_bin = net.load_model(bin_path);
    return (ret_param == 0 && ret_bin == 0);
}

void FaceNet::extract_feature(const cv::Mat& face_img, std::vector<float>& feature) {
    feature.clear();
    if (face_img.empty()) return;

    // ⭐ 终极修复：直接传入原始 [0, 255] 像素空间数据
    // 彻底删除 substract_mean_normalize 调用，依赖 mobilefacenet.param 自带的算子处理，杜绝二次归一化坍塌
    ncnn::Mat in = ncnn::Mat::from_pixels(face_img.data, ncnn::Mat::PIXEL_BGR2RGB, face_img.cols, face_img.rows);

    ncnn::Extractor ex = net.create_extractor();
    ex.input("data", in);

    ncnn::Mat out;
    ex.extract("fc1", out);

    // 拷贝并执行标准 L2 归一化映射到单位球面
    feature.resize(out.w);
    float sum = 0.0f;
    for (int i = 0; i < out.w; i++) {
        feature[i] = out[i];
        sum += out[i] * out[i];
    }

    float norm = std::sqrt(sum);
    if (norm > 0) {
        for (float& v : feature) {
            v /= norm;
        }
    }
}

float FaceNet::calculate_cosine_similarity(const std::vector<float>& v1, const std::vector<float>& v2) {
    if (v1.size() != v2.size() || v1.empty()) return -1.0f;
    float dot_product = 0.0f;
    for (size_t i = 0; i < v1.size(); ++i) {
        dot_product += v1[i] * v2[i];
    }
    return dot_product;
}
