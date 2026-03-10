#ifndef RTP_PACKET_HPP
#define RTP_PACKET_HPP

#include <stdint.h>
#include <arpa/inet.h>

struct RTPHeader
{
#if __BYTE_ORDER == __LITTLE_ENDIAN
    uint8_t csrc_count : 4;
    uint8_t padding : 1;
    uint8_t external : 1;
    uint8_t version : 2;

    uint8_t marker : 1;
    uint8_t payload_type : 7;
#elif __BYTE_ORDER == __BIG_ENDIAN
    uint8_t version : 2;
    uint8_t padding : 1;
    uint8_t extension : 1;
    uint8_t csrc_count : 4;
    
    uint8_t marker : 1;
    uint8_t payload_type : 7;
#endif
    uint16_t seq_no;
    uint32_t timestamp;
    uint32_t ssrc;

void to_network_order(uint16_t sn, uint32_t ts, uint32_t ssrc_id, bool m) {
    // 1. 处理位域 
    this->version = 2;              // 固定为 2
    this->padding = 0;
    this->external = 0;
    this->csrc_count = 0;
    this->payload_type = 96;        // H.264 动态负载类型
    this->marker = m ? 1 : 0;       // 只有一帧的最后一个包 Marker 为 1

    // 2. 处理多字节整型 (小端转网络大端)
    this->seq_no = htons(sn);       // 16位翻转
    this->timestamp = htonl(ts);    // 32位翻转
    this->ssrc = htonl(ssrc_id);    // 32位翻转
}
} __attribute__((packed));

#endif