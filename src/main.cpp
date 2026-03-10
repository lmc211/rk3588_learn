#include <iostream>
#include "V4L2Capture.hpp"
#include "MPPEncoder.hpp"
#include "RTPSender.hpp"
#include "RTSPServer.hpp"
#include "RGAHandler.hpp"
#include "NPUHandler.hpp"
#include "RetinaFace.hpp"

int main() {
    int width = 1280, height = 720;
    int ai_width = 640, ai_height = 640;

    // 1. 初始化硬件模块
    V4L2Capture cap("/dev/video22", width, height);
    MPPEncoder encoder;
    RGAHandler rga_handler(width, height, ai_width, ai_height);
    NPUHandler npu;
    
    // 2. 初始化网络中心 (不再写死目标 IP)
    RTPSender sender; 
    RTSPServer rtsp_server(8554, &sender); 
    
    if (!cap.init() || !cap.start_streaming() || !encoder.init(MPP_VIDEO_CodingAVC, width, height)) {
        return -1;
    }
    if(!npu.init_model("../model/retinaface.rknn")){ 
        return -1;
    }

    // 启动 RTSP 监听
    rtsp_server.start();

    std::cout << "--- 智能视频分析网关已就绪 ---" << std::endl;
    std::cout << "请在 VLC 中打开: rtsp://<RK3588_IP>:8554/test" << std::endl;

    // 3. 核心流水线
    while (true) {
        int buf_index = -1;
        int dbuf_fd = cap.get_frame(buf_index); 

        if (dbuf_fd >= 0) {
            // A. RGA 缩放转码 -> B. NPU 目标检测 -> C. OSD 硬件画框
            if(rga_handler.convert_nv12_to_rgb(dbuf_fd)){
                unsigned char* rgb_data = rga_handler.get_rgb_buffer();
                if(rgb_data != nullptr){
                    std::vector<FaceBox> faces = npu.infer(rgb_data, ai_width, ai_height, 3);
                    
                    for (const auto& face : faces) {
                        int face_w = face.x2 - face.x1;
                        int face_h = face.y2 - face.y1;
                        int mapped_x = static_cast<int>(face.x1 * (width * 1.0f / ai_width));
                        int mapped_y = static_cast<int>(face.y1 * (height * 1.0f / ai_height));
                        int mapped_w = static_cast<int>(face_w * (width * 1.0f / ai_width));
                        int mapped_h = static_cast<int>(face_h * (height * 1.0f / ai_height));

                        rga_handler.draw_bounding_box(dbuf_fd, mapped_x, mapped_y, mapped_w, mapped_h, 4);
                    }
                }
            }

            // D. MPP 硬件编码
            encoder.encode_frame(dbuf_fd, width * height * 1.5, [&](unsigned char* data, size_t len) {
                // E. 多路 RTP 分发 (内部已加锁并只发给在线客户端)
                sender.send_nalu(data, len);
            });

            cap.release_frame(buf_index);
        }
    }
    
    rtsp_server.stop();
    return 0;
}