#include "pfld.h"

PfldNet::PfldNet() {
    net.opt.use_vulkan_compute = false;
    net.opt.num_threads = 2;
}

PfldNet::~PfldNet() {
    net.clear();
}

bool PfldNet::load(const char* param_path, const char* bin_path) {
    return (net.load_param(param_path) == 0 && net.load_model(bin_path) == 0);
}

void PfldNet::detect(const cv::Mat& face_img, std::vector<cv::Point2f>& landmarks) {
    landmarks.clear();
    if (face_img.empty()) return;

    // 1. 强行缩放到 112x112
    ncnn::Mat in = ncnn::Mat::from_pixels_resize(face_img.data, ncnn::Mat::PIXEL_BGR2RGB,
                                                 face_img.cols, face_img.rows, 112, 112);

    // 2. 归一化 (PFLD 通用设置)
    const float mean_vals[3] = {0.f, 0.f, 0.f};
    const float norm_vals[3] = {1/255.f, 1/255.f, 1/255.f};
    in.substract_mean_normalize(mean_vals, norm_vals);

    // 3. 推理
    ncnn::Extractor ex = net.create_extractor();
    ex.input("input_1", in); // 对应 param 的输入名

    ncnn::Mat out;
    ex.extract("415", out);  // 对应 param 的输出名 (98 对坐标)

    // 4. 将归一化的坐标 (0.0~1.0) 还原为裁剪小图上的真实像素坐标
    for (int i = 0; i < out.w / 2; i++) {
        float x = out[i * 2] * face_img.cols;
        float y = out[i * 2 + 1] * face_img.rows;
        landmarks.push_back(cv::Point2f(x, y));
    }
}
