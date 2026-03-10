#ifndef RTP_SENDER_HPP
#define RTP_SENDER_HPP

#include <stdint.h>
#include <string>
#include <fstream>
#include <vector>
#include <chrono>
#include <mutex>
#include <netinet/in.h>
#include "RTPPacket.hpp"

// FU-A 分片必须的两个头部结构
struct FU_Indicator
{
   uint8_t type : 5; 
   uint8_t nri : 2;  // NALU 重要性
   uint8_t f : 1;     
};

struct FU_Header
{
   uint8_t type : 5; // NALU 类型
   uint8_t r : 1;    // 保留位，必须为 0
   uint8_t e : 1;    // End bit，最后一个分片置 1
   uint8_t s : 1;    // Start bit，第一个分片置 1
};

class RTPSender {
public:
    RTPSender();
    ~RTPSender();

    // 核心函数：发送一个 NALU 单元
    void send_nalu(unsigned char* data, size_t len);

    void add_client(const std::string& ip, int port);
    void remove_client(const std::string& ip, int port);

private:
    int sockfd;

    uint16_t seq_no;     // 每包 +1
    uint32_t timestamp;  // 时间戳，随帧率增长
    uint32_t ssrc;       // 同步源 ID
    bool ts_started = false;
    std::chrono::steady_clock::time_point ts_start;
    std::vector<unsigned char> cached_sps;
    std::vector<unsigned char> cached_pps;

    std::vector<struct sockaddr_in> clients;
    std::mutex client_mutex;

    // RTP 包最大载荷限制 (MTU 1500 - IP头 20 - UDP头 8 - RTP头 12 = 1460)
    // 为了安全，我们通常取 1400
    const int MAX_RTP_PAYLOAD = 800; 
};
#endif