// fpvDESK: see feed_server.h.
// SPDX-License-Identifier: GPL-2.0-only
#include "feed_server.h"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>

#include "log.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
#define CLOSESOCK closesocket
static const sock_t kBad = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
#define CLOSESOCK ::close
static const sock_t kBad = -1;
#endif

namespace fpvdesk {
namespace {

// The newest JPEG, shared by every client
struct Jpeg {
  std::mutex m;
  std::condition_variable cv;
  std::shared_ptr<const std::vector<uint8_t>> data;
  uint64_t seq = 0;
} g_jpeg;

bool send_all(sock_t s, const void *p, size_t n) {
  const char *c = static_cast<const char *>(p);
  while (n > 0) {
#if defined(_WIN32)
    const int k = ::send(s, c, int(std::min<size_t>(n, 1 << 20)), 0);
#elif defined(__APPLE__)
    const ssize_t k = ::send(s, c, n, 0);
#else
    const ssize_t k = ::send(s, c, n, MSG_NOSIGNAL);
#endif
    if (k <= 0) return false;
    c += k;
    n -= size_t(k);
  }
  return true;
}
bool send_str(sock_t s, const std::string &t) { return send_all(s, t.data(), t.size()); }

const char kPage[] =
    "<!doctype html><html><head><meta charset=utf-8><title>fpvDESK feed</title>"
    "<style>html,body{margin:0;height:100%;background:#000}img{width:100%;height:100%;object-fit:contain;"
    "display:block}</style></head><body><img src=\"/video.mjpg\" alt=\"\"></body></html>";

}  // namespace

bool FeedServer::start(int port, bool lan, int fps, int quality) {
  stop();
  _error.clear();
#if defined(_WIN32)
  static bool wsa = [] {
    WSADATA d;
    return WSAStartup(MAKEWORD(2, 2), &d) == 0;
  }();
  if (!wsa) {
    _error = "networking didn't start";
    return false;
  }
#else
  signal(SIGPIPE, SIG_IGN);  // a viewer that goes away mid-picture
#endif
  sock_t s = ::socket(AF_INET, SOCK_STREAM, 0);
  if (s == kBad) {
    _error = "no socket";
    return false;
  }
  int one = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char *>(&one), sizeof one);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(uint16_t(port));
  a.sin_addr.s_addr = htonl(lan ? INADDR_ANY : INADDR_LOOPBACK);
  if (::bind(s, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0 || ::listen(s, 8) != 0) {
    CLOSESOCK(s);
    _error = "port " + std::to_string(port) + " is in use (another fpvDESK?)";
    return false;
  }
  _listen = intptr_t(s);
  _port = port;
  _fps = fps;
  _quality = quality;
  _running = true;
  _tap.listeners++;
  _encode = std::thread([this] { encode_loop(); });
  _accept = std::thread([this] { accept_loop(); });
  KP_LOGI("feed: serving the picture at http://%s:%d/", lan ? "0.0.0.0" : "127.0.0.1", port);
  return true;
}

void FeedServer::stop() {
  if (!_running.exchange(false)) return;
  _tap.listeners--;
  _tap.wake();
  {
    std::lock_guard<std::mutex> l(g_jpeg.m);
    g_jpeg.cv.notify_all();
  }
  if (_listen != -1) {
#if defined(_WIN32)
    ::shutdown(sock_t(_listen), SD_BOTH);
#else
    ::shutdown(sock_t(_listen), SHUT_RDWR);
#endif
    CLOSESOCK(sock_t(_listen));
    _listen = -1;
  }
  if (_accept.joinable()) _accept.join();
  if (_encode.joinable()) _encode.join();
  KP_LOGI("feed: stopped");
}

void FeedServer::encode_loop() {
  uint64_t seen = 0;
  std::vector<uint8_t> px;
  int w = 0, h = 0;
  auto last = std::chrono::steady_clock::now() - std::chrono::seconds(1);
  const auto every = std::chrono::microseconds(1000000 / std::max(1, _fps));
  while (_running) {
    if (!_tap.next(&seen, px, &w, &h, std::chrono::milliseconds(200))) continue;
    if (_clients == 0) continue;  // nobody watching: don't spend the CPU
    const auto now = std::chrono::steady_clock::now();
    if (now - last < every) continue;
    last = now;
    auto out = std::make_shared<std::vector<uint8_t>>();
    out->reserve(size_t(w) * h / 4);
    stbi_write_jpg_to_func(
        [](void *ctx, void *data, int size) {
          auto *v = static_cast<std::vector<uint8_t> *>(ctx);
          const auto *b = static_cast<const uint8_t *>(data);
          v->insert(v->end(), b, b + size);
        },
        out.get(), w, h, 4, px.data(), _quality);
    {
      std::lock_guard<std::mutex> l(g_jpeg.m);
      g_jpeg.data = std::move(out);
      g_jpeg.seq++;
    }
    g_jpeg.cv.notify_all();
  }
}

void FeedServer::accept_loop() {
  while (_running) {
    sockaddr_in a{};
    socklen_t n = sizeof a;
    const sock_t c = ::accept(sock_t(_listen), reinterpret_cast<sockaddr *>(&a), &n);
    if (c == kBad) {
      if (!_running) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      continue;
    }
    std::thread([this, c] { serve(intptr_t(c)); }).detach();
  }
}

void FeedServer::serve(intptr_t sock) {
  const sock_t s = sock_t(sock);
  int one = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&one), sizeof one);
