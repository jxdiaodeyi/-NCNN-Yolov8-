//yolo.cpp

#include "yolo.h"
#include <opencv2/imgproc/imgproc.hpp>
#include <opencv2/highgui/highgui.hpp>
#include <iostream>
#include <algorithm>
#include <ncnn/cpu.h>

static float intersection_area(const Object& a, const Object& b) {
    cv::Rect_<float> inter = a.rect & b.rect;
    return inter.area();
}

static void qsort_descent_inplace(std::vector<Object>& faceobjects, int left, int right) {
    int i = left;
    int j = right;
    float p = faceobjects[(left + right) / 2].prob;

    while (i <= j) {
        while (faceobjects[i].prob > p) i++;
        while (faceobjects[j].prob < p) j--;
        if (i <= j) {
            std::swap(faceobjects[i], faceobjects[j]);
            i++;
            j--;
        }
    }
    if (left < j) qsort_descent_inplace(faceobjects, left, j);
    if (i < right) qsort_descent_inplace(faceobjects, i, right);
}

static void qsort_descent_inplace(std::vector<Object>& faceobjects) {
    if (faceobjects.empty()) return;
    qsort_descent_inplace(faceobjects, 0, faceobjects.size() - 1);
}

static void nms_sorted_bboxes(const std::vector<Object>& faceobjects, std::vector<int>& picked, float nms_threshold) {
    picked.clear();
    const int n = faceobjects.size();
    std::vector<float> areas(n);
    for (int i = 0; i < n; i++) {
        areas[i] = faceobjects[i].rect.width * faceobjects[i].rect.height;
    }

    for (int i = 0; i < n; i++) {
        const Object& a = faceobjects[i];
        int keep = 1;
        for (int j = 0; j < (int)picked.size(); j++) {
            const Object& b = faceobjects[picked[j]];
            float inter_area = intersection_area(a, b);
            float union_area = areas[i] + areas[picked[j]] - inter_area;
            if (inter_area / union_area > nms_threshold)
                keep = 0;
        }
        if (keep) picked.push_back(i);
    }
}

static void generate_grids_and_stride(const int target_w, const int target_h, std::vector<int>& strides, std::vector<GridAndStride>& grid_strides) {
    for (int i = 0; i < (int)strides.size(); i++) {
        int stride = strides[i];
        int num_grid_w = target_w / stride;
        int num_grid_h = target_h / stride;
        for (int g1 = 0; g1 < num_grid_h; g1++) {
            for (int g0 = 0; g0 < num_grid_w; g0++) {
                GridAndStride gs;
                gs.grid0 = g0;
                gs.grid1 = g1;
                gs.stride = stride;
                grid_strides.push_back(gs);
            }
        }
    }
}

static void generate_proposals(std::vector<GridAndStride> grid_strides, const ncnn::Mat& pred, float prob_threshold, std::vector<Object>& objects) {
    const int num_points = grid_strides.size();
    const int reg_max_1 = 16;
    const int expected_channels = 4 * reg_max_1 + 2; // 66 维

    bool is_transposed = false;
    if (pred.h == expected_channels && pred.w >= num_points) {
        is_transposed = true;
    } else if (pred.w == expected_channels && pred.h >= num_points) {
        is_transposed = false;
    } else {
        std::cerr << "[YOLO 解析错误] 输出尺寸异常！h:" << pred.h << ", w:" << pred.w << std::endl;
        return;
    }

    auto sigmoid = [](float x) { return 1.0f / (1.0f + std::exp(-x)); };

    for (int i = 0; i < num_points; i++) {
        // 独立计算普通人脸与口罩人脸的独立 Sigmoid 概率
        float logit_face = is_transposed ? pred.row(4 * reg_max_1 + 0)[i] : pred.row(i)[4 * reg_max_1 + 0];
        float logit_mask = is_transposed ? pred.row(4 * reg_max_1 + 1)[i] : pred.row(i)[4 * reg_max_1 + 1];

        float prob_face = sigmoid(logit_face);
        float prob_mask = sigmoid(logit_mask);

        int label = -1;
        float box_prob = 0.0f;

        // 引入多类别抗竞争偏置因子 (1.05f 乘积偏置)
        // 仅在口罩特征确切占据主导地位时赋予口罩标签，彻底规避局部光照/阴影引发的误报切换
        if (prob_mask > prob_face * 1.05f && prob_mask >= prob_threshold) {
            label = 1;
            box_prob = prob_mask;
        } else if (prob_face >= prob_threshold) {
            label = 0;
            box_prob = prob_face;
        }

        if (label != -1) {
            float dfl_values[64];
            if (is_transposed) {
                for (int c = 0; c < 64; c++) {
                    dfl_values[c] = pred.row(c)[i];
                }
            } else {
                memcpy(dfl_values, pred.row(i), 64 * sizeof(float));
            }

            ncnn::Mat bbox_pred(reg_max_1, 4, (void*)dfl_values);
            {
                ncnn::Layer* softmax = ncnn::create_layer("Softmax");
                ncnn::ParamDict pd;
                pd.set(0, 1);
                pd.set(1, 1);
                softmax->load_param(pd);
                ncnn::Option opt;
                opt.num_threads = 1;
                opt.use_packing_layout = false;
                softmax->create_pipeline(opt);
                softmax->forward_inplace(bbox_pred, opt);
                softmax->destroy_pipeline(opt);
                delete softmax;
            }

            float pred_ltrb[4];
            for (int k = 0; k < 4; k++) {
                float dis = 0.f;
                const float* dis_after_sm = bbox_pred.row(k);
                for (int l = 0; l < reg_max_1; l++) {
                    dis += l * dis_after_sm[l];
                }
                pred_ltrb[k] = dis * grid_strides[i].stride;
            }

            float pb_cx = (grid_strides[i].grid0 + 0.5f) * grid_strides[i].stride;
            float pb_cy = (grid_strides[i].grid1 + 0.5f) * grid_strides[i].stride;

            float x0 = pb_cx - pred_ltrb[0];
            float y0 = pb_cy - pred_ltrb[1];
            float x1 = pb_cx + pred_ltrb[2];
            float y1 = pb_cy + pred_ltrb[3];

            Object obj;
            obj.rect.x = x0;
            obj.rect.y = y0;
            obj.rect.width = x1 - x0;
            obj.rect.height = y1 - y0;
            obj.label = label;
            obj.prob = box_prob;

            objects.push_back(obj);
        }
    }
}

