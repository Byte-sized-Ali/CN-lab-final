#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

static const char* STUDENT_ID = "533081";
std::mutex log_mutex;

bool send_all(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        ssize_t count = send(fd, data.data() + sent, data.size() - sent,
                             MSG_NOSIGNAL);
        if (count > 0) {
            sent += static_cast<size_t>(count);
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }
    return true;
}

void handle_client(int client_fd, const std::string& document_root,
                   const std::string& client_ip, unsigned short client_port) {
    std::string request;
    char buffer[4096];

    while (request.find("\r\n\r\n") == std::string::npos) {
        ssize_t count = recv(client_fd, buffer, sizeof(buffer), 0);
        if (count <= 0) {
            close(client_fd);
            return;
        }
        request.append(buffer, static_cast<size_t>(count));
    }

    std::string request_line = request.substr(0, request.find("\r\n"));
    std::istringstream line_stream(request_line);
    std::string method;
    std::string path;
    std::string version;
    line_stream >> method >> path >> version;

    {
        std::lock_guard<std::mutex> lock(log_mutex);
        std::cout << client_ip << ":" << client_port << " " << request_line
                  << std::endl;
    }

    std::string filename;
    if (method != "GET") {
        close(client_fd);
        return;
    } else if (path == "/" || path == "/one.html") {
        filename = "one.html";
    } else if (path == "/two.html") {
        filename = "two.html";
    } else if (path == "/three.html") {
        filename = "three.html";
    } else if (path == "/four.html") {
        filename = "four.html";
    } else {
        close(client_fd);
        return;
    }

    std::ifstream file(document_root + "/" + filename, std::ios::binary);
    if (!file) {
        close(client_fd);
        return;
    }
    std::string body((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());

    std::ostringstream response;
    response << "HTTP/1.1 200 OK\r\n"
             << "Type: text/html\r\n"
             << "Length: " << body.size() << "\r\n"
             << "Connection: close\r\n"
             << "Muhammad-Ali-CMS-ID: " << STUDENT_ID << "\r\n"
             << "\r\n";

    send_all(client_fd, response.str());
    send_all(client_fd, body);
    close(client_fd);
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: " << argv[0] << " <port> <document_root>\n";
        return 1;
    }

    char* end = nullptr;
    errno = 0;
    long port = std::strtol(argv[1], &end, 10);
    if (errno != 0 || end == argv[1] || *end != '\0' ||
        port < 1 || port > 65535) {
        std::cerr << "Invalid port: " << argv[1] << "\n";
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return 1;
    }

    int reuse = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR,
                   &reuse, sizeof(reuse)) < 0) {
        perror("setsockopt");
        close(listen_fd);
        return 1;
    }

    struct sockaddr_in server_address;
    std::memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_addr.s_addr = htonl(INADDR_ANY);
    server_address.sin_port = htons(static_cast<unsigned short>(port));

    if (bind(listen_fd, reinterpret_cast<struct sockaddr*>(&server_address),
             sizeof(server_address)) < 0) {
        perror("bind");
        close(listen_fd);
        return 1;
    }

    if (listen(listen_fd, 128) < 0) {
        perror("listen");
        close(listen_fd);
        return 1;
    }

    std::cout << "Server listening on port " << port << "\n";

    const std::string document_root = argv[2];
    while (true) {
        struct sockaddr_in client_address;
        socklen_t client_length = sizeof(client_address);
        int client_fd = accept(listen_fd,
                               reinterpret_cast<struct sockaddr*>(&client_address),
                               &client_length);
        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("accept");
            continue;
        }

        char client_ip[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &client_address.sin_addr,
                      client_ip, sizeof(client_ip)) == nullptr) {
            std::strcpy(client_ip, "unknown");
        }
        unsigned short client_port = ntohs(client_address.sin_port);

        std::thread worker(handle_client, client_fd, document_root,
                           std::string(client_ip), client_port);
        worker.detach();
    }
}

