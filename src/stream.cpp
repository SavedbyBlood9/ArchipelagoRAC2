// SPDX-License-Identifier: MIT
// The bridge's connection (stream.hpp): non-blocking sockets from net.hpp, waited on with select,
// and mbedTLS's TLS client on top of them through its BIO callbacks.
#include "stream.hpp"
#include "net.hpp"

#include <chrono>
#include <mutex>
#include <string>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#ifdef _WIN32
#include <wincrypt.h>
#endif

namespace rac2ap {
namespace {
using Clock = std::chrono::steady_clock;

struct Roots {
    mbedtls_x509_crt chain;
    int count = 0;
};

#ifndef _WIN32
// Where Linux distributions, macOS, the BSDs and Android keep their root certificates.
const char* const kRootFiles[] = {
    "/etc/ssl/certs/ca-certificates.crt",
    "/etc/pki/tls/certs/ca-bundle.crt",
    "/etc/ssl/ca-bundle.pem",
    "/etc/pki/tls/cacert.pem",
    "/etc/ssl/cert.pem",
};
const char* const kRootFolders[] = {"/system/etc/security/cacerts", "/etc/ssl/certs"};
#endif

int count_certificates(const mbedtls_x509_crt& chain) {
    int count = 0;
    for (const mbedtls_x509_crt* c = &chain; c && c->raw.p; c = c->next) ++count;
    return count;
}

Roots& roots() {
    static Roots r;
    static std::once_flag once;
    std::call_once(once, [] {
        mbedtls_x509_crt_init(&r.chain);
#ifdef _WIN32
        if (HCERTSTORE store = CertOpenSystemStoreW(0, L"ROOT")) {
            PCCERT_CONTEXT cert = nullptr;
            while ((cert = CertEnumCertificatesInStore(store, cert)) != nullptr)
                if (cert->dwCertEncodingType & X509_ASN_ENCODING)
                    mbedtls_x509_crt_parse_der(&r.chain, cert->pbCertEncoded, cert->cbCertEncoded);
            CertCloseStore(store, 0);
        }
#else
        for (const char* file : kRootFiles) {
            mbedtls_x509_crt_parse_file(&r.chain, file);
            if (count_certificates(r.chain) > 0) break;
        }
        if (count_certificates(r.chain) == 0)
            for (const char* folder : kRootFolders) {
                mbedtls_x509_crt_parse_path(&r.chain, folder);
                if (count_certificates(r.chain) > 0) break;
            }
#endif
        r.count = count_certificates(r.chain);
    });
    return r;
}

bool crypto_ready() {
    static const bool ready = psa_crypto_init() == PSA_SUCCESS;
    return ready;
}

std::string tls_error(int code) {
    char text[160] = {};
    mbedtls_strerror(code, text, sizeof text);
    return text;
}

int remaining_ms(Clock::time_point deadline) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    return left > 0 ? static_cast<int>(left) : 0;
}

// Waits until the socket can be read (or written): 1 when it can, 0 on timeout, -1 on an error.
int wait(net::socket_t sock, bool for_write, int timeout_ms) {
    fd_set set, errors;
    FD_ZERO(&set);
    FD_ZERO(&errors);
    FD_SET(sock, &set);
    FD_SET(sock, &errors);
    timeval timeout{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
    const int ready = select(net::nfds(sock), for_write ? nullptr : &set, for_write ? &set : nullptr,
                             &errors, &timeout);
    if (ready < 0 || FD_ISSET(sock, &errors)) return -1;
    return ready > 0 && FD_ISSET(sock, &set) ? 1 : 0;
}

// wait() until deadline, in short slices so that a stop is noticed: -1 once *running is false.
int wait_until(net::socket_t sock, bool for_write, Clock::time_point deadline, const std::atomic<bool>* running) {
    for (;;) {
        const int left = remaining_ms(deadline);
        const int ready = wait(sock, for_write, left < 100 ? left : 100);
        if (ready != 0 || left <= 100) return ready;
        if (running && !*running) return -1;
    }
}
}  // namespace

struct Stream::State {
    net::socket_t sock = net::invalid;
    bool tls = false;
    bool started = false;  // net::startup() done
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;

    State() {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&drbg);
        mbedtls_ssl_config_init(&conf);
        mbedtls_ssl_init(&ssl);
    }
    ~State() {
        if (tls) mbedtls_ssl_close_notify(&ssl);  // best effort: the socket does not block
        if (sock != net::invalid) net::close(sock);
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&conf);
        mbedtls_ctr_drbg_free(&drbg);
        mbedtls_entropy_free(&entropy);
        if (started) net::cleanup();
    }

    static int send_cb(void* context, const unsigned char* data, size_t size) {
        auto* s = static_cast<State*>(context);
        const int n = net::send(s->sock, reinterpret_cast<const char*>(data), size);
        if (n >= 0) return n;
        return net::would_block() ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_NET_SEND_FAILED;
    }
    static int recv_cb(void* context, unsigned char* out, size_t size) {
        auto* s = static_cast<State*>(context);
        const int n = static_cast<int>(recv(s->sock, reinterpret_cast<char*>(out), static_cast<int>(size), 0));
        if (n >= 0) return n;  // 0: the peer closed the connection
        return net::would_block() ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_NET_RECV_FAILED;
    }
};

Stream::Stream() = default;
Stream::~Stream() = default;

