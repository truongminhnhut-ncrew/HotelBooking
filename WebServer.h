// WebServer.h - Web server HTTP tối giản bằng C++ (chỉ nghe ở 127.0.0.1, không cần thư viện ngoài)
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef _MSC_VER
#pragma comment(lib, "ws2_32.lib")
#endif
typedef SOCKET sock_t;
#else
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int sock_t;
#define INVALID_SOCKET (-1)
#define closesocket close
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include "Common.h"

struct HttpRequest {
    std::string method, path, body;
    std::map<std::string, std::string> headers, params;  // tên header viết thường
    std::string param(const std::string& k) const { auto it = params.find(k); return it == params.end() ? "" : it->second; }
};
struct HttpResponse {
    int status = 200;
    std::string type = "application/json; charset=utf-8";
    std::string body;
};

class HttpServer {
private:
    int port_;
    std::function<HttpResponse(const HttpRequest&)> handler_;
    std::mutex mu_;  // chỉ cho một yêu cầu thao tác lên Hotel tại một thời điểm

    static std::string urlDecode(const std::string& s) {
        std::string o;
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '+') o += ' ';
            else if (s[i] == '%' && i + 2 < s.size()) {
                std::string h = s.substr(i + 1, 2);
                char* e = nullptr;
                long v = std::strtol(h.c_str(), &e, 16);
                if (*e == 0) { o += static_cast<char>(v); i += 2; } else o += '%';
            } else o += s[i];
        }
        return o;
    }
    static void parseParams(const std::string& s, std::map<std::string, std::string>& out) {
        for (const auto& kv : util::split(s, '&')) {
            size_t eq = kv.find('=');
            if (eq != std::string::npos) out[urlDecode(kv.substr(0, eq))] = urlDecode(kv.substr(eq + 1));
        }
    }
    static bool readRequest(sock_t c, HttpRequest& r) {
        std::string buf;
        char tmp[4096];
        size_t end;
        while ((end = buf.find("\r\n\r\n")) == std::string::npos) {
            int n = recv(c, tmp, sizeof tmp, 0);
            if (n <= 0 || buf.size() > 65536) return false;
            buf.append(tmp, static_cast<size_t>(n));
        }
        std::istringstream hs(buf.substr(0, end));
        std::string line, target, ver;
        std::getline(hs, line);
        std::istringstream(line) >> r.method >> target >> ver;
        while (std::getline(hs, line)) {
            size_t col = line.find(':');
            if (col == std::string::npos) continue;
            std::string k = line.substr(0, col);
            std::transform(k.begin(), k.end(), k.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            r.headers[k] = util::trim(line.substr(col + 1));
        }
        size_t len = 0;
        if (r.headers.count("content-length")) len = static_cast<size_t>(std::strtoul(r.headers["content-length"].c_str(), nullptr, 10));
        if (len > 1000000) return false;
        r.body = buf.substr(end + 4);
        while (r.body.size() < len) {
            int n = recv(c, tmp, sizeof tmp, 0);
            if (n <= 0) return false;
            r.body.append(tmp, static_cast<size_t>(n));
        }
        size_t qm = target.find('?');
        r.path = target.substr(0, qm);
        if (qm != std::string::npos) parseParams(target.substr(qm + 1), r.params);
        parseParams(r.body, r.params);
        return true;
    }
    static void reply(sock_t c, const HttpResponse& r) {
        std::string out = "HTTP/1.1 " + std::to_string(r.status) + (r.status == 200 ? " OK" : " Error") + "\r\nContent-Type: " + r.type +
                          "\r\nContent-Length: " + std::to_string(r.body.size()) + "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" + r.body;
        size_t sent = 0;
        while (sent < out.size()) {
            int n = ::send(c, out.data() + sent, static_cast<int>(out.size() - sent), MSG_NOSIGNAL);
            if (n <= 0) break;
            sent += static_cast<size_t>(n);
        }
    }
    void serve(sock_t c) {
#ifdef _WIN32
        DWORD to = 5000;  // ms: bỏ kết nối "nghe lén" mà trình duyệt mở sẵn nhưng không gửi gì
#else
        timeval to{5, 0};
#endif
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&to), sizeof to);
        HttpRequest req;
        if (readRequest(c, req)) {
            HttpResponse res;
            {
                std::lock_guard<std::mutex> lock(mu_);
                try { res = handler_(req); }
                catch (const std::exception&) { res.status = 500; res.body = "{\"error\":\"Lỗi máy chủ\"}"; }
            }
            reply(c, res);
        }
        closesocket(c);
    }

public:
    HttpServer(int port, std::function<HttpResponse(const HttpRequest&)> handler) : port_(port), handler_(std::move(handler)) {}

    void run() {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
        sock_t s = ::socket(AF_INET, SOCK_STREAM, 0);
#ifndef _WIN32
        int on = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&on), sizeof on);
#endif
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(static_cast<unsigned short>(port_));
        if (::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || ::listen(s, 16) != 0)
            throw HotelException("Không mở được cổng " + std::to_string(port_) + " (có thể đang bị chương trình khác dùng). Thử: hotel_web 8081");
        while (true) {
            sock_t c = ::accept(s, nullptr, nullptr);
            if (c == INVALID_SOCKET) continue;
            std::thread([this, c]() { serve(c); }).detach();
        }
    }
};
