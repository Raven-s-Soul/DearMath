// DearMathDaemon: localhost-only variable store. The single place named
// values live, so apps sharing them never lose data on crashes and every
// change can be observed live (WATCH -> CHANGED push).
//
// Line protocol (one command per line, CRLF or LF terminated):
//   PING              -> PONG
//   SET name value    -> OK            (value = rest of the line, any text)
//   GET name          -> VALUE v | ERR no such key
//   DEL name          -> OK | ERR no such key
//   KEYS              -> KEYS name1 name2 ...   (empty line list when none)
//   LOG name          -> LOG <line> ... repeated, then LOG END
//   EXEC <line>       -> OK            (queue a console line for the connected GUI)
//   EXECPOLL          -> LOG_BEGIN ... LOG_END (drain queued console lines)
//   LOGPOST <escaped> -> OK            (GUI mirrors its log tail; \n escaped)
//   LOGGET [n]        -> LOG_BEGIN ... LOG_END (last n mirrored log lines, default 20)
//   WATCH name        -> OK, later SET/DEL of that key pushes "CHANGED name v"
//   UNWATCH name      -> OK
//   QUIT              -> bye
//   SHUTDOWN        -> stop the daemon process
// Unknown -> ERR usage. Malformed -> ERR <reason>.
//
// Durability: every SET/DEL is appended to an append-only log file
// (default "dearmathd.log" next to the executable's working dir) and the
// log is replayed at startup.
//
// Security: binds 127.0.0.1 only. No auth (localhost trust).

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_t = SOCKET;
#define SOCK_ERR (-1)
#define SOCK_INVALID INVALID_SOCKET
#define closesock_closesocket closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socket_t = int;
#define SOCK_ERR (-1)
#define SOCK_INVALID (-1)
#define closesock_closesocket close
#endif

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace
{

std::mutex g_storeMutex; // guards store, history and log file writes
std::map<std::string, std::string> g_store;
std::map<std::string, std::vector<std::string>> g_history; // key -> "SET v"/"DEL" lines
std::string g_logPath = "dearmathd.log";

// Console injection: agent-typed lines queued for the GUI console
// (EXEC <line> to enqueue, EXECPOLL to drain). Kept out of the durable
// store log: these are transient, the GUI echoes them into its own log.
std::mutex g_execMutex;
std::vector<std::string> g_execQueue;

// Log tail mirror: the GUI pushes its recent console lines escaped onto one
// line (LOGPOST <escaped>); agents read them back (LOGGET [n]).
std::mutex g_logTailMutex;
std::string g_logTailEscaped;

std::string unescapeLines(const std::string &s)
{
    // Reverse of the GUI's escape: "\n" -> newline, "\\" -> backslash.
    std::string out;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '\\' && i + 1 < s.size())
        {
            char nch = s[++i];
            if (nch == 'n')
                out += '\n';
            else if (nch == '\\')
                out += '\\';
            else
                (out += '\\') += nch;
        }
        else
            out += s[i];
    }
    return out;
}

std::mutex g_watchMutex; // guards watchers + their sockets
// key -> sockets that subscribed to CHANGED for it
std::map<std::string, std::set<socket_t>> g_watchers;

bool isName(const std::string &s)
{
    if (s.empty() || !(isalpha((unsigned char)s[0]) || s[0] == '_'))
        return false;
    for (char c : s)
        if (!(isalnum((unsigned char)c) || c == '_'))
            return false;
    return true;
}

void logAppend(const std::string &line)
{
    std::FILE *f = std::fopen(g_logPath.c_str(), "ab");
    if (f == nullptr)
    {
        std::fprintf(stderr, "cannot open log file '%s'\n", g_logPath.c_str());
        return;
    }
    std::fprintf(f, "%s\n", line.c_str());
    std::fclose(f);
}

