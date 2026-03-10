#include "RTSPServer.hpp"
#include <iostream>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/epoll.h>
#include <cstring>
#include <ctime>

RTSPServer::RTSPServer(int port, RTPSender* sender)
    :rtsp_port(port), rtp_sender(sender), running(false) {}

RTSPServer::~RTSPServer(){
    stop();
}

void RTSPServer::set_nonblocking(int fd){
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

void RTSPServer::start(){
    running = true;
    listen_thread = std::thread([this](){
        sever_fd = socket(AF_INET, SOCK_STREAM, 0);
        int opt = 1;
        setsockopt(sever_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
        set_nonblocking(sever_fd);

        struct sockaddr_in address;
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = INADDR_ANY;
        address.sin_port = htons(rtsp_port);
        bind(sever_fd, (struct sockaddr*)&address, sizeof(address));
        listen(sever_fd, SOMAXCONN);

        epoll_fd = epoll_create1(0);
        struct epoll_event event, events[64];
        event.data.fd = sever_fd;
        event.events = EPOLLIN | EPOLLET;
        epoll_ctl(epoll_fd, EPOLL_CTL_ADD, sever_fd, &event);

        std::cout<<"RTSP服务端已启动，端口："<< rtsp_port << std::endl;

        while(running){
            int num_events = epoll_wait(epoll_fd, events, 64, 1000);
            for(int i = 0; i < num_events; i++){
                if(events[i].data.fd == sever_fd){
                    while(true){
                        struct sockaddr_in client_addr;
                        socklen_t client_len = sizeof(client_addr);
                        int client_fd = accept(sever_fd, (struct sockaddr*)&client_addr, &client_len);
                        if(client_fd < 0){
                            break;
                        }
                        set_nonblocking(client_fd);
                        struct epoll_event client_ev;
                        client_ev.data.fd = client_fd;
                        client_ev.events = EPOLLIN | EPOLLET |EPOLLHUP;
                        epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &client_ev);
                    }        
                }else{
                    int client_fd = events[i].data.fd;
                    if(events[i].events & (EPOLLHUP | EPOLLRDHUP | EPOLLERR)){
                        if(client_sessions.count(client_fd)){
                            auto info = client_sessions[client_fd];
                            rtp_sender->remove_client(info.ip, info.rtp_port);
                            client_sessions.erase(client_fd);
                        }
                        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client_fd, nullptr);
                        close(client_fd);
                    }else if(events[i].events & EPOLLIN){
                        handle_client_data(client_fd);
                    }
                }
            }
        }
    });
}


void RTSPServer::handle_client_data(int client_fd){
    char buffer[2048] = {0};
    int bytes_read = read(client_fd, buffer, sizeof(buffer) - 1);
    if(bytes_read <= 0){
        if(client_sessions.count(client_fd)){
            auto info = client_sessions[client_fd];
            rtp_sender->remove_client(info.ip, info.rtp_port);
            client_sessions.erase(client_fd);
        }
        epoll_ctl(epoll_fd, EPOLL_CTL_DEL, client_fd, nullptr);
        close(client_fd);
        return;
    }

    std::string request(buffer);
    std::string response = "";

    struct sockaddr_in peer_addr;
    socklen_t peer_len = sizeof(peer_addr);
    getpeername(client_fd, (struct sockaddr*)&peer_addr, &peer_len);
    std::string client_ip = inet_ntoa(peer_addr.sin_addr);

    int cseq = 0;
    size_t cseq_pos = request.find("CSeq: ");
    if(cseq_pos != std::string::npos){
        cseq = std::stoi(request.substr(cseq_pos + 6));
    }

    if(request.find("OPTIONS") == 0){
        response = "RTSP/1.0 200 OK\r\n"
                    "CSeq: " + std::to_string(cseq) + "\r\n"
                    "Public: OPTIONS, DESCRIBE, SETUP, TEARDOWN, PLAY\r\n\r\n";
    }
    else if (request.find("DESCRIBE") == 0) {
        std::string sdp = "v=0\r\no=- 0 0 IN IP4 0.0.0.0\r\ns=RK3588_AI_NVR\r\nc=IN IP4 0.0.0.0\r\nt=0 0\r\nm=video 0 RTP/AVP 96\r\na=rtpmap:96 H264/90000\r\na=fmtp:96 packetization-mode=1\r\n";
        response = "RTSP/1.0 200 OK\r\n"
                    "CSeq: " + std::to_string(cseq) + "\r\n"
                    "Content-Type: application/sdp\r\n"
                    "Content-Length: " + std::to_string(sdp.length()) + "\r\n\r\n" + sdp;
    }
    else if(request.find("SETUP") == 0){
        size_t pos = request.find("client_port=");
        if (pos != std::string::npos) {
            int client_rtp_port = std::stoi(request.substr(pos + 12, request.find("-", pos) - (pos + 12)));
            std::string unique_session_id = std::to_string(time(NULL)) + std::to_string(client_fd);
            client_sessions[client_fd] = {client_ip, client_rtp_port, unique_session_id};
            response = "RTSP/1.0 200 OK\r\n"
                        "CSeq: " + std::to_string(cseq) + "\r\n"
                        "Transport: RTP/AVP;unicast;client_port=" + std::to_string(client_rtp_port) + "-" + std::to_string(client_rtp_port + 1) + "\r\n"
                        "Session: " + unique_session_id + "\r\n\r\n";
        }
        
    }
    else if(request.find("PLAY") == 0){
        if(client_sessions.count(client_fd)){
            rtp_sender->add_client(client_sessions[client_fd].ip, client_sessions[client_fd].rtp_port);
            std::string current_session = client_sessions[client_fd].session_id;
            response = "RTSP/1.0 200 OK\r\n"
                        "CSeq: " + std::to_string(cseq) + "\r\n"
                        "Session: " + current_session + "\r\n\r\n";
        }
    }
    else if(request.find("TEARDOWN") == 0){
       if (client_sessions.count(client_fd)) {
            auto info = client_sessions[client_fd];
            std::string current_session = client_sessions[client_fd].session_id;
            rtp_sender->remove_client(info.ip, info.rtp_port);
            client_sessions.erase(client_fd);
            response = "RTSP/1.0 200 OK\r\n"
                        "CSeq: " + std::to_string(cseq) + "\r\n"
                        "Session: " + current_session + "\r\n\r\n";
        } else {
            response = "RTSP/1.0 200 OK\r\n"
                        "CSeq: " + std::to_string(cseq) + "\r\n\r\n";
        }
    }

    if (!response.empty()) {
        ssize_t written = write(client_fd, response.c_str(), response.size());
        if (written < 0) {
            std::cerr << "RTSP 响应发送失败，fd=" << client_fd << std::endl;
        }
    }
}

void RTSPServer::stop(){
    running = false;
    if(listen_thread.joinable()){
        listen_thread.join();
    }
}
