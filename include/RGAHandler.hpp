#ifndef RGAHANDLER_HPP
#define RGAHANDLER_HPP

#include <iostream>
#include <rga/RgaApi.h>
#include <rga/im2d.h>

class RGAHandler
{
private:
    int src_width;
    int src_height;
    int dst_width;
    int dst_height;

    void* dst_buf;
    size_t dst_size;


public:
    RGAHandler(int src_w, int src_h, int dst_w, int dst_h);
    ~RGAHandler();

    bool draw_bounding_box(int fd, int x, int y, int w, int h, int thickness);

    bool convert_nv12_to_rgb(int src_fd);

    unsigned char* get_rgb_buffer() const {
        return (unsigned char*)dst_buf;
    }
    size_t get_rgb_size() const {
        return dst_size;
    }
};

#endif