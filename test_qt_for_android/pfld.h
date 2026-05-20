#ifndef PFLD_H
#define PFLD_H

#include <opencv2/opencv.hpp>
#include <ncnn/net.h>
#include <vector>

class PfldNet {
public:
    PfldNet();
    ~PfldNet();

    bool load(const char* param_path, const char* bin_path);
    // 传入截取的人脸图，输出 98 个关键点坐标 (相对于 face_img)
    void detect(const cv::Mat& face_img, std::vector<cv::Point2f>& landmarks);

private:
    ncnn::Net net;
};

#endif // PFLD_H
