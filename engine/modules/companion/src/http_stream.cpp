#include "http_stream.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketHandle = SOCKET;
constexpr SocketHandle kNoSocket = INVALID_SOCKET;
#else
#include <fcntl.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
using SocketHandle = int;
constexpr SocketHandle kNoSocket = -1;
#endif

namespace devibe::companion {

namespace {

using Clock = std::chrono::steady_clock;

int msSince(Clock::time_point t) { return static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count()); }

void closeSocket(SocketHandle s) {
#ifdef _WIN32
  closesocket(s);
#else
  close(s);
#endif
}

void setBlocking(SocketHandle s, bool blocking) {
#ifdef _WIN32
  u_long mode = blocking ? 0 : 1;
  ioctlsocket(s, FIONBIO, &mode);
#else
  const int flags = fcntl(s, F_GETFL, 0);
  fcntl(s, F_SETFL, blocking ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK));
#endif
}

struct SocketGuard {
  SocketHandle s = kNoSocket;
  ~SocketGuard() {
    if (s != kNoSocket) closeSocket(s);
  }
};

// Waits until the socket can be read (or written). 1 = ready, 0 = not yet, -1 = error.
// A refused connection shows up as an error at once (Windows reports it in the "except" set), so
// "the LLM is not running" is known in a moment instead of after the whole timeout.
int waitSocket(SocketHandle s, bool forWrite, int ms) {
  fd_set set, failed;
  FD_ZERO(&set);
  FD_SET(s, &set);
  FD_ZERO(&failed);
  FD_SET(s, &failed);
  timeval tv;
  tv.tv_sec = ms / 1000;
  tv.tv_usec = (ms % 1000) * 1000;
#ifdef _WIN32
  const int r = select(0, forWrite ? nullptr : &set, forWrite ? &set : nullptr, &failed, &tv);
#else
  const int r = select(s + 1, forWrite ? nullptr : &set, forWrite ? &set : nullptr, &failed, &tv);
#endif
  if (r > 0 && FD_ISSET(s, &failed)) return -1;
  return r > 0 ? 1 : r;
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

}  // namespace

bool parseEndpoint(const std::string& endpoint, std::string& host, int& port) {
  std::string rest = endpoint;
  while (!rest.empty() && (rest.back() == '/' || rest.back() == ' ')) rest.pop_back();
  const std::string scheme = "http://";
  if (rest.compare(0, scheme.size(), scheme) != 0) return false;
  rest = rest.substr(scheme.size());
  port = 11434;
  const std::size_t colon = rest.rfind(':');
  if (colon != std::string::npos) {
    port = std::atoi(rest.substr(colon + 1).c_str());
    rest = rest.substr(0, colon);
  }
  host = rest;
  return !host.empty() && port > 0 && port < 65536;
}