Yolo::Yolo() {}
Yolo::~Yolo() { yolo.clear(); }

int Yolo::load(const char* param_path, const char* bin_path, int _target_size, const float* _mean_vals, const float* _norm_vals, bool use_gpu) {
    yolo.clear();
    yolo.opt = ncnn::Option();
    yolo.opt.use_vulkan_compute = use_gpu;
    yolo.opt.num_threads = ncnn::get_big_cpu_count();

    if (yolo.load_param(param_path) != 0 || yolo.load_model(bin_path) != 0) {
        std::cerr << "YOLO 加载模型失败!" << std::endl;
        return -1;
    }

    target_size = _target_size;
    mean_vals[0] = _mean_vals[0]; mean_vals[1] = _mean_vals[1]; mean_vals[2] = _mean_vals[2];
    norm_vals[0] = _norm_vals[0]; norm_vals[1] = _norm_vals[1]; norm_vals[2] = _norm_vals[2];
    return 0;
}

int Yolo::detect(const cv::Mat& rgb, std::vector<Object>& objects, float prob_threshold, float nms_threshold) {
    int width = rgb.cols;
    int height = rgb.rows;

    int w = width;
    int h = height;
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

    ncnn::Mat in = ncnn::Mat::from_pixels_resize(rgb.data, ncnn::Mat::PIXEL_BGR2RGB, width, height, w, h);

    int wpad = target_size - w;
    int hpad = target_size - h;
    ncnn::Mat in_pad;
    ncnn::copy_make_border(in, in_pad, hpad / 2, hpad - hpad / 2, wpad / 2, wpad - wpad / 2, ncnn::BORDER_CONSTANT, 0.f);
    in_pad.substract_mean_normalize(mean_vals, norm_vals);

    ncnn::Extractor ex = yolo.create_extractor();
    ex.input("images", in_pad);

    std::vector<Object> proposals;
    ncnn::Mat out;
    ex.extract("output0", out);

    std::vector<int> strides = { 8, 16, 32 };
    std::vector<GridAndStride> grid_strides;
    generate_grids_and_stride(in_pad.w, in_pad.h, strides, grid_strides);
    generate_proposals(grid_strides, out, prob_threshold, proposals);

    qsort_descent_inplace(proposals);

    std::vector<int> picked;
    nms_sorted_bboxes(proposals, picked, nms_threshold);

    int count = picked.size();
    objects.resize(count);
    for (int i = 0; i < count; i++) {
        objects[i] = proposals[picked[i]];

        float x0 = (objects[i].rect.x - (wpad / 2)) / scale;
        float y0 = (objects[i].rect.y - (hpad / 2)) / scale;
        float x1 = (objects[i].rect.x + objects[i].rect.width - (wpad / 2)) / scale;
        float y1 = (objects[i].rect.y + objects[i].rect.height - (hpad / 2)) / scale;

        x0 = std::max(std::min(x0, (float)(width - 1)), 0.f);
        y0 = std::max(std::min(y0, (float)(height - 1)), 0.f);
        x1 = std::max(std::min(x1, (float)(width - 1)), 0.f);
        y1 = std::max(std::min(y1, (float)(height - 1)), 0.f);

        objects[i].rect.x = x0;
        objects[i].rect.y = y0;
        objects[i].rect.width = x1 - x0;
        objects[i].rect.height = y1 - y0;
    }
    return 0;
}

int Yolo::draw(cv::Mat& bgr, const std::vector<Object>& objects) {
    for (size_t i = 0; i < objects.size(); i++) {
        const Object& obj = objects[i];
        cv::Scalar cc = (obj.label == 1) ? cv::Scalar(74, 195, 139) : cv::Scalar(0, 0, 255);
        cv::rectangle(bgr, obj.rect, cc, 2);
    }
    return 0;
}
