// net_sdl.cpp - Net TCP relay client/host implementation.
#include "net_sys.h"
#include "platform_sys.h"
#include "common.h"
#ifdef _BUILD_SERVER
#include "server.h"
#endif

#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#if defined(_WIN32) || defined(WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

using sock_t = SOCKET;
typedef int socklen_t;
typedef int srlen_t;
typedef char * srptr_t;
#define SEND_FLAGS 0
inline void closeSock(sock_t s) { closesocket(s); }
constexpr sock_t kInvalidSock = INVALID_SOCKET;
inline int lastNetErr() { return WSAGetLastError(); }

//#pragma comment(lib, "ws2_32.lib")
#define SOCKET_ISVALID(x) ((x) != INVALID_SOCKET)
#define OPT_NOT_VALID(x) ((x) == SOCKET_ERROR)
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <netinet/in.h>

inline void closeSock(sock_t s) { close(s); }
using sock_t = int;
constexpr sock_t kInvalidSock = -1;
#define SOCKET_ISVALID(x) ((x) >= 0)
#define closesocket(x) close(x)
typedef size_t srlen_t;
typedef unsigned char * srptr_t;
#define SEND_FLAGS MSG_NOSIGNAL
#define OPT_NOT_VALID(x) ((x) < 0)
inline int lastNetErr() { return errno; }
#endif

namespace net {
namespace {

constexpr const char* kServerCfgPath = "data/Clone3D/server.txt";
constexpr size_t kNetMemSize = 256 * 1024;

bool g_netInited = false;
std::vector<uint8_t> g_netMem;
sock_t g_sock = kInvalidSock;
State g_state = State::Idle;
std::string g_serverAddr = "127.0.0.1:7777";
std::string g_ctrlBuf;
#ifdef _BUILD_SERVER
bool g_isServer = false;
#endif

void loadServerCfg() {
    FILE* f = std::fopen(kServerCfgPath, "r");
    if (!f) {
        FILE* wf = std::fopen(kServerCfgPath, "w");
        if (wf) {
            std::fprintf(wf, "%s\n", g_serverAddr.c_str());
            std::fclose(wf);
        }
        return;
    }
    char buf[128]{};
    if (std::fgets(buf, sizeof(buf), f)) {
        std::string s(buf);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) {
            s.pop_back();
        }
        if (!s.empty()) g_serverAddr = s;
    }
    std::fclose(f);
}

bool parseHostPort(const std::string& hp, std::string& outHost, uint16_t& outPort) {
    size_t colon = hp.find(':');
    if (colon == std::string::npos) {
        outHost = hp;
        outPort = 7777;
    } else {
        outHost = hp.substr(0, colon);
        int p = std::atoi(hp.substr(colon + 1).c_str());
        outPort = (p > 0 && p <= 65535) ? static_cast<uint16_t>(p) : 7777;
    }
    return !outHost.empty();
}

#ifdef _BUILD_SERVER
bool connectRelay(const std::string& cmdLine, bool disconnectFirst)
#else
bool connectRelay(const std::string& cmdLine)
#endif
{
#ifdef _BUILD_SERVER
    if (disconnectFirst)
#endif
    disconnect();
    if (!init()) {
        g_state = State::Failed;
        return false;
    }

    std::string host;
    uint16_t port = 7777;
    if (!parseHostPort(g_serverAddr, host, port)) {
        g_state = State::Failed;
        return false;
    }

    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &sa.sin_addr) <= 0) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;

        addrinfo* res = nullptr;
        auto err = getaddrinfo(host.c_str(), nullptr, &hints, &res);
        if (err != 0 || res == nullptr) {
            platform::log("getaddrinfo %s failed: error code = %d", host.c_str(), err);
            g_state = State::Failed;
            return false;
        }
        sa.sin_addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
        freeaddrinfo(res);
    }

#if defined(_WIN32) ||  defined(WIN32)
    g_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
#else
    g_sock = socket(AF_INET, SOCK_STREAM, 0);
