//facenet.h

#ifndef FACENET_H
#define FACENET_H

#include <opencv2/opencv.hpp>
#include <ncnn/net.h>
#include <vector>

class FaceNet {
public:
    FaceNet();
    ~FaceNet();

    // 加载模型
    bool load(const char* param_path, const char* bin_path);

    // 提取 128 维特征向量
    // 注意：传入的 face_img 必须是已经用 OpenCV 强行缩放到 112x112 的 RGB/BGR 图片
    void extract_feature(const cv::Mat& face_img, std::vector<float>& feature);

    // 计算两个特征向量的余弦相似度
    static float calculate_cosine_similarity(const std::vector<float>& v1, const std::vector<float>& v2);

private:
    ncnn::Net net;
};

#endif // FACENET_H
