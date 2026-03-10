#ifndef V4L2_CAPTURE_HPP
#define V4L2_CAPTURE_HPP

#include <string>
#include <vector>
#include <linux/videodev2.h>

struct VideoBuffer{
    void* start;
    size_t length;
    int dbuf_fd;
};

class V4L2Capture
{
private:
    std::string dev_name;
    int fd = -1;
    int width, height;
    int buffer_count = 4; // 申请 4 个缓冲区循环使用
    

    bool set_format(); // 设置 NV12 格式
    bool request_buffers(); // 申请并导出 DMA-BUF(让不同的硬件模块（摄像头、显卡、编码器、屏幕）共享同一块物理内存，而不需要 CPU 参与搬运。)

public:
    V4L2Capture(const std::string &dev, int w, int h);
    ~V4L2Capture();
    std::vector<VideoBuffer> buffers;

    bool init();
    bool start_streaming(); // 开启流采集
    int get_frame(int &buf_index); // 抓取一帧，返回对应的 FD
    void release_frame(int buf_index); // 放回缓冲区

};

#endif