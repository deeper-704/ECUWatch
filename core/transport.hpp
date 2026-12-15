#pragma once
#include "protocol.hpp"
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __QNXNTO__
#include <sys/neutrino.h>
#endif

namespace ecu {
#ifdef __QNXNTO__
inline constexpr const char* platform = "QNX 8.0";
inline constexpr const char* transport = "Native message passing";
inline int client_connect(int parent, int channel) {
    return ConnectAttach(0, parent, channel, _NTO_SIDE_CHANNEL, 0);
}
inline bool exchange(int fd, const Beat& b, Ack& a) {
    uint64_t timeout = 250 * ms;
    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                     nullptr, &timeout, nullptr) < 0) return false;
    return MsgSend(fd, &b, sizeof b, &a, sizeof a) == 0 && a.protocol == version;
}
#else
inline constexpr const char* platform = "Host simulation";
inline constexpr const char* transport = "Unix socket pairs";
inline int client_connect(int, int) { return STDIN_FILENO; }
inline bool exchange(int fd, const Beat& b, Ack& a) {
    if (send(fd, &b, sizeof b, 0) != sizeof b) return false;
    pollfd p{fd, POLLIN, 0};
    return poll(&p, 1, 250) > 0 && recv(fd, &a, sizeof a, 0) == sizeof a &&
           a.protocol == version;
}
#endif
}
