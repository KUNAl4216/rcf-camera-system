#ifndef HTTP_SERVER_H
#define HTTP_SERVER_H

#include <string>
#include <functional>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>

/**
 * @brief Minimal HTTP server using POSIX sockets
 *
 * Supports GET requests with route-based handlers.
 * Each client connection runs in its own thread.
 */
class HttpServer {
public:
    // Handler receives client socket fd, returns nothing (handler writes directly)
    using RouteHandler = std::function<void(int client_fd, const std::string& path)>;

    HttpServer();
    ~HttpServer();

    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;

    /**
     * @brief Register a handler for a specific path
     * @param path URL path (e.g., "/", "/stream", "/api/status")
     * @param handler Function to handle the request
     */
    void addRoute(const std::string& path, RouteHandler handler);

    /**
     * @brief Start server on given port (runs in background thread)
     * @return true if started successfully
     */
    bool start(int port);

    /**
     * @brief Stop the server
     */
    void stop();

    bool isRunning() const { return m_running; }

    // Helper: send a complete HTTP response
    static void sendResponse(int client_fd, int status_code,
                             const std::string& content_type,
                             const std::string& body);

    // Helper: send response headers only (for streaming)
    static void sendHeaders(int client_fd, int status_code,
                            const std::string& content_type);

    // Helper: send raw bytes to client
    static bool sendData(int client_fd, const void* data, size_t size);

private:
    void acceptLoop();
    void handleClient(int client_fd);
    std::string parseRequestPath(const char* request);

    struct Route {
        std::string path;
        RouteHandler handler;
    };

    int m_server_fd;
    int m_port;
    std::atomic<bool> m_running;
    std::vector<Route> m_routes;
    std::thread m_accept_thread;
    std::mutex m_mutex;
};

#endif // HTTP_SERVER_H
