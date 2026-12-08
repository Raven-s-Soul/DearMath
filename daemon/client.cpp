#include "client.h"

#ifdef _WIN32
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <cstdio>
#include <cstring>
#include <sstream>

namespace dmd
{

namespace
{
#ifdef _WIN32
// One WSAStartup per process is fine for our lifetime (exits clean up).
bool wsaStartedOnce()
{
    static bool started = [] {
        WSADATA wsa;
        return WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    }();
    return started;
}
#endif
} // namespace

Client::Client() = default;

Client::~Client()
{
    close();
}

bool Client::connect(const std::string &host, int port, std::string &error)
{
    close();
#ifdef _WIN32
    if (!wsaStartedOnce())
    {
        error = "Winsock init failed";
        return false;
    }
#endif
    dm_socket_t s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == static_cast<dm_socket_t>(-1))
    {
        error = "socket() failed";
        return false;
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1)
    {
        error = "bad host '" + host + "'";
#ifdef _WIN32
        closesocket(s);
#else
        ::close(s);
#endif
        return false;
    }
    if (::connect(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0)
    {
        error = "cannot reach " + host + ":" + std::to_string(port);
#ifdef _WIN32
        closesocket(s);
#else
        ::close(s);
#endif
        return false;
    }
    // Keep reads from blocking forever if the daemon misbehaves: 2 s.
#ifdef _WIN32
    DWORD ms = 2000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<char *>(&ms), sizeof(ms));
#else
    timeval tv{};
    tv.tv_sec = 2;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif
    sock_ = s;
    sockOpen_ = true;
    buf_.clear();
    return true;
}

void Client::close()
{
    if (!sockOpen_)
        return;
#ifdef _WIN32
    closesocket(sock_);
#else
    ::close(sock_);
#endif
    sockOpen_ = false;
    buf_.clear();
}

bool Client::readLine(std::string &out)
{
    size_t nl;
    while ((nl = buf_.find('\n')) == std::string::npos)
    {
        char chunk[1024];
        int n = ::recv(sock_, chunk, sizeof(chunk), 0);
        if (n <= 0)
            return false; // closed or receive timeout
        buf_.append(chunk, n);
    }
    out = buf_.substr(0, nl);
    if (!out.empty() && out.back() == '\r')
        out.pop_back();
    buf_.erase(0, nl + 1);
    return true;
}

Client::Reply Client::request(const std::string &line)
{
    Reply r;
    if (!sockOpen_)
    {
        r.error = "not connected";
        return r;
    }
    std::string msg = line + "\n";
    if (::send(sock_, msg.data(), static_cast<int>(msg.size()), 0) <= 0)
    {
        r.error = "send failed";
        close();
        return r;
    }
    if (!readLine(r.firstLine))
    {
        r.error = "no response from daemon";
        close();
        return r;
    }
    if (r.firstLine.rfind("ERR", 0) == 0)
    {
        r.error = r.firstLine.size() > 4 ? r.firstLine.substr(4) : "error";
        return r;
    }
    r.ok = true;
    // Multi-line responses: LOG blocks end with LOG_END.
    if (r.firstLine == "LOG_BEGIN")
    {
        std::string l;
        while (readLine(l) && l != "LOG_END")
            r.lines.push_back(l);
    }
    return r;
}

bool Client::set(const std::string &name, const std::string &value, std::string &error)
{
    Reply r = request("SET " + name + " " + value);
    error = r.error;
    return r.ok;
}

bool Client::get(const std::string &name, std::string &value, std::string &error)
{
    Reply r = request("GET " + name);
    if (!r.ok)
    {
        error = r.error;
        return false;
    }
    value = r.firstLine.size() > 6 ? r.firstLine.substr(6) : "";
    return true;
}

std::vector<std::string> Client::keys(std::string &error)
{
    std::vector<std::string> out;
    Reply r = request("KEYS");
    if (!r.ok)
    {
        error = r.error;
        return out;
    }
    // "KEYS a b c" -> split on spaces; empty store answers "KEYS".
    std::istringstream iss(r.firstLine);
    std::string word;
    while (iss >> word)
        if (word != "KEYS")
            out.push_back(word);
    return out;
}

bool Client::shutdownDaemon(std::string &error)
{
    if (!sockOpen_)
    {
        error = "not connected";
        return false;
    }
    Reply r = request("SHUTDOWN");
    close();
    if (!r.ok)
    {
        error = r.error.empty() ? "no response to SHUTDOWN" : r.error;
        return false;
    }
    return true;
}

} // namespace dmd
