#pragma once
// A very small HTTP/1.1 client for one request to a server on this computer (no TLS, no
// redirects): it is all the companion module needs to talk to Ollama, and it hands the body over
// in pieces while it arrives. Used from a worker thread (it blocks).

#include <atomic>
#include <functional>
#include <string>

namespace devibe::companion {

struct HttpResult {
  bool ok = false;   // the whole exchange worked (status may still be an error like 404)
  int status = 0;
  std::string error;  // why it did not work (English, for logs)
  bool timedOut = false;
};

struct HttpOptions {
  int connectTimeoutMs = 4000;
  // How long to wait for the first byte of the body / between two pieces. 0 = for ever.
  int firstByteTimeoutMs = 90000;
  int idleTimeoutMs = 30000;
};

// method: "GET" or "POST". onBody gets the decoded body in pieces and returns false to stop.
// cancel: set from another thread to give up (checked several times a second).
HttpResult httpRequest(const std::string& host, int port, const std::string& method, const std::string& path,
                       const std::string& body, const HttpOptions& options,
                       const std::function<bool(const char*, std::size_t)>& onBody, const std::atomic<bool>& cancel);

// "http://127.0.0.1:11434" -> host and port. False when it is not a plain http address.
bool parseEndpoint(const std::string& endpoint, std::string& host, int& port);

}  // namespace devibe::companion
