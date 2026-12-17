#pragma once

// Portable socket facade: POSIX sockets on macOS/Linux, Winsock2 on
// Windows. Keeps call sites identical — socket()/bind()/listen()/etc.
// share names across both APIs; only the handle type, close/send/recv
// signatures, addrlen types and poll differ.
//
// Include this INSTEAD of <sys/socket.h>/<winsock2.h> directly:
//
//   #include "network/socket_compat.h"

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

// POSIX shutdown() direction names -> Winsock SD_* equivalents.
#define SHUT_RD   SD_RECEIVE
#define SHUT_WR   SD_SEND
#define SHUT_RDWR SD_BOTH

namespace network {

using Socket = SOCKET;
constexpr Socket kInvalidSocket = INVALID_SOCKET;
using SockLen = int;  // winsock addrlen parameters are plain int

inline int sockClose(Socket s) { return closesocket(s); }
inline int sockSend(Socket s, const void* buf, std::size_t len, int flags) {
    return send(s, static_cast<const char*>(buf),
                static_cast<int>(len > static_cast<std::size_t>(INT32_MAX)
                                     ? INT32_MAX : len),
                flags);
}
inline int sockRecv(Socket s, void* buf, std::size_t len, int flags) {
    return recv(s, static_cast<char*>(buf),
                static_cast<int>(len > static_cast<std::size_t>(INT32_MAX)
                                     ? INT32_MAX : len),
                flags);
}
inline int sockPoll(pollfd* fds, unsigned long nfds, int timeout) {
    return WSAPoll(fds, nfds, timeout);
}

// WSAStartup once per process — safe to call repeatedly.
inline void socketApiInit() {
    static const bool initialized = [] {
        WSADATA data{};
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    (void)initialized;
}

} // namespace network

#else // POSIX

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

namespace network {

using Socket = int;
constexpr Socket kInvalidSocket = -1;
using SockLen = socklen_t;

inline int sockClose(Socket s) { return close(s); }
inline ssize_t sockSend(Socket s, const void* buf, std::size_t len, int flags) {
    return send(s, buf, len, flags);
}
inline ssize_t sockRecv(Socket s, void* buf, std::size_t len, int flags) {
    return recv(s, buf, len, flags);
}
inline int sockPoll(pollfd* fds, nfds_t nfds, int timeout) {
    return poll(fds, nfds, timeout);
}
inline void socketApiInit() {}

} // namespace network

#endif
