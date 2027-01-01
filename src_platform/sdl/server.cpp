// Cross-platform TCP Room/Relay Server with UPnP IGD auto port-forwarding
// for Clone 3D PS Vita and future J2ME/Vita ports (Windows & Linux, C++17).

#include "server.h"

#include <assert.h>

#include "platform_sys.h"
#include "common.h"
#include "semaphore.h"

#ifdef _WIN32
  #define _WINSOCK_DEPRECATED_NO_WARNINGS
  #include <winsock2.h>
  #include <ws2tcpip.h>
  //#pragma comment(lib, "ws2_32.lib")
  using sock_t = SOCKET;
  constexpr sock_t kInvalidSock = INVALID_SOCKET;
  inline void closeSock(sock_t s) { closesocket(s); }
  inline int lastNetErr() { return WSAGetLastError(); }
  typedef int socklen_t;
#else
  #include <arpa/inet.h>
  #include <fcntl.h>
  #include <netdb.h>
  #include <netinet/in.h>
  #include <sys/select.h>
  #include <sys/socket.h>
  #include <unistd.h>
  #include <sys/ioctl.h>
  using sock_t = int;
  constexpr sock_t kInvalidSock = -1;
  inline void closeSock(sock_t s) { close(s); }
  inline int lastNetErr() { return errno; }
#endif

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <thread>
#include <atomic>

namespace {

      class Wake
      {
      public:
          void Init()
          {
              if (recvSock != kInvalidSock || sendSock != kInvalidSock) {
                  assert(0);
                  return;
              }

              recvSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
              sendSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

              recvAddr.sin_family = AF_INET;
              recvAddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
              recvAddr.sin_port = 0;

              if (bind(recvSock, reinterpret_cast<sockaddr*>(&recvAddr), sizeof(recvAddr)) != 0) {
                  return;
              }

              sockaddr_in local{};
              socklen_t len = sizeof(local);
              if (getsockname(recvSock, reinterpret_cast<sockaddr*>(&local), &len) != 0) {
                  return;
              }

              recvAddr = local;

#if defined(_WIN32) || defined(WIN32)
              u_long nonBlock = 1;
              ioctlsocket(recvSock, FIONBIO, &nonBlock);
#else
			  int flags = fcntl(recvSock, F_GETFL, 0);
			  if (flags >= 0) {
				  fcntl(recvSock, F_SETFL, flags | O_NONBLOCK);
			  }
#endif
          }

          void Send() {
              if (sendSock != kInvalidSock) {
                  char c = 1;
                  sendto(sendSock, &c, 1, 0, reinterpret_cast<const sockaddr*>(&recvAddr), sizeof(recvAddr));
              }
          }

          void Recv() {
              if (recvSock != kInvalidSock) {
                  char buf[64];
                  while (true) {
                      int n = recvfrom(recvSock, buf, sizeof(buf), 0, nullptr, nullptr);
                      if (n <= 0) break;
                  }
              }
          }

          void Shutdown() {
              if (recvSock != kInvalidSock) {
                  closeSock(recvSock);
                  recvSock = kInvalidSock;
              }
              if (sendSock != kInvalidSock) {
                  closeSock(sendSock);
                  sendSock = kInvalidSock;
              }
          }
          sock_t GetRecvSock() const { return recvSock; }

