#ifndef RETINAFACE_HPP
#define RETINAFACE_HPP

#include <vector>
#include <cmath>
#include <algorithm>

// 最终输出的人脸框结构
struct FaceBox {
    float x1;
    float y1;
    float x2;
    float y2;
    float score;
};

// 先验框 (Anchor) 结构
struct AnchorBox {
    float cx;
    float cy;
    float s_kx;
    float s_ky;
};

class RetinaFace {
public:
    RetinaFace(int input_w = 640, int input_h = 640);
    ~RetinaFace() = default;

    // 核心解码与后处理函数
    // 假设模型输出被合并为: loc_data (位置), conf_data (置信度)
    std::vector<FaceBox> decode_and_nms(float* loc_data, float* conf_data, float conf_threshold = 0.5f, float nms_threshold = 0.4f);

private:
    int width;
    int height;
    std::vector<AnchorBox> anchors;

    void generate_anchors();
    float calculate_iou(const FaceBox& a, const FaceBox& b);
    void nms(std::vector<FaceBox>& input_boxes, float iou_threshold);
};

#endif