#endif
    if (!SOCKET_ISVALID(g_sock)) {
        platform::log("Socket create %s:%s failed: error code = %d", host.c_str(), std::to_string(port).c_str(), lastNetErr());
        g_state = State::Failed;
        return false;
    }

    auto rc = connect(g_sock, reinterpret_cast<sockaddr*>(&sa), sizeof(sa));
    if (rc != 0) {
        platform::log("Socket connect %s:%s failed: error code = %d", host.c_str(), std::to_string(port).c_str(), lastNetErr());
        closeSock(g_sock);
        g_sock = kInvalidSock;
        g_state = State::Failed;
        return false;
    }

#if defined(_WIN32) || defined(WIN32)
    u_long nbio = 1;
    ioctlsocket(g_sock, FIONBIO, &nbio);
#else
    int flags = fcntl(g_sock, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(g_sock, F_SETFL, flags | O_NONBLOCK);
    }
#endif
    send(g_sock, (srptr_t)cmdLine.data(), (srlen_t)cmdLine.size(), 0);
    g_ctrlBuf.clear();
    g_state = State::Connecting;
    return true;
}

}  // namespace

bool init() {
    loadServerCfg();
    if (g_netInited) return true;

#if defined(_WIN32) ||  defined(WIN32)
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::printf("WSAStartup failed\n");
        return false;
    }
#endif
    g_netInited = true;
    return true;
}

void shutdown() {
    disconnect();

    if (g_netInited) {
#if defined(_WIN32) ||  defined(WIN32)
        WSACleanup();
#endif
        g_netMem.clear();
        g_netInited = false;
    }
}

const std::string& serverAddress() { return g_serverAddr; }

void setServerAddress(const std::string& hostPort) {
    g_serverAddr = hostPort;
    FILE* wf = std::fopen(kServerCfgPath, "w");
    if (wf) {
        std::fprintf(wf, "%s\n", g_serverAddr.c_str());
        std::fclose(wf);
    }
}

bool editServerAddressIme() {
    loadServerCfg();
#ifdef __vita__
    SceWChar16 initText[64]{};
    SceWChar16 outText[64]{};
    for (size_t i = 0; i < g_serverAddr.size() && i < 63; ++i) {
        initText[i] = static_cast<SceWChar16>(static_cast<uint8_t>(g_serverAddr[i]));
    }
    SceCommonDialogConfigParam cfg{};
    sceCommonDialogConfigParamInit(&cfg);
    sceCommonDialogSetConfigParam(&cfg);

    SceImeDialogParam param{};
    sceImeDialogParamInit(&param);
    param.title = reinterpret_cast<const SceWChar16*>(u"Server IP:Port");
    param.supportedLanguages = 0;
    param.languagesForced = SCE_FALSE;
    param.type = SCE_IME_TYPE_BASIC_LATIN;
    param.maxTextLength = 63;
    param.initialText = initText;
    param.inputTextBuffer = outText;

    const int rc = sceImeDialogInit(&param);
    if (rc < 0) {
        platform::log("net: sceImeDialogInit failed 0x%08X", rc);
        return false;
    }

    while (sceImeDialogGetStatus() == SCE_COMMON_DIALOG_STATUS_RUNNING) {
        sceDisplayWaitVblankStart();
    }

    SceImeDialogResult result{};
    std::memset(&result, 0, sizeof(result));
    sceImeDialogGetResult(&result);
    const bool accepted = (result.button == SCE_IME_DIALOG_BUTTON_ENTER);
    sceImeDialogTerm();

    if (accepted) {
        std::string nextAddr;
        for (size_t i = 0; i < 63 && outText[i] != 0; ++i) {
            if (outText[i] >= 32 && outText[i] < 127) {
                nextAddr.push_back(static_cast<char>(outText[i]));
            }
        }
        if (!nextAddr.empty()) {
            setServerAddress(nextAddr);
            return true;
        }
    }
    return false;
#else
    return true;
#endif
}

