#include "RetinaFace.hpp"

// RetinaFace 标准步长和基础尺寸
const int STRIDES[3] = {8, 16, 32};
const int MIN_SIZES[3][2] = {{16, 32}, {64, 128}, {256, 512}};
const float VARIANCES[2] = {0.1f, 0.2f};

RetinaFace::RetinaFace(int input_w, int input_h) : width(input_w), height(input_h) {
    generate_anchors();
}

void RetinaFace::generate_anchors() {
    anchors.clear();
    for (int i = 0; i < 3; ++i) {
        int stride = STRIDES[i];
        int feature_map_w = std::ceil((float)width / stride);
        int feature_map_h = std::ceil((float)height / stride);

        for (int y = 0; y < feature_map_h; ++y) {
            for (int x = 0; x < feature_map_w; ++x) {
                for (int j = 0; j < 2; ++j) {
                    float min_size = MIN_SIZES[i][j];
                    AnchorBox anchor;
                    anchor.cx = (x + 0.5f) * stride / width;
                    anchor.cy = (y + 0.5f) * stride / height;
                    anchor.s_kx = min_size / width;
                    anchor.s_ky = min_size / height;
                    anchors.push_back(anchor);
                }
            }
        }
    }
}

float RetinaFace::calculate_iou(const FaceBox& a, const FaceBox& b) {
    float inter_x1 = std::max(a.x1, b.x1);
    float inter_y1 = std::max(a.y1, b.y1);
    float inter_x2 = std::min(a.x2, b.x2);
    float inter_y2 = std::min(a.y2, b.y2);

    float inter_area = std::max(0.0f, inter_x2 - inter_x1) * std::max(0.0f, inter_y2 - inter_y1);
    float area_a = (a.x2 - a.x1) * (a.y2 - a.y1);
    float area_b = (b.x2 - b.x1) * (b.y2 - b.y1);

    return inter_area / (area_a + area_b - inter_area);
}

void RetinaFace::nms(std::vector<FaceBox>& boxes, float iou_threshold) {
    // 按置信度从大到小排序
    std::sort(boxes.begin(), boxes.end(), [](const FaceBox& a, const FaceBox& b) {
        return a.score > b.score;
    });

    std::vector<FaceBox> result;
    std::vector<bool> merged(boxes.size(), false);

    for (size_t i = 0; i < boxes.size(); ++i) {
        if (merged[i]) continue;
        result.push_back(boxes[i]);
        for (size_t j = i + 1; j < boxes.size(); ++j) {
            if (merged[j]) continue;
            if (calculate_iou(boxes[i], boxes[j]) > iou_threshold) {
                merged[j] = true; // IoU 过大，认为是同一个脸，剔除
            }
        }
    }
    boxes = result;
}

std::vector<FaceBox> RetinaFace::decode_and_nms(float* loc_data, float* conf_data, float conf_threshold, float nms_threshold) {
    std::vector<FaceBox> valid_boxes;
    
    // 遍历所有先验框
    for (size_t i = 0; i < anchors.size(); ++i) {
        // conf_data 结构通常是 [背景概率, 人脸概率]
        float score = conf_data[i * 2 + 1]; 
        
        if (score > conf_threshold) {
            // 获取回归偏置
            float dx = loc_data[i * 4 + 0];
            float dy = loc_data[i * 4 + 1];
            float dw = loc_data[i * 4 + 2];
            float dh = loc_data[i * 4 + 3];

            // 核心公式：将偏置解码为真实的归一化坐标 (0~1 之间)
            float cx = anchors[i].cx + dx * VARIANCES[0] * anchors[i].s_kx;
            float cy = anchors[i].cy + dy * VARIANCES[0] * anchors[i].s_ky;
            float w = anchors[i].s_kx * std::exp(dw * VARIANCES[1]);
            float h = anchors[i].s_ky * std::exp(dh * VARIANCES[1]);

            FaceBox box;
            box.x1 = (cx - w / 2.0f) * width;
            box.y1 = (cy - h / 2.0f) * height;
            box.x2 = (cx + w / 2.0f) * width;
            box.y2 = (cy + h / 2.0f) * height;
            box.score = score;

            valid_boxes.push_back(box);
        }
    }

    nms(valid_boxes, nms_threshold);
    return valid_boxes;
}