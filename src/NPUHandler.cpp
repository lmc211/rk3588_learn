#include "NPUHandler.hpp"
#include <fstream>
#include <cstring>

NPUHandler::NPUHandler()
    : ctx(0), model_data(nullptr), model_size(0){}

NPUHandler::~NPUHandler(){
    if(ctx){
        rknn_destroy(ctx);
    }
    if(model_data){
        free(model_data);
        model_data = nullptr;
    }
    std::cout<< "NPU资源已被释放" <<std::endl;
}

unsigned char* NPUHandler::load_model(const char* filename, int* model_size){
    std::ifstream file(filename, std::ios_base::in | std::ios_base::binary);
    if(!file.is_open()){
        std::cerr << "无法打开模型文件: " << filename << std::endl;
        return nullptr;
    }

    file.seekg(0, std::ios::end);
    *model_size = file.tellg();
    file.seekg(0, std::ios::beg);

    unsigned char* data = (unsigned char*)malloc(*model_size);
    file.read((char*)data, *model_size);
    file.close();
    return data;
}

bool NPUHandler::init_model(const std::string& model_path){
    model_data = load_model(model_path.c_str(), &model_size);
    if(!model_data){
        return false;
    }

    int ret = rknn_init(&ctx, model_data, model_size, 0, nullptr);
    if (ret < 0) {
        std::cerr << "rknn_init 失败! 错误码: " << ret << std::endl;
        return false;
    }

    rknn_sdk_version version;
    ret = rknn_query(ctx, RKNN_QUERY_SDK_VERSION, &version, sizeof(rknn_sdk_version));
    if (ret == RKNN_SUCC) {
        std::cout << "RKNN 模型加载成功! API 版本: " << version.api_version 
                  << " 驱动版本: " << version.drv_version << std::endl;
    }

    return true;
}

std::vector<FaceBox> NPUHandler::infer(unsigned char* rgb_data, int width, int height, int channel){
    rknn_input inputs[1];

    memset(inputs, 0,  sizeof(inputs));
    inputs[0].index = 0;
    inputs[0].size = height * width * channel;
    inputs[0].type = RKNN_TENSOR_UINT8;
    inputs[0].fmt = RKNN_TENSOR_NHWC;
    inputs[0].pass_through = 0;
    inputs[0].buf = rgb_data;

    rknn_inputs_set(ctx, 1, inputs);
    
    rknn_run(ctx, nullptr);
    
    rknn_output outputs[3];
    memset(outputs, 0, sizeof(outputs));
    outputs[0].want_float = 1;
    outputs[1].want_float = 1;
    outputs[2].want_float = 1;

    rknn_outputs_get(ctx, 3, outputs, nullptr);
    
    // 提取浮点指针
    float* loc_data = (float*)outputs[0].buf;
    float* conf_data = (float*)outputs[1].buf;

    // 实例化并调用我们刚写的后处理
    RetinaFace retina(width, height);
    std::vector<FaceBox> faces = retina.decode_and_nms(loc_data, conf_data, 0.6f, 0.4f);
    std::cout<< "NPU 推理完成！获取到输出大小:" << outputs[0].size << " 字节"<< std::endl;

    rknn_outputs_release(ctx, 3, outputs);
    return faces;
}