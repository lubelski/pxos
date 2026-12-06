// The simulator's sync link (store/sync.h): a TCP connection to a desktop
// listening on this computer, made when the serial command "sync" asks,
// after the radio's model has "joined" (sim/wifi_model.cpp).
// Each read waits at most 10 s (or what setReadTimeoutMs() says, while a
// person types a pairing code), so a desktop that stops answering ends the
// session instead of the run, and checks the wait hook every 30 ms, as the
// device's link does, so Stop is seen. The firmware's own code
// never opens a socket; this file stands where a Wi-Fi link would.

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "net/wifi.h"
#include "sim_host.h"
#include "store/sync.h"

namespace store {

namespace {

class SocketLink : public SyncLink {
 public:
  explicit SocketLink(int fd) : fd_(fd) {}
  ~SocketLink() override { ::close(fd_); }
  bool send(const uint8_t* data, size_t len) override {
    while (len > 0) {
      const ssize_t n = ::send(fd_, data, len, 0);
      if (n <= 0) return false;
      data += n;
      len -= static_cast<size_t>(n);
    }
    return true;
  }
  int receive(uint8_t* buf, size_t max) override {
    for (uint32_t waited = 0;; waited += 30) {
      pollfd p{fd_, POLLIN, 0};
      const int ready = ::poll(&p, 1, 30);
      if (ready < 0) return -1;
      if (ready > 0) break;
      // The wait moves the virtual clock, as the device's would, so the
      // Sync app's poll of Stop runs meanwhile.
      sim::advance(30);
      if (waited >= timeoutMs_ || net::waitStopped()) return -1;
    }
    const ssize_t n = ::recv(fd_, buf, max, 0);
    return n < 0 ? -1 : static_cast<int>(n);
  }
  void setReadTimeoutMs(uint32_t ms) override { timeoutMs_ = ms ? ms : net::kReadTimeoutMs; }

 private:
  int fd_;
  uint32_t timeoutMs_ = net::kReadTimeoutMs;
};

}  // namespace

SyncLink* openSyncLink(const char* address) {
  // As on the device, only with the radio joined.
  if (!net::radioIsOn()) return nullptr;
  const std::string a(address ? address : "");
  const size_t colon = a.rfind(':');
  if (colon == std::string::npos) return nullptr;
  const std::string host = a.substr(0, colon), port = a.substr(colon + 1);
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* res = nullptr;
  if (::getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0) return nullptr;
  int fd = -1;
  for (addrinfo* p = res; p; p = p->ai_next) {
    fd = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
    if (fd < 0) continue;
    if (::connect(fd, p->ai_addr, p->ai_addrlen) == 0) break;
    ::close(fd);
    fd = -1;
  }
  ::freeaddrinfo(res);
  if (fd < 0) return nullptr;
  timeval tv{};
  tv.tv_sec = 10;
  ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  const int one = 1;
  ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
#ifdef SO_NOSIGPIPE
  ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
  return new SocketLink(fd);
}

void closeSyncLink(SyncLink* link) { delete link; }

}  // namespace store
