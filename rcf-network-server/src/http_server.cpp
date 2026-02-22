#include "http_server.h"
#include <iostream>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

HttpServer::HttpServer()
    : m_server_fd(-1), m_port(0), m_running(false) {
}

HttpServer::~HttpServer() {
    stop();
}

void HttpServer::addRoute(const std::string& path, RouteHandler handler) {
    m_routes.push_back({path, handler});
}

bool HttpServer::start(int port) {
    m_port = port;

    // Create socket
    m_server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (m_server_fd < 0) {
        std::cerr << "HTTP: Failed to create socket: " << strerror(errno) << std::endl;
        return false;
    }

    // Allow port reuse
    int opt = 1;
    setsockopt(m_server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Bind
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(m_server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        std::cerr << "HTTP: Failed to bind port " << port << ": "
                  << strerror(errno) << std::endl;
        ::close(m_server_fd);
        m_server_fd = -1;
        return false;
    }

    // Listen
    if (listen(m_server_fd, 10) < 0) {
        std::cerr << "HTTP: Failed to listen: " << strerror(errno) << std::endl;
        ::close(m_server_fd);
        m_server_fd = -1;
        return false;
    }

    m_running = true;
    m_accept_thread = std::thread(&HttpServer::acceptLoop, this);

    std::cout << "HTTP server started on port " << port << std::endl;
    return true;
}

void HttpServer::stop() {
    m_running = false;

    if (m_server_fd >= 0) {
        shutdown(m_server_fd, SHUT_RDWR);
        ::close(m_server_fd);
        m_server_fd = -1;
    }

    if (m_accept_thread.joinable()) {
        m_accept_thread.join();
    }

    std::cout << "HTTP server stopped" << std::endl;
}

void HttpServer::acceptLoop() {
    while (m_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        int client_fd = accept(m_server_fd, (struct sockaddr*)&client_addr, &client_len);
        if (client_fd < 0) {
            if (m_running) {
                // Transient error, continue
            }
            continue;
        }

        // Handle each client in a detached thread
        std::thread(&HttpServer::handleClient, this, client_fd).detach();
    }
}

void HttpServer::handleClient(int client_fd) {
    // Read request (just need the first line)
    char buffer[2048];
    memset(buffer, 0, sizeof(buffer));

    ssize_t bytes = recv(client_fd, buffer, sizeof(buffer) - 1, 0);
    if (bytes <= 0) {
        ::close(client_fd);
        return;
    }

    // Parse request path
    std::string path = parseRequestPath(buffer);

    // Find matching route
    bool handled = false;
    for (const auto& route : m_routes) {
        if (route.path == path) {
            route.handler(client_fd, path);
            handled = true;
            break;
        }
    }

    if (!handled) {
        // 404 Not Found
        std::string body = "<html><body><h1>404 Not Found</h1></body></html>";
        sendResponse(client_fd, 404, "text/html", body);
        ::close(client_fd);
    }
}

std::string HttpServer::parseRequestPath(const char* request) {
    // Parse "GET /path HTTP/1.1\r\n..."
    const char* space1 = strchr(request, ' ');
    if (!space1) return "/";

    const char* path_start = space1 + 1;
    const char* space2 = strchr(path_start, ' ');
    if (!space2) return "/";

    return std::string(path_start, space2 - path_start);
}

void HttpServer::sendResponse(int client_fd, int status_code,
                               const std::string& content_type,
                               const std::string& body) {
    const char* status_text = "OK";
    if (status_code == 404) status_text = "Not Found";
    if (status_code == 500) status_text = "Internal Server Error";

    char header[512];
    snprintf(header, sizeof(header),
             "HTTP/1.1 %d %s\r\n"
             "Content-Type: %s\r\n"
             "Content-Length: %zu\r\n"
             "Connection: close\r\n"
             "Access-Control-Allow-Origin: *\r\n"
             "\r\n",
             status_code, status_text,
             content_type.c_str(),
             body.size());

    send(client_fd, header, strlen(header), MSG_NOSIGNAL);
    send(client_fd, body.c_str(), body.size(), MSG_NOSIGNAL);
}

void HttpServer::sendHeaders(int client_fd, int status_code,
                              const std::string& content_type) {
    const char* status_text = "OK";

    char header[512];
    snprintf(header, sizeof(header),
             "HTTP/1.1 %d %s\r\n"
             "Content-Type: %s\r\n"
             "Connection: close\r\n"
             "Cache-Control: no-cache, no-store, must-revalidate\r\n"
             "Pragma: no-cache\r\n"
             "Access-Control-Allow-Origin: *\r\n"
             "\r\n",
             status_code, status_text,
             content_type.c_str());

    send(client_fd, header, strlen(header), MSG_NOSIGNAL);
}

bool HttpServer::sendData(int client_fd, const void* data, size_t size) {
    ssize_t sent = send(client_fd, data, size, MSG_NOSIGNAL);
    return sent == (ssize_t)size;
}