void replayLog()
{
    std::ifstream in(g_logPath);
    if (!in)
        return;
    std::string line;
    while (std::getline(in, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::istringstream ignore; // (parse below)
        if (line.rfind("SET ", 0) == 0)
        {
            size_t sp = line.find(' ', 4);
            if (sp == std::string::npos)
                continue;
            std::string name = line.substr(4, sp - 4);
            std::string value = line.substr(sp + 1);
            if (isName(name))
            {
                g_store[name] = value;
                g_history[name].push_back("SET " + value);
            }
        }
        else if (line.rfind("DEL ", 0) == 0)
        {
            std::string name = line.substr(4);
            if (isName(name))
            {
                g_store.erase(name);
                g_history[name].push_back("DEL");
            }
        }
    }
}

// Push CHANGED to watchers. Caller holds no locks; takes what it needs.
void pushChanged(const std::string &name, const std::string &value)
{
    std::lock_guard<std::mutex> wl(g_watchMutex);
    auto it = g_watchers.find(name);
    if (it == g_watchers.end())
        return;
    std::string msg = "CHANGED " + name + " " + value + "\n";
    for (socket_t s : it->second)
        send(s, msg.data(), (int)msg.size(), 0);
}

std::string trimTrailing(const std::string &s)
{
    std::string out = s;
    while (!out.empty() && (out.back() == '\r' || out.back() == '\n'))
        out.pop_back();
    return out;
}

void handleClient(socket_t client)
{
    std::set<std::string> mySubs; // keys this connection watches (cleanup)
    std::string line;
    char buf[4096];
    while (true)
    {
        int n = recv(client, buf, sizeof(buf), 0);
        if (n <= 0)
            break;
        // Line-buffered: process every complete line in the chunk.
        line.append(buf, n);
        size_t nl;
        while ((nl = line.find('\n')) != std::string::npos)
        {
            std::string cmd = trimTrailing(line.substr(0, nl));
            line.erase(0, nl + 1);
            if (cmd.empty())
                continue;

            std::string reply;
            if (cmd == "PING")
                reply = "PONG\n";
            else if (cmd == "SHUTDOWN")
            {
                // Stop the whole store process (any client may ask; this is
                // a localhost single-user tool by design).
                send(client, "SHUTTING DOWN\n", 15, 0);
                std::exit(0);
            }
            else if (cmd == "QUIT")
            {
                send(client, "BYE\n", 4, 0);
                goto cleanup;
            }
            else if (cmd.rfind("SET ", 0) == 0)
            {
                size_t sp = cmd.find(' ', 4);
                std::string name = sp == std::string::npos ? cmd.substr(4) : cmd.substr(4, sp - 4);
                std::string value = sp == std::string::npos ? "" : cmd.substr(sp + 1);
                if (!isName(name) || value.empty())
                    reply = "ERR usage: SET <name> <value>\n";
                else
                {
                    {
                        std::lock_guard<std::mutex> sl(g_storeMutex);
                        g_store[name] = value;
                        g_history[name].push_back("SET " + value);
                        logAppend("SET " + name + " " + value);
                    }
                    pushChanged(name, value);
                    reply = "OK\n";
                }
            }
            else if (cmd.rfind("GET ", 0) == 0)
            {
                std::string name = trimTrailing(cmd.substr(4));
                std::lock_guard<std::mutex> sl(g_storeMutex);
                auto it = g_store.find(name);
                reply = it == g_store.end() ? "ERR no such key\n" : "VALUE " + it->second + "\n";
            }
            else if (cmd.rfind("DEL ", 0) == 0)
            {
                std::string name = trimTrailing(cmd.substr(4));
                bool erased = false;
                {
                    std::lock_guard<std::mutex> sl(g_storeMutex);
                    erased = g_store.erase(name) > 0;
                    if (erased)
                    {
                        g_history[name].push_back("DEL");
                        logAppend("DEL " + name);
                    }
                }
                if (erased)
                    pushChanged(name, "");
                reply = erased ? "OK\n" : "ERR no such key\n";
            }
            else if (cmd == "KEYS")
            {
                std::lock_guard<std::mutex> sl(g_storeMutex);
                reply = "KEYS";
                for (const auto &kv : g_store)
                    reply += " " + kv.first;
                reply += "\n";
            }
            else if (cmd.rfind("LOG ", 0) == 0)
            {
                std::string name = trimTrailing(cmd.substr(4));
                std::lock_guard<std::mutex> sl(g_storeMutex);
                auto it = g_history.find(name);
                reply = "LOG_BEGIN\n";
                if (it != g_history.end())
                    for (const auto &h : it->second)
                        reply += h + "\n";
                reply += "LOG_END\n";
            }
            else if (cmd.rfind("EXEC ", 0) == 0)
            {
                std::string lineToRun = cmd.size() > 5 ? trimTrailing(cmd.substr(5)) : "";
                if (!lineToRun.empty())
                {
                    std::lock_guard<std::mutex> lk(g_execMutex);
                    g_execQueue.push_back(lineToRun);
                }
                reply = "OK\n";
            }
            else if (cmd == "EXECPOLL")
            {
                std::vector<std::string> drained;
                {
                    std::lock_guard<std::mutex> lk(g_execMutex);
                    drained.swap(g_execQueue);
                }
                reply = "LOG_BEGIN\n";
                for (const auto &l : drained)
                    reply += l + "\n";
                reply += "LOG_END\n";
            }
            else if (cmd.rfind("LOGPOST ", 0) == 0)
            {
                std::lock_guard<std::mutex> lk(g_logTailMutex);
                g_logTailEscaped = cmd.substr(8);
                reply = "OK\n";
            }
            else if (cmd == "LOGGET" || cmd.rfind("LOGGET ", 0) == 0)
            {
                int want = 20;
                if (cmd.size() > 7)
                {
                    int w = std::atoi(cmd.c_str() + 7);
                    if (w > 0)
                        want = w;
                }
                std::string all;
                {
                    std::lock_guard<std::mutex> lk(g_logTailMutex);
                    all = unescapeLines(g_logTailEscaped);
                }
                std::vector<std::string> out;
                std::istringstream iss(all);
                std::string ln;
                while (std::getline(iss, ln))
                    if (!ln.empty())
                        out.push_back(ln);
                int start = (int)out.size() > want ? (int)out.size() - want : 0;
                reply = "LOG_BEGIN\n";
                for (int i = start; i < (int)out.size(); ++i)
                    reply += out[i] + "\n";
                reply += "LOG_END\n";
            }
            else if (cmd.rfind("WATCH ", 0) == 0 || cmd.rfind("UNWATCH ", 0) == 0)
            {
                bool watch = cmd[0] == 'W';
                std::string name = trimTrailing(cmd.substr(watch ? 6 : 8));
                if (!isName(name))
                    reply = "ERR usage: WATCH|UNWATCH <name>\n";
                else
                {
                    std::lock_guard<std::mutex> wl(g_watchMutex);
                    auto &s = g_watchers[name];
                    if (watch)
                        s.insert(client);
                    else
                        s.erase(client);
                    if (watch)
                        mySubs.insert(name);
                    else
                        mySubs.erase(name);
                    reply = "OK\n";
                }
            }
            else
                reply = "ERR unknown command (PING SET GET DEL KEYS LOG LOGGET LOGPOST EXEC EXECPOLL WATCH UNWATCH QUIT SHUTDOWN)\n";

            send(client, reply.data(), (int)reply.size(), 0);
        }
    }
cleanup:
    {
        std::lock_guard<std::mutex> wl(g_watchMutex);
        for (const std::string &name : mySubs)
            g_watchers[name].erase(client);
    }
    closesock_closesocket(client);
}

} // namespace