#if defined(__APPLE__)
  setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
  // the request line is all that matters
  char buf[2048];
  int got = 0;
  while (got < int(sizeof buf) - 1) {
    const int k = int(::recv(s, buf + got, sizeof buf - 1 - got, 0));
    if (k <= 0) break;
    got += k;
    buf[got] = 0;
    if (std::strstr(buf, "\r\n\r\n") || std::strstr(buf, "\n\n")) break;
  }
  buf[got] = 0;
  std::string path = "/";
  if (std::strncmp(buf, "GET ", 4) == 0) {
    const char *e = std::strchr(buf + 4, ' ');
    if (e) path.assign(static_cast<const char *>(buf + 4), e);
  }
  const std::string cors = "Access-Control-Allow-Origin: *\r\nCache-Control: no-cache, no-store\r\n";
  if (path == "/" || path == "/obs" || path == "/index.html") {
    send_str(s, "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n" + cors +
                    "Content-Length: " + std::to_string(sizeof kPage - 1) + "\r\nConnection: close\r\n\r\n");
    send_all(s, kPage, sizeof kPage - 1);
  } else if (path == "/frame.jpg" || path == "/video.mjpg") {
    const bool stream = path == "/video.mjpg";
    _clients++;
    uint64_t seen = 0;
    bool ok = !stream || send_str(s, "HTTP/1.1 200 OK\r\nContent-Type: multipart/x-mixed-replace; boundary=fpvdesk\r\n" +
                                         cors + "Connection: close\r\n\r\n");
    while (ok && _running) {
      std::shared_ptr<const std::vector<uint8_t>> j;
      {
        std::unique_lock<std::mutex> l(g_jpeg.m);
        g_jpeg.cv.wait_for(l, std::chrono::seconds(2), [&] { return !_running || (g_jpeg.data && g_jpeg.seq != seen); });
        if (!_running) break;
        if (!g_jpeg.data || g_jpeg.seq == seen) {
          if (!stream) break;  // no picture yet
          continue;
        }
        j = g_jpeg.data;
        seen = g_jpeg.seq;
      }
      const std::string head =
          stream ? "--fpvdesk\r\nContent-Type: image/jpeg\r\nContent-Length: " + std::to_string(j->size()) + "\r\n\r\n"
                 : "HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\n" + cors + "Content-Length: " +
                       std::to_string(j->size()) + "\r\nConnection: close\r\n\r\n";
      ok = send_str(s, head) && send_all(s, j->data(), j->size()) && (!stream || send_str(s, "\r\n"));
      if (!stream) break;
    }
    if (!stream && seen == 0)
      send_str(s, "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    _clients--;
  } else {
    send_str(s, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
  }
  CLOSESOCK(s);
}

std::string FeedServer::lan_url() const {
  std::string ip;
#if defined(_WIN32)
  // the address a UDP socket would leave from towards the internet (nothing is sent)
  sock_t s = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (s != kBad) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    inet_pton(AF_INET, "8.8.8.8", &a.sin_addr);
    if (::connect(s, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0) {
      sockaddr_in me{};
      int n = sizeof me;
      if (getsockname(s, reinterpret_cast<sockaddr *>(&me), &n) == 0) {
        char t[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &me.sin_addr, t, sizeof t)) ip = t;
      }
    }
    CLOSESOCK(s);
  }
#else
  ifaddrs *list = nullptr;
  if (getifaddrs(&list) == 0) {
    for (ifaddrs *i = list; i; i = i->ifa_next) {
      if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
      char t[INET_ADDRSTRLEN];
      inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr, t, sizeof t);
      if (std::strncmp(t, "127.", 4) == 0 || std::strncmp(t, "169.254.", 8) == 0) continue;
      ip = t;
      break;
    }
    freeifaddrs(list);
  }
#endif
  return ip.empty() ? "" : "http://" + ip + ":" + std::to_string(_port) + "/";
}

}  // namespace fpvdesk