      private:
          sock_t recvSock = kInvalidSock;
          sock_t sendSock = kInvalidSock;
          sockaddr_in recvAddr{};
      };

std::thread *g_thread = nullptr;
std::atomic<bool> g_serverRunning = false;
c3d::semaphore *g_semaphore = nullptr;
Wake *g_wake = nullptr;
std::mutex g_wakeMutex;

void Net_CreateWake()
{
    std::lock_guard<std::mutex> lock_guard(g_wakeMutex);

    assert(g_wake == nullptr);

    g_wake = new Wake;
    g_wake->Init();
}

void Net_DestroyWake()
{
    std::lock_guard<std::mutex> lock_guard(g_wakeMutex);

    if(g_wake)
    {
        g_wake->Shutdown();
        delete g_wake;
        g_wake = nullptr;
    }
}

void Net_NotifyWake()
{
    std::lock_guard<std::mutex> lock_guard(g_wakeMutex);

    if(g_wake)
    {
        g_wake->Send();
    }
}

sock_t Net_HandleWake(bool recvi)
{
    std::lock_guard<std::mutex> lock_guard(g_wakeMutex);

    if(g_wake)
    {
        if (recvi)
            g_wake->Recv();
        return g_wake->GetRecvSock();
    }
    else
        return kInvalidSock;
}

// Protocol:
// Control frames before pairing (newline-terminated ASCII):
//   HOST <GAME_ID> [SLOTS]   (SLOTS optional, default 2, range 2..16)
//   JOIN <GAME_ID>
// Server replies:
//   WAIT\n   (waiting for remaining slots to fill)
//   GO\n     (room full, raw game byte-stream relay starts immediately)
//   NONE\n   (no open room waiting for JOIN)

struct Client {
    sock_t fd = kInvalidSock;
    bool paired = false;
    int roomId = -1;
    int slot = -1;
    std::string ctrlBuf;
};

struct Room {
    int id = 0;
    std::string gameId;
    int maxSlots = 2;
    bool started = false;
};

// Minimal UPnP IGD port mapper (SSDP discover -> SOAP AddPortMapping).
bool tryUpnpMapPort(uint16_t port) {
    sock_t udp = socket(AF_INET, SOCK_DGRAM, 0);
    if (udp == kInvalidSock) return false;

    int tvMs = 1500;
#ifdef _WIN32
    setsockopt(udp, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tvMs), sizeof(tvMs));
#else
    timeval tv{1, 500000};
    setsockopt(udp, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif

    sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(1900);
    inet_pton(AF_INET, "239.255.255.250", &dst.sin_addr);

    const char* msearch =
        "M-SEARCH * HTTP/1.1\r\n"
        "HOST: 239.255.255.250:1900\r\n"
        "MAN: \"ssdp:discover\"\r\n"
        "MX: 1\r\n"
        "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";

    sendto(udp, msearch, static_cast<int>(std::strlen(msearch)), 0,
           reinterpret_cast<sockaddr*>(&dst), sizeof(dst));

    char buf[2048];
    sockaddr_in from{};
    socklen_t fromLen = sizeof(from);
    const int n = recvfrom(udp, buf, sizeof(buf) - 1, 0,
                           reinterpret_cast<sockaddr*>(&from), &fromLen);
    closeSock(udp);
    if (n <= 0) return false;
    buf[n] = '\0';

    std::string resp(buf);
    std::string loc;
    size_t p = resp.find("LOCATION:");
    if (p == std::string::npos) p = resp.find("Location:");
    if (p == std::string::npos) p = resp.find("location:");
    if (p != std::string::npos) {
        p += 9;
        while (p < resp.size() && (resp[p] == ' ' || resp[p] == '\t')) ++p;
        size_t e = resp.find_first_of("\r\n", p);
        loc = resp.substr(p, e - p);
    }
    if (loc.rfind("http://", 0) != 0) return false;

    std::string hostPort = loc.substr(7);
    size_t slash = hostPort.find('/');
    if (slash != std::string::npos) hostPort.resize(slash);
    std::string rHost = hostPort;
    uint16_t rPort = 80;
    size_t colon = hostPort.find(':');
    if (colon != std::string::npos) {
        rHost = hostPort.substr(0, colon);
        rPort = static_cast<uint16_t>(std::atoi(hostPort.substr(colon + 1).c_str()));
    }

    // Determine local LAN IP by connecting a UDP socket to the router.
    sock_t probe = socket(AF_INET, SOCK_DGRAM, 0);
    if (probe == kInvalidSock) return false;
    sockaddr_in rAddr{};
    rAddr.sin_family = AF_INET;
    rAddr.sin_port = htons(rPort);
    if (inet_pton(AF_INET, rHost.c_str(), &rAddr.sin_addr) != 1) {
        closeSock(probe);
        return false;
    }
    connect(probe, reinterpret_cast<sockaddr*>(&rAddr), sizeof(rAddr));
    sockaddr_in local{};
    socklen_t localLen = sizeof(local);
    getsockname(probe, reinterpret_cast<sockaddr*>(&local), &localLen);
    closeSock(probe);

    char lanIp[64]{};
    inet_ntop(AF_INET, &local.sin_addr, lanIp, sizeof(lanIp));

    const std::string soapBody =
        "<?xml version=\"1.0\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
        "<s:Body><u:AddPortMapping xmlns:u=\"urn:schemas-upnp-org:service:WANIPConnection:1\">"
        "<NewRemoteHost></NewRemoteHost>"
        "<NewExternalPort>" + std::to_string(port) + "</NewExternalPort>"
        "<NewProtocol>TCP</NewProtocol>"
        "<NewInternalPort>" + std::to_string(port) + "</NewInternalPort>"
        "<NewInternalClient>" + std::string(lanIp) + "</NewInternalClient>"
        "<NewEnabled>1</NewEnabled>"
        "<NewPortMappingDescription>VitaPortRelay</NewPortMappingDescription>"
        "<NewLeaseDuration>0</NewLeaseDuration>"
        "</u:AddPortMapping></s:Body></s:Envelope>";

    const std::string httpReq =
        "POST /ctl/IPConn HTTP/1.1\r\n"
        "HOST: " + hostPort + "\r\n"
        "CONTENT-TYPE: text/xml; charset=\"utf-8\"\r\n"
        "SOAPACTION: \"urn:schemas-upnp-org:service:WANIPConnection:1#AddPortMapping\"\r\n"
        "CONTENT-LENGTH: " + std::to_string(soapBody.size()) + "\r\n\r\n" + soapBody;

    sock_t tcp = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp == kInvalidSock) return false;
    if (connect(tcp, reinterpret_cast<sockaddr*>(&rAddr), sizeof(rAddr)) != 0) {
        closeSock(tcp);
        return false;
    }
    send(tcp, httpReq.data(), static_cast<int>(httpReq.size()), 0);
    char hbuf[512];
    const int hn = recv(tcp, hbuf, sizeof(hbuf) - 1, 0);
    closeSock(tcp);
    if (hn > 0) {
        hbuf[hn] = '\0';
        return std::strstr(hbuf, "200 OK") != nullptr;
    }
    return false;
}