int main(int argc, char **argv)
{
    int port = 48780;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc)
            port = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--log") == 0 && i + 1 < argc)
            g_logPath = argv[++i];
        else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0)
        {
            std::printf("DearMathDaemon [--port 48780] [--log dearmathd.log]\n"
                        "localhost-only variable store; type commands over TCP.\n");
            return 0;
        }
    }

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
    {
        std::fprintf(stderr, "WSAStartup failed\n");
        return 1;
    }
#endif

    {
        std::lock_guard<std::mutex> sl(g_storeMutex);
        replayLog();
        std::printf("replayed %zu key(s) from %s\n", g_store.size(), g_logPath.c_str());
    }

    socket_t srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == SOCK_INVALID)
    {
        std::fprintf(stderr, "socket() failed\n");
        return 1;
    }
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((unsigned short)port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(srv, (sockaddr *)&addr, sizeof(addr)) == SOCK_ERR)
    {
        std::fprintf(stderr, "bind 127.0.0.1:%d failed\n", port);
        return 1;
    }
    if (listen(srv, 16) == SOCK_ERR)
    {
        std::fprintf(stderr, "listen failed\n");
        return 1;
    }
    std::printf("DearMathDaemon listening on 127.0.0.1:%d\n", port);
    std::fflush(stdout);

    while (true)
    {
        socket_t client = accept(srv, nullptr, nullptr);
        if (client == SOCK_INVALID)
            continue;
        std::thread(handleClient, client).detach();
    }
}
