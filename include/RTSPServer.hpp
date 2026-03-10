#ifndef RTSPSEVER_HPP
#define RTSPSEVER_HPP

#include <string>
#include <thread>
#include <atomic>
#include <map>
#include "RTPSender.hpp"

struct ClientSession {
    std::string ip;
    int rtp_port;
    std::string session_id;
};

class RTSPServer{

public:
    RTSPServer(int port, RTPSender* sender);
    ~RTSPServer();
    void start();
    void stop();

private:
    int sever_fd;
    int rtsp_port;
    int epoll_fd;
    std::atomic<bool> running;
    std::thread listen_thread;
    RTPSender* rtp_sender;

    std::map<int, ClientSession> client_sessions;

    void set_nonblocking(int fd);
    void handle_client_data(int client_fd);

};

#endif