bool Stream::open(const std::string& host, int port, bool tls, int timeout_ms, std::string& error) {
    close();
    auto state = std::make_unique<State>();
    if (!net::startup()) {
        error = "Could not start networking";
        return false;
    }
    state->started = true;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* found = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0 || !found) {
        error = "Could not find " + host;
        return false;
    }
    for (addrinfo* a = found; a && state->sock == net::invalid; a = a->ai_next) {
        net::socket_t sock = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (sock == net::invalid) continue;
        net::set_nonblocking(sock);
        bool connected = connect(sock, a->ai_addr, static_cast<net::socklen>(a->ai_addrlen)) == 0;
        if (!connected && net::connecting() && wait_until(sock, true, deadline, running_) > 0) {
            int failure = 0;
            net::socklen size = sizeof failure;
            getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&failure), &size);
            connected = failure == 0;
        }
        if (connected) state->sock = sock;
        else net::close(sock);
    }
    freeaddrinfo(found);
    if (state->sock == net::invalid) {
        error = "Could not connect to " + host + ":" + std::to_string(port);
        return false;
    }

    if (tls) {
        Roots& r = roots();
        static const char kPersonal[] = "archipelago-rac2";
        int code = 0;
        if (!crypto_ready()) {
            error = "TLS: the crypto library did not start";
            return false;
        }
        if (r.count == 0) {
            error = "TLS: this system's root certificates were not found";
            return false;
        }
        if ((code = mbedtls_ctr_drbg_seed(&state->drbg, mbedtls_entropy_func, &state->entropy,
                                          reinterpret_cast<const unsigned char*>(kPersonal), sizeof kPersonal - 1)) != 0
            || (code = mbedtls_ssl_config_defaults(&state->conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                                   MBEDTLS_SSL_PRESET_DEFAULT)) != 0) {
            error = "TLS: " + tls_error(code);
            return false;
        }
        mbedtls_ssl_conf_authmode(&state->conf, MBEDTLS_SSL_VERIFY_REQUIRED);
        mbedtls_ssl_conf_ca_chain(&state->conf, &r.chain, nullptr);
        mbedtls_ssl_conf_rng(&state->conf, mbedtls_ctr_drbg_random, &state->drbg);
        if ((code = mbedtls_ssl_setup(&state->ssl, &state->conf)) != 0
            || (code = mbedtls_ssl_set_hostname(&state->ssl, host.c_str())) != 0) {
            error = "TLS: " + tls_error(code);
            return false;
        }
        mbedtls_ssl_set_bio(&state->ssl, state.get(), State::send_cb, State::recv_cb, nullptr);
        state->tls = true;
        while ((code = mbedtls_ssl_handshake(&state->ssl)) != 0) {
            const bool more = code == MBEDTLS_ERR_SSL_WANT_READ || code == MBEDTLS_ERR_SSL_WANT_WRITE;
            if (!more || wait_until(state->sock, code == MBEDTLS_ERR_SSL_WANT_WRITE, deadline, running_) <= 0) {
                state->tls = false;  // no close_notify for a handshake that never finished
                if (!more) {
                    error = "TLS: " + tls_error(code);
                    const uint32_t flags = mbedtls_ssl_get_verify_result(&state->ssl);
                    if (code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && flags != 0 && flags != uint32_t(-1)) {
                        char why[256] = {};
                        mbedtls_x509_crt_verify_info(why, sizeof why, "", flags);
                        std::string text = why;
                        while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
                        error += " (" + text + ")";
                    }
                } else error = "TLS: the server did not answer in time";
                return false;
            }
        }
    }
    state_ = std::move(state);
    return true;
}

void Stream::close() { state_.reset(); }

bool Stream::is_open() const { return state_ != nullptr; }

bool Stream::write(const char* data, std::size_t size, int timeout_ms) {
    if (!state_) return false;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    std::size_t sent = 0;
    while (sent < size) {
        int n;
        bool want_write = true;
        if (state_->tls) {
            n = mbedtls_ssl_write(&state_->ssl, reinterpret_cast<const unsigned char*>(data + sent), size - sent);
            if (n == MBEDTLS_ERR_SSL_WANT_READ) want_write = false;
            else if (n < 0 && n != MBEDTLS_ERR_SSL_WANT_WRITE) return false;
        } else {
            n = net::send(state_->sock, data + sent, size - sent);
            if (n < 0 && !net::would_block()) return false;
        }
        if (n > 0) sent += static_cast<std::size_t>(n);
        else if (wait_until(state_->sock, want_write, deadline, running_) <= 0) return false;
    }
    return true;
}

long Stream::read(char* out, std::size_t size, int timeout_ms) {
    if (!state_) return -1;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    for (;;) {
        if (state_->tls) {
            const int n = mbedtls_ssl_read(&state_->ssl, reinterpret_cast<unsigned char*>(out), size);
            if (n > 0) return n;
            if (n == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;  // TLS 1.3: nothing to read yet
            if (n != MBEDTLS_ERR_SSL_WANT_READ && n != MBEDTLS_ERR_SSL_WANT_WRITE) return -1;
            const int ready = wait_until(state_->sock, n == MBEDTLS_ERR_SSL_WANT_WRITE, deadline, running_);
            if (ready <= 0) return ready;
        } else {
            const int ready = wait_until(state_->sock, false, deadline, running_);
            if (ready <= 0) return ready;
            const int n = static_cast<int>(recv(state_->sock, out, static_cast<int>(size), 0));
            if (n > 0) return n;
            if (n < 0 && net::would_block()) continue;
            return -1;
        }
    }
}

int system_root_count() { return roots().count; }
}  // namespace rac2ap
