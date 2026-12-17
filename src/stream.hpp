// SPDX-License-Identifier: MIT
// A TCP connection to the Archipelago server, plain (ws://) or through TLS (wss://). The sockets
// are the bridge's own (net.hpp, no SIGPIPE); mbedTLS only does the TLS on top. Used by the
// bridge's thread only.
#pragma once
#include <atomic>
#include <cstddef>
#include <memory>
#include <string>

namespace rac2ap {
class Stream {
public:
    Stream();
    ~Stream();
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

    // Connects to host:port within timeout_ms, with TLS when tls is set (the certificate checked
    // against this system's roots, for host's name). False and error saying why on failure.
    bool open(const std::string& host, int port, bool tls, int timeout_ms, std::string& error);
    void close();
    bool is_open() const;

    // Sends every byte; false when the connection broke or stalled past timeout_ms.
    bool write(const char* data, std::size_t size, int timeout_ms = 10000);

    // Waits up to timeout_ms for bytes: how many were read, 0 when none came, -1 when the
    // connection closed or broke.
    long read(char* out, std::size_t size, int timeout_ms);

    // Waits give up as soon as *running turns false (the mod unloading).
    void cancel_on(const std::atomic<bool>* running) { running_ = running; }

private:
    struct State;
    std::unique_ptr<State> state_;
    const std::atomic<bool>* running_ = nullptr;
};

// How many root certificates this system has for checking a server (loaded once).
int system_root_count();
}