void sendStr(sock_t fd, const std::string& s) {
    send(fd, s.data(), static_cast<int>(s.size()), 0);
}

void server_main() {
    uint16_t port = 7777;
    if (c3d::g_serverPort.GetString()[0]) {
        const int p = c3d::g_serverPort.GetInteger();
        if (p > 0 && p <= 65535) port = static_cast<uint16_t>(p);
    }

    platform::log("Server main in %d.", port);

    platform::log("=== VitaPort Universal Relay Server ===");
    platform::log("Port: %u (TCP)", static_cast<unsigned>(port));
    if (tryUpnpMapPort(port)) {
        platform::log("UPnP: Port %u forwarded on router!", static_cast<unsigned>(port));
    } else {
        platform::log("UPnP: Router did not auto-map port %u (forward manually if hosting over Internet).",
                    static_cast<unsigned>(port));
    }

    sock_t listenFd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd == kInvalidSock) {
        platform::log("socket() failed: %d", lastNetErr());
        g_serverRunning = false;
        return;
    }
    int yes;
    setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    if (bind(listenFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(listenFd, 16) != 0) {
        platform::log("bind/listen failed: %d", lastNetErr());
        closeSock(listenFd);
        g_serverRunning = false;
        return;
    }

    platform::log("Listening for Vita/Vita3K clients...");
    std::vector<Client> clients;
    std::vector<Room> rooms;
    int nextRoomId = 1;

    auto countRoomMembers = [&](int rid) -> int {
        int cnt = 0;
        for (const auto& c : clients) {
            if (c.fd != kInvalidSock && c.roomId == rid) ++cnt;
        }
        return cnt;
    };

    auto dropClient = [&](size_t idx) {
        if (idx >= clients.size()) return;
        const int rid = clients[idx].roomId;
        const bool isHost = (clients[idx].slot == 0);
        closeSock(clients[idx].fd);
        clients[idx].fd = kInvalidSock;
        clients[idx].paired = false;
        clients[idx].roomId = -1;
        clients[idx].slot = -1;

        if (rid >= 0) {
            // If a 2-slot room or host left, close remaining members in that room.
            int remaining = countRoomMembers(rid);
            if (remaining == 0 || isHost) {
                for (auto& c : clients) {
                    if (c.fd != kInvalidSock && c.roomId == rid) {
                        closeSock(c.fd);
                        c.fd = kInvalidSock;
                        c.paired = false;
                        c.roomId = -1;
                        c.slot = -1;
                    }
                }
                rooms.erase(std::remove_if(rooms.begin(), rooms.end(),
                                           [rid](const Room& r) { return r.id == rid; }),
                            rooms.end());
            }
        }
    };

    g_semaphore->release();
    Net_CreateWake();

    while (g_serverRunning) {
        clients.erase(std::remove_if(clients.begin(), clients.end(),
                                     [](const Client& c) { return c.fd == kInvalidSock; }),
                      clients.end());

        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(listenFd, &rfds);
        sock_t maxFd = listenFd;
        for (const auto& c : clients) {
            FD_SET(c.fd, &rfds);
            if (c.fd > maxFd) maxFd = c.fd;
        }
        sock_t wakeFd;
        if ((wakeFd = Net_HandleWake(false)) != kInvalidSock)
        {
            FD_SET(wakeFd, &rfds);
            if (wakeFd > maxFd) maxFd = wakeFd;
        }

        if (select(static_cast<int>(maxFd + 1), &rfds, nullptr, nullptr, nullptr) < 0) {
            break;
        }

        if (wakeFd != kInvalidSock && FD_ISSET(wakeFd, &rfds))
        {
            Net_HandleWake(true);
            platform::log("Host require shutdown server.");
            continue;
        }

        if (FD_ISSET(listenFd, &rfds)) {
            sock_t cfd = accept(listenFd, nullptr, nullptr);
            if (cfd != kInvalidSock) {
                Client nc;
                nc.fd = cfd;
                clients.push_back(std::move(nc));
                platform::log("[+] Client connected (total=%u)", static_cast<unsigned>(clients.size()));
            }
        }

        char buf[4096];
        for (size_t i = 0; i < clients.size(); ++i) {
            if (clients[i].fd == kInvalidSock || !FD_ISSET(clients[i].fd, &rfds)) continue;
            const int n = recv(clients[i].fd, buf, sizeof(buf), 0);
            if (n <= 0) {
                platform::log("[-] Client disconnected");
                dropClient(i);
                continue;
            }

            if (clients[i].paired) {
                const int rid = clients[i].roomId;
                for (size_t j = 0; j < clients.size(); ++j) {
                    if (j != i && clients[j].fd != kInvalidSock && clients[j].roomId == rid) {
                        send(clients[j].fd, buf, n, 0);
                    }
                }
                continue;
            }

            clients[i].ctrlBuf.append(buf, static_cast<size_t>(n));
            size_t nl = clients[i].ctrlBuf.find('\n');
            if (nl != std::string::npos) {
                std::string line = clients[i].ctrlBuf.substr(0, nl);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                clients[i].ctrlBuf.clear();

                if (line.rfind("HOST ", 0) == 0) {
                    std::string rest = line.substr(5);
                    std::string gid = rest;
                    int maxSlots = 2;
                    size_t sp = rest.find(' ');
                    if (sp != std::string::npos) {
                        gid = rest.substr(0, sp);
                        int parsed = std::atoi(rest.substr(sp + 1).c_str());
                        if (parsed >= 2 && parsed <= 16) maxSlots = parsed;
                    }
                    Room r;
                    r.id = nextRoomId++;
                    r.gameId = gid;
                    r.maxSlots = maxSlots;
                    rooms.push_back(r);

                    clients[i].roomId = r.id;
                    clients[i].slot = 0;
                    sendStr(clients[i].fd, "WAIT\n");
                    platform::log("[HOST] Room #%d for '%s' (1/%d slots)",
                                r.id, gid.c_str(), maxSlots);
                } else if (line.rfind("JOIN ", 0) == 0) {
                    const std::string gid = line.substr(5);
                    Room* target = nullptr;
                    for (auto& r : rooms) {
                        if (!r.started && r.gameId == gid && countRoomMembers(r.id) < r.maxSlots) {
                            target = &r;
                            break;
                        }
                    }
                    if (!target) {
                        sendStr(clients[i].fd, "NONE\n");
                        platform::log("[JOIN] No open room for '%s'", gid.c_str());
                    } else {
                        const int curCount = countRoomMembers(target->id);
                        clients[i].roomId = target->id;
                        clients[i].slot = curCount;
                        const int newCount = curCount + 1;
                        platform::log("[JOIN] Room #%d '%s' (%d/%d slots)",
                                    target->id, gid.c_str(), newCount, target->maxSlots);
                        if (newCount >= target->maxSlots) {
                            target->started = true;
                            for (auto& c : clients) {
                                if (c.fd != kInvalidSock && c.roomId == target->id) {
                                    c.paired = true;
                                    sendStr(c.fd, "GO\n");
                                }
                            }
                            platform::log("[ROOM #%d] Full (%d/%d) -> GO!",
                                        target->id, newCount, target->maxSlots);
                        } else {
                            sendStr(clients[i].fd, "WAIT\n");
                        }
                    }
                }
            }
        }
    }

    platform::log("Drop all client from server......");
    for (size_t i = 0; i < clients.size(); ++i) {
        if (clients[i].fd == kInvalidSock) continue;
        platform::log("[-] Drop client %d", i);
        dropClient(i);
    }

    closeSock(listenFd);

    platform::log("Server exit.");
    Net_DestroyWake();
    g_serverRunning = false;
}

}  // namespace

bool Net_StartServer()
{
    if (g_thread)
    {
        platform::log("Server thread is running!");
        return false;
    }

    g_semaphore = new c3d::semaphore;
    g_serverRunning = true;
    g_thread = new std::thread(server_main);
    g_semaphore->acquire();
    delete g_semaphore;
    g_semaphore = nullptr;
    platform::log("Server thread is running.");
    return true;
}

bool Net_StopServer()
{
    if (!g_thread)
    {
        platform::log("Server thread is not running.");
        return false;
    }

    g_serverRunning = false;
    platform::log("Waiting server exit......");
    Net_NotifyWake();
    g_thread->join();
    Net_DestroyWake();
    delete g_thread;
    g_thread = nullptr;
    platform::log("Server thread is exit.");
    return true;
}