HttpResult httpRequest(const std::string& host, int port, const std::string& method, const std::string& path,
                       const std::string& body, const HttpOptions& options,
                       const std::function<bool(const char*, std::size_t)>& onBody, const std::atomic<bool>& cancel) {
  HttpResult result;
#ifdef _WIN32
  static const bool started = [] {
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
  }();
  if (!started) {
    result.error = "WSAStartup failed";
    return result;
  }
#endif
  addrinfo hints{};
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* list = nullptr;
  if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &list) != 0 || !list) {
    result.error = "cannot resolve " + host;
    return result;
  }
  SocketGuard sock;
  for (addrinfo* a = list; a && sock.s == kNoSocket; a = a->ai_next) {
    const SocketHandle s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (s == kNoSocket) continue;
    setBlocking(s, false);
    connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen));
    const Clock::time_point start = Clock::now();
    bool connected = false;
    while (!cancel.load() && msSince(start) < options.connectTimeoutMs) {
      const int r = waitSocket(s, true, 100);
      if (r < 0) break;
      if (r > 0) {
        int err = 0;
        socklen_t len = sizeof(err);
        getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len);
        connected = err == 0;
        break;
      }
    }
    if (connected) sock.s = s;
    else closeSocket(s);
  }
  freeaddrinfo(list);
  if (sock.s == kNoSocket) {
    result.error = cancel.load() ? "cancelled" : "cannot connect to " + host + ":" + std::to_string(port);
    return result;
  }

  std::string request = method + " " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
                        "\r\nAccept: application/x-ndjson, application/json\r\nConnection: close\r\n";
  if (method == "POST") request += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
  request += "\r\n";
  if (method == "POST") request += body;
  for (std::size_t sent = 0; sent < request.size();) {
    if (cancel.load()) {
      result.error = "cancelled";
      return result;
    }
    if (waitSocket(sock.s, true, 100) <= 0) continue;
    const auto n = send(sock.s, request.data() + sent, static_cast<int>(std::min<std::size_t>(request.size() - sent, 65536)), 0);
    if (n <= 0) {
      result.error = "send failed";
      return result;
    }
    sent += static_cast<std::size_t>(n);
  }

  // Reads the answer: the header first, then the body (chunked, a known length, or until the end).
  std::string buffer;
  bool headerDone = false, chunked = false, gotBody = false, finished = false;
  long long remaining = -1;  // bytes of body still to come (-1: until the server closes)
  long long chunkLeft = 0;   // bytes left in the current chunk (chunked only)
  enum class ChunkState { Size, Data, DataEnd } chunkState = ChunkState::Size;
  Clock::time_point lastData = Clock::now();
  char temp[8192];

  auto deliver = [&](const char* data, std::size_t size) {
    if (size == 0) return true;
    gotBody = true;
    return onBody(data, size);
  };

  while (!finished) {
    if (cancel.load()) {
      result.error = "cancelled";
      return result;
    }
    const int limit = gotBody ? options.idleTimeoutMs : options.firstByteTimeoutMs;
    if (limit > 0 && msSince(lastData) > limit) {
      result.error = "timed out";
      result.timedOut = true;
      return result;
    }
    const int ready = waitSocket(sock.s, false, 100);
    if (ready < 0) {
      result.error = "connection error";
      return result;
    }
    if (ready == 0) continue;
    const auto n = recv(sock.s, temp, sizeof(temp), 0);
    if (n < 0) {
      result.error = "connection error";
      return result;
    }
    if (n == 0) break;  // the server closed: with "Connection: close" that is the normal end
    buffer.append(temp, static_cast<std::size_t>(n));
    if (!headerDone) {
      const std::size_t end = buffer.find("\r\n\r\n");
      if (end == std::string::npos) continue;
      const std::string header = lower(buffer.substr(0, end));
      buffer.erase(0, end + 4);
      headerDone = true;
      if (header.size() > 12) result.status = std::atoi(header.substr(9, 3).c_str());
      chunked = header.find("transfer-encoding: chunked") != std::string::npos;
      const std::size_t cl = header.find("content-length:");
      if (!chunked && cl != std::string::npos) remaining = std::atoll(header.c_str() + cl + 15);
    }
    lastData = Clock::now();
    if (!chunked) {
      std::size_t take = buffer.size();
      if (remaining >= 0) take = static_cast<std::size_t>(std::min<long long>(remaining, static_cast<long long>(take)));
      if (!deliver(buffer.data(), take)) return result.ok = true, result;
      buffer.erase(0, take);
      if (remaining >= 0) {
        remaining -= static_cast<long long>(take);
        if (remaining == 0) finished = true;
      }
      continue;
    }
    // chunked: "<hex size>\r\n<data>\r\n" ... "0\r\n\r\n"
    bool more = true;
    while (more && !finished) {
      switch (chunkState) {
        case ChunkState::Size: {
          const std::size_t eol = buffer.find("\r\n");
          if (eol == std::string::npos) {
            more = false;
            break;
          }
          chunkLeft = std::strtoll(buffer.substr(0, eol).c_str(), nullptr, 16);
          buffer.erase(0, eol + 2);
          if (chunkLeft == 0) finished = true;
          else chunkState = ChunkState::Data;
          break;
        }
        case ChunkState::Data: {
          if (buffer.empty()) {
            more = false;
            break;
          }
          const std::size_t take = static_cast<std::size_t>(std::min<long long>(chunkLeft, static_cast<long long>(buffer.size())));
          if (!deliver(buffer.data(), take)) return result.ok = true, result;
          buffer.erase(0, take);
          chunkLeft -= static_cast<long long>(take);
          if (chunkLeft == 0) chunkState = ChunkState::DataEnd;
          break;
        }
        case ChunkState::DataEnd: {
          if (buffer.size() < 2) {
            more = false;
            break;
          }
          buffer.erase(0, 2);
          chunkState = ChunkState::Size;
          break;
        }
      }
    }
  }
  if (!headerDone) {
    result.error = "no answer";
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace devibe::companion
