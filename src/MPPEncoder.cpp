#include "MPPEncoder.hpp"



MPPEncoder::MPPEncoder(){

}
MPPEncoder::~MPPEncoder(){
    if(ctx){
        mpp_destroy(ctx);
        if (buf_grp){
            mpp_buffer_group_put(buf_grp);
        }
        std::cout<<"MPP 编码器资源已释放。"<<std::endl;
    }
}
    
bool MPPEncoder::init(MppCodingType type, int w, int h){
    width = w;
    height = h;

    MPP_RET ret = mpp_create(&ctx, &mpi);
    if (ret != MPP_OK) {
        std::cerr << "错误：mpp_create 失败！" << std::endl;
        return false;
    }

    ret = mpp_init(ctx, MPP_CTX_ENC, type);
    if (ret != MPP_OK) {
        std::cerr << "错误：mpp_init 失败！" << std::endl;
        return false;
    }
    std::cout << "MPP 编码器初始化成功，协议类型: " << type << std::endl;

    if (mpp_buffer_group_get_external(&buf_grp, MPP_BUFFER_TYPE_DMA_HEAP) != MPP_OK) {
        std::cerr << "申请外部 BufferGroup 失败" << std::endl;
        return false;
    }

    set_config();
    std::cout << "MPP 编码器初始化并配置完成。" << std::endl;

    return true;
}

void MPPEncoder::set_config(){
    int align_w = (width + 15) & (~15); 
    int align_h = (height + 15) & (~15);

    MppEncPrepCfg prep_cfg {};
    prep_cfg.change = MPP_ENC_PREP_CFG_CHANGE_INPUT | MPP_ENC_PREP_CFG_CHANGE_FORMAT;
    prep_cfg.width = width;
    prep_cfg.height = height;
    prep_cfg.hor_stride = align_w;
    prep_cfg.ver_stride = align_h;
    prep_cfg.format = MPP_FMT_YUV420SP;
    mpi->control(ctx, MPP_ENC_SET_PREP_CFG, &prep_cfg);

    MppEncRcCfg rc_cfg {};
    rc_cfg.change = MPP_ENC_RC_CFG_CHANGE_ALL;
    rc_cfg.rc_mode = MPP_ENC_RC_MODE_CBR;
    rc_cfg.fps_in_flex = 0;
    rc_cfg.fps_in_num = 10;
    rc_cfg.fps_in_denorm = 1;
    rc_cfg.fps_out_flex = 0;
    rc_cfg.fps_out_num = 10;
    rc_cfg.fps_out_denorm = 1;
    rc_cfg.gop = 20;
    rc_cfg.bps_target = 1 * 1024 * 1024;
    rc_cfg.bps_max = 2 * 1024 * 1024;
    rc_cfg.bps_min = 512 * 1024;
    mpi->control(ctx, MPP_ENC_SET_RC_CFG, &rc_cfg);

    MppEncHeaderMode header_mode = MPP_ENC_HEADER_MODE_EACH_IDR;
    mpi->control(ctx, MPP_ENC_SET_HEADER_MODE, &header_mode);

    MppEncCodecCfg codec_cfg {};
    codec_cfg.coding = MPP_VIDEO_CodingAVC;
    codec_cfg.h264.change = MPP_ENC_H264_CFG_CHANGE_PROFILE |
                            MPP_ENC_H264_CFG_CHANGE_ENTROPY |
                            MPP_ENC_H264_CFG_CHANGE_TRANS_8x8;
    codec_cfg.h264.stream_type = 0;
    codec_cfg.h264.profile = 66;
    codec_cfg.h264.level = 51;
    codec_cfg.h264.entropy_coding_mode = 0;
    codec_cfg.h264.cabac_init_idc = 0;
    codec_cfg.h264.transform8x8_mode = 0;
    mpi->control(ctx, MPP_ENC_SET_CODEC_CFG, &codec_cfg);
}

void MPPEncoder::encode_frame(int buffer_fd, size_t size, EncCallback callback) {
    int align_w = (width + 15) & (~15); 
    int align_h = (height + 15) & (~15);
    
    MppFrame frame = nullptr;
    MppPacket packet = nullptr;
    MppBuffer mpp_buf = nullptr;

    MppBufferInfo info {};
    info.type = MPP_BUFFER_TYPE_DMA_HEAP;
    info.size = size;
    info.fd = buffer_fd;

    mpp_buffer_import_with_tag(buf_grp, &info, &mpp_buf, MODULE_TAG, __FUNCTION__);

    mpp_frame_init(&frame);
    mpp_frame_set_width(frame, width);
    mpp_frame_set_height(frame, height);
    mpp_frame_set_hor_stride(frame, align_w);
    mpp_frame_set_ver_stride(frame, align_h);
    mpp_frame_set_offset_x(frame, 0);
    mpp_frame_set_offset_y(frame, 0);
    mpp_frame_set_buffer(frame, mpp_buf);
    mpp_frame_set_fmt(frame, MPP_FMT_YUV420SP);

    mpi->encode_put_frame(ctx, frame);

    while (mpi->encode_get_packet(ctx, &packet) == MPP_OK && packet) {
        unsigned char *data = (unsigned char*)mpp_packet_get_data(packet);
        size_t len = mpp_packet_get_length(packet);

        if (callback) {
            callback(data, len);
        }

        mpp_packet_deinit(&packet);
        packet = nullptr;
    }

    if (frame) mpp_frame_deinit(&frame);
    if (mpp_buf) mpp_buffer_put(mpp_buf);

}