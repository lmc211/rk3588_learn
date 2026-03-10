#include "RGAHandler.hpp"
#include <cstring>
#include <cstdlib>

RGAHandler::RGAHandler(int src_w, int src_h, int dst_w, int dst_h)
    :src_width(src_w), src_height(src_h), dst_width(dst_w), dst_height(dst_h) {
        dst_size = src_width * src_height * 3;
        dst_buf = malloc(dst_size);

        if(!dst_buf){
            std::cerr<<"RGA 目标内存分配失败！"<<std::endl;
        }
}
RGAHandler::~RGAHandler(){
    if(dst_buf){
        free(dst_buf);
        dst_buf = nullptr;
    }
}

bool RGAHandler::draw_bounding_box(int fd, int x, int y, int w, int h, int thickness){
    if(fd < 0){
        return false;
    }

    rga_buffer_t img = wrapbuffer_fd(fd, src_width, src_height, RK_FORMAT_YCbCr_420_SP);
    img.wstride = src_width;
    img.hstride = src_height;

    uint32_t color = 0x0000FF00;

    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x + w > src_width) w = src_width - x;
    if (y + h > src_height) h = src_height - y;

    im_rect rect_top = {x, y, w, thickness};
    im_rect rect_bottom = {x, y + h - thickness, w, thickness};
    im_rect rect_left = {x, y, thickness, h};
    im_rect rect_right = {x + w - thickness, y, thickness, h};

    imfill(img, rect_top, color);
    imfill(img, rect_bottom, color);
    imfill(img, rect_left, color);
    imfill(img, rect_right, color);

    return true;


}

bool RGAHandler::convert_nv12_to_rgb(int src_fd){
    if(!dst_buf || src_fd < 0){
        return false;
    }
    rga_buffer_t src_img = wrapbuffer_fd(src_fd, src_width, src_height, RK_FORMAT_YCbCr_420_SP);
    rga_buffer_t dst_img = wrapbuffer_virtualaddr(dst_buf, dst_width, dst_height, RK_FORMAT_RGB_888);

    src_img.wstride = src_width;
    src_img.hstride = src_height;
    dst_img.wstride = dst_width;
    dst_img.hstride = dst_height;

    IM_STATUS STATUS = imcvtcolor(src_img, dst_img, src_img.format, dst_img.format);
    if(STATUS != IM_STATUS_SUCCESS){
        std::cerr << "RGA 转换失败, 错误码: " << imStrError(STATUS) << std::endl;
        return false;
    }
    return true;
}
