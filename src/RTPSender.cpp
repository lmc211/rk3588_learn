#include "RTPSender.hpp"
#include <iostream>
#include <cstring>
#include <vector>
#include <chrono>
#include <sys/socket.h>
#include <unistd.h>

namespace {
void build_rtp_header(unsigned char *out, uint16_t seq_no, uint32_t timestamp, uint32_t ssrc, bool marker) {
    out[0] = 0x80;
    out[1] = static_cast<unsigned char>((marker ? 0x80 : 0x00) | 96);
    out[2] = static_cast<unsigned char>((seq_no >> 8) & 0xFF);
    out[3] = static_cast<unsigned char>(seq_no & 0xFF);
    out[4] = static_cast<unsigned char>((timestamp >> 24) & 0xFF);
    out[5] = static_cast<unsigned char>((timestamp >> 16) & 0xFF);
    out[6] = static_cast<unsigned char>((timestamp >> 8) & 0xFF);
    out[7] = static_cast<unsigned char>(timestamp & 0xFF);
    out[8] = static_cast<unsigned char>((ssrc >> 24) & 0xFF);
    out[9] = static_cast<unsigned char>((ssrc >> 16) & 0xFF);
    out[10] = static_cast<unsigned char>((ssrc >> 8) & 0xFF);
    out[11] = static_cast<unsigned char>(ssrc & 0xFF);
}

size_t find_start_code_len(const unsigned char *data, size_t len, size_t pos) {
    if (pos + 3 <= len && data[pos] == 0x00 && data[pos + 1] == 0x00 && data[pos + 2] == 0x01) {
        return 3;
    }
    if (pos + 4 <= len && data[pos] == 0x00 && data[pos + 1] == 0x00 && data[pos + 2] == 0x00 && data[pos + 3] == 0x01) {
        return 4;
    }
    return 0;
}

bool split_avcc_nalus(const unsigned char *data, size_t len,
                      std::vector<std::pair<const unsigned char*, size_t>> &nalus) {
    if (len < 5) {
        return false;
    }

    size_t pos = 0;
    while (pos + 4 <= len) {
        uint32_t nalu_len = (static_cast<uint32_t>(data[pos]) << 24) |
                            (static_cast<uint32_t>(data[pos + 1]) << 16) |
                            (static_cast<uint32_t>(data[pos + 2]) << 8) |
                            static_cast<uint32_t>(data[pos + 3]);
        pos += 4;

        if (nalu_len == 0 || pos + nalu_len > len) {
            nalus.clear();
            return false;
        }

        nalus.push_back({data + pos, nalu_len});
        pos += nalu_len;
    }

    return !nalus.empty();
}
}

RTPSender::RTPSender(){
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if(sockfd < 0){
        perror("Socket creation failed");
    }

    seq_no = 0;
    timestamp = 0;
    ssrc = 0x12345678;

    std::cout << "RTPSender 初始化成功，等待 RTSP 客户端接入..." << std::endl;

}

RTPSender::~RTPSender(){
    if(sockfd >= 0){
        close(sockfd);
    }
}

void RTPSender::add_client(const std::string& ip, int port){
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = inet_addr(ip.c_str()); 

    std::lock_guard<std::mutex> lock(client_mutex);
    clients.push_back(addr);
    std::cout << ">>> 增加视频流接收端: " << ip << ":" << port << " (当前总数: " << clients.size() << ")" << std::endl;
}

void RTPSender::remove_client(const std::string& ip, int port){
    std::lock_guard<std::mutex> lock(client_mutex);
    for(auto it = clients.begin(); it != clients.end(); ++it){
        if(it->sin_addr.s_addr == inet_addr(ip.c_str()) && it->sin_port == htons(port)){
            clients.erase(it);
            std::cout << "<<< 移除视频流接收端: " << ip << ":" << port << " (当前总数: " << clients.size() << ")" << std::endl;
            break;
        }
    }
}

