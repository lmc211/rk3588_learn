#ifndef NPUHANDLER_HPP
#define NPUHANDLER_HPP

#include <iostream>
#include <vector>
#include <string>
#include "rknn_api.h"
#include "RetinaFace.hpp"

class NPUHandler
{
private:
    rknn_context ctx;
    unsigned char* model_data;
    int model_size;

    //读取模型文件到内存
    unsigned char* load_model(const char* filename, int* model_size);
public:
    NPUHandler();
    ~NPUHandler();

    bool init_model(const std::string& model_path);
    std::vector<FaceBox> infer(unsigned char* rgb_data, int width, int height, int channel);

};

#endif