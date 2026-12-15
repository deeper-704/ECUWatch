#include "export.hpp"
#include <arpa/inet.h>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mutex>
#include <spawn.h>
#include <stdexcept>
#include <sys/wait.h>
#include <thread>

extern char** environ;
using namespace ecu;
namespace {
volatile sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }
void cloexec(int fd) {
    if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) throw std::runtime_error("fcntl");
}
struct Monitor {
    Health h;
    std::mutex lock;
    std::string binary;
    int channel = -1;
#ifndef __QNXNTO__
    int links[count][2]{};
#endif
    explicit Monitor(std::string path) : binary(std::move(path)) {
#ifdef __QNXNTO__
        channel = ChannelCreate(0);
        if (channel < 0) throw std::runtime_error("ChannelCreate failed");
#else
        for (auto& pair : links) {
            if (socketpair(AF_UNIX, SOCK_DGRAM, 0, pair) < 0) throw std::runtime_error("socketpair");
            for (int fd : pair) cloexec(fd);
        }
#endif
    }
    bool launch(int id) {
        auto& u = h.units[id];
        auto parent = std::to_string(getpid()), ch = std::to_string(channel);
        const char* args[] = {binary.c_str(), "--type", specs[id].name, parent.c_str(), ch.c_str(), nullptr};
        posix_spawn_file_actions_t actions;
        if (posix_spawn_file_actions_init(&actions) != 0) return false;
#ifndef __QNXNTO__
        // The previous process may have exited with an unread acknowledgement.
        char stale[sizeof(Beat) + 1];
        for (int fd : links[id])
            while (recv(fd, stale, sizeof stale, MSG_DONTWAIT) > 0) {}
        if (posix_spawn_file_actions_adddup2(&actions, links[id][1], STDIN_FILENO) != 0) {
            posix_spawn_file_actions_destroy(&actions);
            return false;
        }
#endif
        pid_t pid = 0;
        int err = posix_spawn(&pid, binary.c_str(), &actions, nullptr, const_cast<char**>(args), environ);
        posix_spawn_file_actions_destroy(&actions);
        if (err) { std::cerr << binary << ": " << strerror(err) << '\n'; return false; }
        u.pid = pid;
        u.beat = {};
        u.last = 0;
        u.launched = now();
        u.streak = 0;
        h.log(id, "INFO", "Started PID " + std::to_string(pid), u.launched);
        return true;
    }
    bool terminate(int id) {
        auto& u = h.units[id];
        if (u.pid <= 0) return true;
        if (kill(u.pid, SIGKILL) < 0 && errno != ESRCH) return false;
        while (waitpid(u.pid, nullptr, 0) < 0 && errno == EINTR) {}
        u.pid = 0;
        u.frozen = false;
        return true;
    }
    ~Monitor() {
        for (int i = 0; i < count; ++i) terminate(i);
#ifdef __QNXNTO__
        if (channel >= 0) ChannelDestroy(channel);
#endif
    }
    bool accept_beat(const Beat& b, int source, Ack& reply) {
        auto t = now();
        if (b.id < 0 || b.id >= count) return false;
        auto& u = h.units[b.id];
        if (source != u.pid || !valid(b, source, t) || b.sequence <= u.beat.sequence) return false;
        h.observe(b,t);
        reply.mode = u.mode;
        return true;
    }
    void receive() {
#ifdef __QNXNTO__
        uint64_t timeout = 5 * ms;
        struct _msg_info info{};
        Beat b{};
        if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, nullptr, &timeout, nullptr) < 0)
            throw std::runtime_error("receive timeout setup");
        auto rc = MsgReceive(channel, &b, sizeof b, &info);
        if (rc <= 0) return;
        std::lock_guard<std::mutex> guard(lock);
        Ack a{};
        if (info.srcmsglen == sizeof b && info.msglen == sizeof b && accept_beat(b,info.pid,a))
            MsgReply(rc,0,&a,sizeof a);
        else MsgError(rc,EINVAL);
#else
        pollfd p[count];
        for (int i = 0; i < count; ++i) p[i] = {links[i][0], POLLIN, 0};
        if (poll(p,count,5) <= 0) return;
        for (int i = 0; i < count; ++i) {
            if (!(p[i].revents & POLLIN)) continue;
            std::lock_guard<std::mutex> guard(lock);
            char buffer[sizeof(Beat)+1];
            auto n = recv(p[i].fd, buffer, sizeof buffer, MSG_DONTWAIT);
            if (n < 0) continue;
            Beat b{};
            Ack a{};
            a.protocol = 0;
            if (n == sizeof b) {
                std::memcpy(&b, buffer, sizeof b);
                if (b.id == i && accept_beat(b,b.pid,a)) a.protocol = version;
            }
            send(p[i].fd, &a, sizeof a, MSG_DONTWAIT);
        }
