#pragma once
// Talks to an LLM running on this computer (Ollama) and takes the reply letter by letter.
//
// The talking happens on a worker thread so the game never stops; the game thread calls poll()
// every frame and gets what happened: the waiting stage changed, more of the reply arrived, it is
// finished. Nothing goes to the internet: the only place it connects to is `endpoint`.

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace devibe::companion {

struct ChatMessage {
  std::string role;  // "system", "user", "assistant"
  std::string content;
};

enum class LlmStage : int { Idle = 0, Connecting, Thinking, Speaking };
const char* stageName(LlmStage s);  // "idle", "connecting", "thinking", "speaking"

struct LlmResult {
  bool ok = false;
  std::string tag;       // what the request was for ("act", "react", "chat")
  std::string reply;
  std::string remember;  // chat only
  float tone = 0.0f;     // chat only
  std::string error;
  double elapsed = 0.0;     // seconds, from the request to the end
  double firstToken = 0.0;  // seconds until the first letter
};

struct LlmEvent {
  enum class Kind { Status, Stage, Delta, Finished } kind = Kind::Status;
  bool online = false;      // Status
  std::string text;         // Status: detail, Delta: the reply so far
  LlmStage stage = LlmStage::Idle;
  LlmResult result;         // Finished
};

class LlmClient {
 public:
  LlmClient();
  ~LlmClient();
  LlmClient(const LlmClient&) = delete;
  LlmClient& operator=(const LlmClient&) = delete;

  // Set before the first request (http:// only).
  std::string endpoint = "http://127.0.0.1:11434";
  std::string model = "qwen3:8b";
  float temperature = 0.8f;
  int maxTokens = 160;
  // Seconds to wait for the first letter (the first request loads the model: 10 to 20 s).
  double firstTokenTimeoutSec = 90.0;

  // Checks that the LLM runs and has the model. The answer comes as a Status event.
  void check();
  // Asks for a line. chatSchema: the answer has tone / reply / remember (else reply only).
  // To give up a request, destroy the client (it stops within a fraction of a second).
  void request(std::vector<ChatMessage> messages, bool chatSchema, std::string tag);

  // Called by the game thread every frame.
  std::vector<LlmEvent> poll();
  bool busy() const { return pending_.load() > 0; }
  bool online() const { return online_; }
  const std::string& detail() const { return detail_; }
  LlmStage stage() const { return stage_; }

 private:
  struct Job {
    bool check = false;
    std::string body, tag;
  };
  void run();
  void runCheck();
  void runChat(const Job& job);
  void push(LlmEvent e);

  // game thread only (updated in poll)
  bool online_ = false;
  std::string detail_ = "まだ確かめていません";
  LlmStage stage_ = LlmStage::Idle;

  std::thread worker_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<Job> jobs_;
  std::deque<LlmEvent> events_;
  std::atomic<int> pending_{0};
  std::atomic<bool> stop_{false};
  std::atomic<bool> cancel_{false};
};

}  // namespace devibe::companion