void RTPSender::send_nalu(unsigned char* data, size_t len){
    if (!data || len < 1) {
        return;
    }

    std::vector<std::pair<const unsigned char*, size_t>> nalus;
    size_t pos = 0;
    while (pos < len) {
        size_t sc_len = find_start_code_len(data, len, pos);
        if (!sc_len) {
            ++pos;
            continue;
        }

        size_t nalu_start = pos + sc_len;
        size_t next = nalu_start;
        while (next < len && !find_start_code_len(data, len, next)) {
            ++next;
        }

        if (next > nalu_start) {
            nalus.push_back({data + nalu_start, next - nalu_start});
        }
        pos = next;
    }

    if (nalus.empty()) {
        split_avcc_nalus(data, len, nalus);
    }

    if (nalus.empty()) {
        nalus.push_back({data, len});
    }

    if (!ts_started) {
        ts_start = std::chrono::steady_clock::now();
        ts_started = true;
    }
    auto elapsed_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - ts_start).count();
    uint32_t current_ts = static_cast<uint32_t>((elapsed_us * 90) / 1000);
    timestamp = current_ts;

    for (size_t i = 0; i < nalus.size(); ++i) {
        const unsigned char *nalu_ptr = nalus[i].first;
        size_t nalu_size = nalus[i].second;
        if (nalu_size < 1) {
            continue;
        }

        bool marker_for_this_nalu = (i == nalus.size() - 1);
        unsigned char nalu_header = nalu_ptr[0];
        unsigned char nalu_type = static_cast<unsigned char>(nalu_header & 0x1F);

        if (nalu_type == 7) {
            cached_sps.assign(nalu_ptr, nalu_ptr + nalu_size);
        } else if (nalu_type == 8) {
            cached_pps.assign(nalu_ptr, nalu_ptr + nalu_size);
        }

        if (nalu_type == 5) {
            if (!cached_sps.empty()) {
                unsigned char sps_buf[1500];
                build_rtp_header(sps_buf, seq_no++, current_ts, ssrc, false);
                memcpy(sps_buf + 12, cached_sps.data(), cached_sps.size());
                std::lock_guard<std::mutex> lock(client_mutex);
                for(const auto& client_addr : clients){
                    sendto(sockfd, sps_buf, 12 + cached_sps.size(), 0,
                       (struct sockaddr*)&client_addr, sizeof(client_addr));
                }
            }
            if (!cached_pps.empty()) {
                unsigned char pps_buf[1500];
                build_rtp_header(pps_buf, seq_no++, current_ts, ssrc, false);
                memcpy(pps_buf + 12, cached_pps.data(), cached_pps.size());
                std::lock_guard<std::mutex> lock(client_mutex);
                for(const auto& client_addr : clients){
                    sendto(sockfd, pps_buf, 12 + cached_pps.size(), 0,
                       (struct sockaddr*)&client_addr, sizeof(client_addr));
                }
            }
        }

        if (nalu_size <= static_cast<size_t>(MAX_RTP_PAYLOAD)) {
            unsigned char buffer[1500];
            build_rtp_header(buffer, seq_no++, current_ts, ssrc, marker_for_this_nalu);
            memcpy(buffer + 12, nalu_ptr, nalu_size);
            std::lock_guard<std::mutex> lock(client_mutex);
                for(const auto& client_addr : clients){
                    sendto(sockfd, buffer, 12 + nalu_size, 0,
                        (struct sockaddr*)&client_addr, sizeof(client_addr));
                }
            
        } else {
            const size_t max_fragment = static_cast<size_t>(MAX_RTP_PAYLOAD - 2);
            const unsigned char *payload_ptr = nalu_ptr + 1;
            size_t payload_remain = nalu_size - 1;
            bool start = true;

            while (payload_remain > 0) {
                size_t current_chunk = (payload_remain > max_fragment) ? max_fragment : payload_remain;
                bool is_last_fragment = (payload_remain <= max_fragment);
                bool marker = marker_for_this_nalu && is_last_fragment;

                unsigned char buffer[1500];
                build_rtp_header(buffer, seq_no++, current_ts, ssrc, marker);

                unsigned char fu_indicator = static_cast<unsigned char>((nalu_header & 0xE0) | 28);
                unsigned char fu_header = static_cast<unsigned char>(nalu_header & 0x1F);
                if (start) fu_header |= 0x80;
                if (is_last_fragment) fu_header |= 0x40;

                buffer[12] = fu_indicator;
                buffer[13] = fu_header;
                memcpy(buffer + 14, payload_ptr, current_chunk);
                std::lock_guard<std::mutex> lock(client_mutex);
                for(const auto& client_addr : clients){
                    sendto(sockfd, buffer, 14 + current_chunk, 0,
                       (struct sockaddr*)&client_addr, sizeof(client_addr));

                }
                start = false;
                payload_ptr += current_chunk;
                payload_remain -= current_chunk;
            }
        }
    }

}