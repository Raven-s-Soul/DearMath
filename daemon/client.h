#pragma once

// Tiny line-protocol client for DearMathDaemon (daemon/main_daemon.cpp).
// Deliberately dependency-free (std + sockets) so CLI, GUI and any tool can
// share it. Request/response only; WATCH push is meant for long-lived
// external agents, not for these synchronous users.

#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
// windef.h (pulled in by winsock2.h) defines min/max macros that poison
// std::min/std::max in every TU including this header (MSVC C2589).
#define NOMINMAX
#endif
#include <winsock2.h>
using dm_socket_t = SOCKET;
#else
using dm_socket_t = int;
#endif

namespace dmd
{

class Client
{
public:
    Client();
    ~Client();

    // Winsock init is process-wide and reference-counted here: first connect
    // starts it, last disconnect leaves it (no explicit cleanup needed).
    bool connect(const std::string &host, int port, std::string &error);
    void close();
    bool connected() const { return sockOpen_; }

    struct Reply
    {
        bool ok = false;        // not ERR/timeout
        std::string firstLine;  // full response line
        std::vector<std::string> lines; // extra lines (KEYS lists, LOG blocks)
        std::string error;      // ERR text without the "ERR " prefix
    };

    // Send one command line, wait for its response.
    Reply request(const std::string &line);

    // Convenience wrappers.
    bool set(const std::string &name, const std::string &value, std::string &error);
    bool get(const std::string &name, std::string &value, std::string &error);
    // Ask the daemon process to stop (SHUTDOWN); closes this connection.
    bool shutdownDaemon(std::string &error);
    std::vector<std::string> keys(std::string &error);

private:
    dm_socket_t sock_ = 0;
    bool sockOpen_ = false;
    std::string buf_; // leftover bytes between requests

    bool readLine(std::string &out);
};

} // namespace dmd
