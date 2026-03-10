#ifndef MPP_ENCODER_HPP
#define MPP_ENCODER_HPP

#include <iostream>
#include <string.h>
#include <fstream>
#include <rockchip/rk_mpi.h>
#include <rockchip/mpp_buffer.h>
#include <functional>

using EncCallback = std::function<void(unsigned char*, size_t)>;

class MPPEncoder
{
private:
    MppCtx ctx = nullptr; // MPP 上下文句柄
    MppApi *mpi = nullptr; // MPP API 接口句柄
    MppBufferGroup buf_grp = nullptr;

    int height = 2160;
    int width = 3840;

    void set_config();

public:
    MPPEncoder();
    ~MPPEncoder();
    
    bool init(MppCodingType type, int w, int h);
    void encode_frame(int buffer_fd, size_t size, EncCallback callback);
};



#endif