#endif
    }
    void tick() {
        std::lock_guard<std::mutex> guard(lock);
        auto t = now();
        for (int i = 0; i < count; ++i) {
            auto& u = h.units[i];
            if (u.pid > 0 && waitpid(u.pid,nullptr,WNOHANG) == u.pid) {
                u.pid = 0;
                h.log(i,"WARN","Process exited",t);
            }
        }
        h.watchdog(t);
    }
    std::string control(int id, const std::string& action) {
        std::lock_guard<std::mutex> guard(lock);
        auto& u = h.units[id];
        auto* trial = h.active(id);
        auto t = now();
        if (action == "reset") {
            if (!u.pid && !launch(id)) return "Restart failed";
            if (u.frozen && kill(u.pid,SIGCONT) < 0) return "Resume failed";
            u.frozen = false;
            u.mode = Mode::normal;
            if (trial && !trial->reset) trial->reset = t;
            u.streak = 0;
            u.status = "Recovering";
            h.log(id,"COMMAND","Recovery requested",t);
            return {};
        }
        if (trial || u.status != "Healthy" || u.pid <= 0) return "Recover the ECU before another injection";
        if (action == "crash") {
            if (!terminate(id)) return "Termination failed";
        } else if (action == "freeze") {
            if (kill(u.pid,SIGSTOP) < 0) return "Freeze failed";
            u.frozen = true;
        } else if (action == "delay") u.mode = Mode::delay;
        else if (action == "anomaly") u.mode = Mode::anomaly;
        else if (action == "loss") u.mode = Mode::loss;
        else return "Unknown fault";
        h.begin(id,action,t);
        return {};
    }
    std::string request(const std::string& line) {
        if (line == "snapshot") {
            Health copy;
            int64_t t;
            {
                std::lock_guard<std::mutex> guard(lock);
                copy = h;
                t = now();
            }
            return snapshot(copy,t);
        }
        std::istringstream in(line);
        std::string verb, name, action, extra;
        if (!(in >> verb >> name >> action) || verb != "control" || index(name)<0 || in >> extra)
            return "{\"error\":\"Invalid command\"}\n";
        auto err = control(index(name),action);
        return err.empty() ? "{\"ok\":true}\n" : "{\"error\":" + quote(err) + "}\n";
    }
};
int listener(int port) {
    int fd = socket(AF_INET,SOCK_STREAM,0);
    if (fd < 0) throw std::runtime_error(strerror(errno));
    cloexec(fd);
    int on = 1;
    setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&on,sizeof on);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(fd,reinterpret_cast<sockaddr*>(&a),sizeof a) < 0 || listen(fd,16)<0)
        throw std::runtime_error(std::string("Monitor listener: ") + strerror(errno));
    return fd;
}
void serve(int fd, Monitor& m, std::ofstream& log) {
    uint64_t written = 0;
    do {
        std::deque<Event> batch;
        {
            std::lock_guard<std::mutex> guard(m.lock);
            for (auto it = m.h.events.rbegin(); it != m.h.events.rend() && it->number > written; ++it)
                batch.push_front(*it);
        }
        for (const auto& e : batch) { log << event_json(e) << '\n'; written = e.number; }
        if (!batch.empty()) log.flush();
        pollfd p{fd,POLLIN,0};
        if (poll(&p,1,50) <= 0) continue;
        int c = accept(fd,nullptr,nullptr);
        if (c < 0) continue;
        cloexec(c);
        timeval tv{0,250000};
        setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
        setsockopt(c,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
        std::string line;
        char ch;
        const auto expires = now() + 250 * ms;
        while (line.size() < 100 && now() < expires && recv(c,&ch,1,0)==1) {
            if (ch == '\n') {
                auto out = m.request(line);
                size_t pos = 0;
                while (pos < out.size()) {
                    auto n = send(c,out.data()+pos,out.size()-pos,0);
                    if (n <= 0) break;
                    pos += n;
                }
                break;
            }
            line += ch;
        }
        close(c);
    } while (!stopping);
}
}
int main(int argc, char** argv) {
    try {
        int port = argc > 1 ? std::stoi(argv[1]) : 8765;
        if (port < 1 || port > 65535) throw std::runtime_error("Invalid control port");
        std::ofstream log(argc > 2 ? argv[2] : "events.jsonl",std::ios::app);
        if (!log) throw std::runtime_error("Cannot open event log");
        int fd = listener(port);
        signal(SIGPIPE,SIG_IGN);
        signal(SIGTERM,stop);
        signal(SIGINT,stop);
        std::string path(argv[0]);
        auto slash = path.rfind('/');
        Monitor m((slash == std::string::npos ? "./" : path.substr(0,slash+1)) + "virtual_ecu");
        m.h.log(-1,"INFO","Monitor initialized",now());
        for (int i = 0; i < count; ++i)
            if (!m.launch(i)) throw std::runtime_error("ECU launch failed");
        std::cout << platform << " | " << transport << " | 127.0.0.1:" << port << std::endl;
        std::thread network(serve,fd,std::ref(m),std::ref(log));
        while (!stopping) { m.receive(); m.tick(); }
        network.join();
        close(fd);
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
