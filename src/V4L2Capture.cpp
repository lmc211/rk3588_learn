#include "V4L2Capture.hpp"
#include <iostream>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <cstring>

V4L2Capture::V4L2Capture(const std::string &dev, int w, int h)
    : dev_name(dev), width(w), height(h)  {}
V4L2Capture::~V4L2Capture(){
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    ioctl(fd, VIDIOC_STREAMOFF, &type);

    for(auto &buf : buffers){
        if(buf.start){
            munmap(buf.start, buf.length);
        }
        close(buf.dbuf_fd);
    }
    if(fd >= 0){
        close(fd);
    }
}

bool V4L2Capture::init(){
    fd = open(dev_name.c_str(), O_RDWR | O_NONBLOCK);
    if(fd < 0){
        perror("Open V4L2 device failed");
        return false;
    }

    struct v4l2_capability cap;
    if(ioctl(fd, VIDIOC_QUERYCAP, &cap) < 0){
        return false;
    }
    if(!(cap.capabilities & V4L2_CAP_VIDEO_CAPTURE_MPLANE)){
        std::cerr << "设备不支持 Multi-planar 采集" << std::endl;
        return false;
    }
    return set_format() && request_buffers();
}

// 设置 NV12 格式
bool V4L2Capture::set_format(){
    struct v4l2_format fmt {};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    fmt.fmt.pix_mp.width = width;
    fmt.fmt.pix_mp.height = height;
    fmt.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12;
    fmt.fmt.pix_mp.field = V4L2_FIELD_NONE;
    fmt.fmt.pix_mp.num_planes = 1;

    if(ioctl(fd, VIDIOC_S_FMT, &fmt) < 0){
        perror("VIDIOC_S_FMT failed");
        return false;
    }

    std::cout<<"V4L2 报告的真实步长 (BytesPerLine): "<<fmt.fmt.pix_mp.plane_fmt[0].bytesperline<<std::endl;

    return true;
} 

// 申请并导出 DMA-BUF
bool V4L2Capture::request_buffers(){
    struct v4l2_requestbuffers req {};
    req.count = buffer_count;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    req.memory = V4L2_MEMORY_MMAP;

    if(ioctl(fd, VIDIOC_REQBUFS, &req) < 0){
        return false;
    }

    for(int i = 0; i < buffer_count; i++){
        struct v4l2_buffer v4l_buf {};
        struct v4l2_plane planes[1] {};
        v4l_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        v4l_buf.memory = V4L2_MEMORY_MMAP;
        v4l_buf.index = i;
        v4l_buf.m.planes = planes;
        v4l_buf.length = 1;

        if(ioctl(fd, VIDIOC_QUERYBUF, &v4l_buf) < 0){
            return false;
        }

        VideoBuffer buffer;
        buffer.length = v4l_buf.m.planes[0].length;
        // 映射内存（用于 CPU 访问调试）
        buffer.start = mmap(NULL, buffer.length, PROT_READ | PROT_WRITE, MAP_SHARED, 
                            fd, v4l_buf.m.planes[0].m.mem_offset);

        struct v4l2_exportbuffer expbuf {};
        expbuf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        expbuf.index = i;
        if(ioctl(fd, VIDIOC_EXPBUF, &expbuf) < 0){
            return false;
        }

        buffer.dbuf_fd = expbuf.fd;
        buffers.push_back(buffer);

        if(ioctl(fd, VIDIOC_QBUF, &v4l_buf) < 0){
            return  false;
        }
    }
    return true;
} 

// 开启流采集
bool V4L2Capture::start_streaming(){
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    if(ioctl(fd, VIDIOC_STREAMON, &type) < 0){
        perror("VIDIOC_STREAMON failed");
        return false;
    }
    return true;
} 

 // 抓取一帧，返回对应的 FD
int V4L2Capture::get_frame(int& buf_index){
    struct v4l2_buffer v4l_buf {};
    struct v4l2_plane planes[1] {};
    v4l_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    v4l_buf.memory = V4L2_MEMORY_MMAP;
    v4l_buf.length = 1;
    v4l_buf.m.planes = planes;
    
    if(ioctl(fd, VIDIOC_DQBUF, &v4l_buf) < 0){
        return -1;
    }

    buf_index = v4l_buf.index;
    return buffers[buf_index].dbuf_fd;
}

 // 放回缓冲区
void V4L2Capture::release_frame(int buf_index){
    struct v4l2_buffer v4l_buf {};
    struct v4l2_plane planes[1] {};
    v4l_buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    v4l_buf.memory = V4L2_MEMORY_MMAP;
    v4l_buf.index = buf_index;
    v4l_buf.length = 1;
    v4l_buf.m.planes = planes;

    // 重新入队，循环使用
    ioctl(fd, VIDIOC_QBUF, &v4l_buf);
}