bool startHost(const char* gameId) {
#ifdef _BUILD_SERVER
    if (c3d::g_runServer.GetBool())
    {
        if (!g_isServer)
        {
            if (!Net_StartServer())
                return false;
            g_isServer = true;
        }
    }
    bool ok = connectRelay(std::string("HOST ") + gameId + "\n", false);
    if (!ok && g_isServer)
    {
        Net_StopServer();
        g_isServer = false;
    }
    return ok;
#else
    return connectRelay(std::string("HOST ") + gameId + "\n");
#endif
}

bool startJoin(const char* gameId) {
#ifdef _BUILD_SERVER
    return connectRelay(std::string("JOIN ") + gameId + "\n", true);
#else
    return connectRelay(std::string("JOIN ") + gameId + "\n");
#endif
}

bool pingServer(int& outMs) {
    outMs = -1;
    if (!init()) return false;

    std::string host;
    uint16_t port = 7777;
    if (!parseHostPort(g_serverAddr, host, port)) return false;

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* addr = nullptr;

    auto gerr = getaddrinfo(host.c_str(), nullptr, &hints, &addr);
    if (gerr != 0 || !addr) {
        platform::log("getaddrinfo %s failed: error code = %d", host.c_str(), gerr);
        return false;
    }

#if defined(_WIN32) ||  defined(WIN32)
    sock_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
#else
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
#endif
    if (!SOCKET_ISVALID(s))
    {
        platform::log("Socket create %s:%s failed: error code = %d", host.c_str(), std::to_string(port).c_str(), lastNetErr());
        freeaddrinfo(addr);
        return false;
    }

    sockaddr_in* sa = (sockaddr_in *)addr->ai_addr;
    sa->sin_port = htons(port);

    const uint64_t t0 = SDL_GetPerformanceCounter();
    const int rc = connect(s, addr->ai_addr, (socklen_t)addr->ai_addrlen);
    const uint64_t t1 = SDL_GetPerformanceCounter();
    closeSock(s);
    if (rc != 0)
    {
        platform::log("Socket connect %s:%s failed: error code = %d", host.c_str(), std::to_string(port).c_str(), lastNetErr());
        return false;
    }

    outMs = static_cast<int>((t1 - t0) / 1000ULL);
    if (outMs < 1) outMs = 1;
    return true;
}

void disconnect() {
    if (SOCKET_ISVALID(g_sock)) {
        closeSock(g_sock);
        g_sock = kInvalidSock;
    }
    g_ctrlBuf.clear();
    g_state = State::Idle;
#ifdef _BUILD_SERVER
    if (g_isServer)
    {
        Net_StopServer();
        g_isServer = false;
    }
#endif
}

State poll() {
    if (g_sock < 0) return g_state;
    if (g_state == State::Connecting || g_state == State::WaitingForPeer) {
        char buf[128];
        const int n = recv(g_sock, (srptr_t)buf, (srlen_t)sizeof(buf), 0);
        if (n > 0) {
            g_ctrlBuf.append(buf, static_cast<size_t>(n));
            size_t nl = 0;
            while ((nl = g_ctrlBuf.find('\n')) != std::string::npos) {
                std::string line = g_ctrlBuf.substr(0, nl);
                g_ctrlBuf.erase(0, nl + 1);
                if (line == "WAIT") {
                    g_state = State::WaitingForPeer;
                } else if (line == "GO") {
                    g_state = State::Connected;
                    return g_state;
                } else if (line == "NONE") {
                    disconnect();
                    g_state = State::Failed;
                    return g_state;
                }
            }
        }
    }
    return g_state;
}

int sendBytes(const uint8_t* data, size_t len) {
    if (g_sock < 0 || g_state != State::Connected || !data || len == 0) return -1;
    int rc = send(g_sock, (const srptr_t)data, (srlen_t)len, SEND_FLAGS);
    return OPT_NOT_VALID(rc) ? -1 : rc;
}

int recvBytes(uint8_t* out, size_t maxLen) {
    if (g_sock < 0 || g_state != State::Connected || !out || maxLen == 0) return -1;
    int rc = recv(g_sock, (srptr_t)out, (srlen_t)maxLen, 0);
    return OPT_NOT_VALID(rc) ? -1 : rc;
}

}  // namespace net
