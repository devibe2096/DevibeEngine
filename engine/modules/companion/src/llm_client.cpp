#include "devibe/companion/llm_client.h"

#include <algorithm>
#include <chrono>

#include <nlohmann/json.hpp>

#include "devibe/companion/lines.h"
#include "devibe/companion/text.h"
#include "http_stream.h"

namespace devibe::companion {

using nlohmann::json;

namespace {

double secondsSince(std::chrono::steady_clock::time_point t) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}

json replySchema() {
  return {{"type", "object"}, {"properties", {{"reply", {{"type", "string"}}}}}, {"required", {"reply"}}};
}

// tone comes first: the model takes in the player's words before it writes the reply, so the reply fits the tone.
json chatSchema() {
  json props = json::object();
  props["tone"] = {{"type", "number"}};
  props["reply"] = {{"type", "string"}};
  props["remember"] = {{"type", "string"}};
  return {{"type", "object"}, {"properties", props}, {"required", {"tone", "reply", "remember"}}};
}

}  // namespace

const char* stageName(LlmStage s) {
  switch (s) {
    case LlmStage::Connecting: return "connecting";
    case LlmStage::Thinking: return "thinking";
    case LlmStage::Speaking: return "speaking";
    default: return "idle";
  }
}

LlmClient::LlmClient() { worker_ = std::thread([this] { run(); }); }

LlmClient::~LlmClient() {
  stop_ = true;
  cancel_ = true;
  wake_.notify_all();
  if (worker_.joinable()) worker_.join();
}

void LlmClient::check() {
  ++pending_;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    Job job;
    job.check = true;
    jobs_.push_back(std::move(job));
  }
  wake_.notify_all();
}

void LlmClient::request(std::vector<ChatMessage> messages, bool chat, std::string tag) {
  json msgs = json::array();
  for (const ChatMessage& m : messages) msgs.push_back({{"role", m.role}, {"content", m.content}});
  // think: the model's "thinking" output is not used (it would multiply the waiting time).
  // repeat_penalty: the model sometimes said its last line again word for word.
  // ordered_json would keep the key order, but Ollama does not care about it.
  const json payload = {{"model", model},
                        {"stream", true},
                        {"think", false},
                        {"keep_alive", "30m"},
                        {"messages", msgs},
                        {"format", chat ? chatSchema() : replySchema()},
                        {"options",
                         {{"temperature", temperature}, {"num_predict", maxTokens}, {"repeat_penalty", 1.2}, {"repeat_last_n", 160}}}};
  ++pending_;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    Job job;
    job.body = payload.dump();
    job.tag = std::move(tag);
    jobs_.push_back(std::move(job));
  }
  wake_.notify_all();
}

std::vector<LlmEvent> LlmClient::poll() {
  std::vector<LlmEvent> out;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    out.assign(std::make_move_iterator(events_.begin()), std::make_move_iterator(events_.end()));
    events_.clear();
  }
  for (const LlmEvent& e : out) {
    if (e.kind == LlmEvent::Kind::Status) {
      online_ = e.online;
      detail_ = e.text;
    } else if (e.kind == LlmEvent::Kind::Stage) {
      stage_ = e.stage;
    }
  }
  return out;
}

void LlmClient::push(LlmEvent e) {
  std::lock_guard<std::mutex> lock(mutex_);
  events_.push_back(std::move(e));
}

void LlmClient::run() {
  for (;;) {
    Job job;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      wake_.wait(lock, [this] { return stop_.load() || !jobs_.empty(); });
      if (stop_) return;
      job = std::move(jobs_.front());
      jobs_.pop_front();
    }
    if (job.check) runCheck();
    else runChat(job);
    --pending_;
  }
}

void LlmClient::runCheck() {
  LlmEvent status;
  status.kind = LlmEvent::Kind::Status;
  std::string host;
  int port = 0;
  if (!parseEndpoint(endpoint, host, port)) {
    status.text = "つなぐ先の書き方が正しくありません: " + endpoint;
    push(std::move(status));
    return;
  }
  std::string body;
  HttpOptions options;
  options.firstByteTimeoutMs = 4000;
  options.idleTimeoutMs = 4000;
  const HttpResult r = httpRequest(host, port, "GET", "/api/tags", {}, options,
                                   [&](const char* data, std::size_t size) {
                                     body.append(data, size);
                                     return true;
                                   },
                                   stop_);
  if (!r.ok || r.status != 200) {
    status.text = "LLM（Ollama）に つながりません";
    push(std::move(status));
    return;
  }
  bool found = false;
  const json parsed = json::parse(body, nullptr, false);
  if (parsed.is_object() && parsed.contains("models") && parsed["models"].is_array()) {
    for (const json& m : parsed["models"]) {
      const std::string name = m.value("name", std::string{});
      if (name == model || name == model + ":latest") found = true;
    }
  }
  status.online = found;
  status.text = found ? model : "モデル " + model + " が 入っていません";
  push(std::move(status));
}

void LlmClient::runChat(const Job& job) {
  const auto start = std::chrono::steady_clock::now();
  auto stage = [this](LlmStage s) {
    LlmEvent e;
    e.kind = LlmEvent::Kind::Stage;
    e.stage = s;
    push(std::move(e));
  };
  auto finish = [&](LlmResult result) {
    result.tag = job.tag;
    result.elapsed = secondsSince(start);
    stage(LlmStage::Idle);
    if (!result.ok) {
      LlmEvent status;
      status.kind = LlmEvent::Kind::Status;
      status.text = result.error;
      push(std::move(status));
    }
    LlmEvent e;
    e.kind = LlmEvent::Kind::Finished;
    e.result = std::move(result);
    push(std::move(e));
  };

  std::string host;
  int port = 0;
  if (!parseEndpoint(endpoint, host, port)) {
    LlmResult bad;
    bad.error = "つなぐ先の書き方が正しくありません: " + endpoint;
    finish(std::move(bad));
    return;
  }
  stage(LlmStage::Connecting);

  std::string pending;  // bytes of a line that has not ended yet
  std::string content;  // the model's answer so far (JSON text)
  std::string streamError;
  double firstToken = -1.0;
  HttpOptions options;
  options.firstByteTimeoutMs = firstTokenTimeoutSec > 0.0 ? static_cast<int>(firstTokenTimeoutSec * 1000.0) : 0;

  // Ollama sends one JSON object per line. Letters are only made from whole lines (a Japanese
  // letter is several bytes and may be cut between two pieces).
  auto onBody = [&](const char* data, std::size_t size) {
    pending.append(data, size);
    for (std::size_t eol = pending.find('\n'); eol != std::string::npos; eol = pending.find('\n')) {
      const std::string line = trim(pending.substr(0, eol));
      pending.erase(0, eol + 1);
      if (line.empty()) continue;
      const json obj = json::parse(line, nullptr, false);
      if (!obj.is_object()) continue;
      if (obj.contains("error")) {
        streamError = obj["error"].is_string() ? obj["error"].get<std::string>() : std::string("error");
        return false;
      }
      if (obj.contains("message") && obj["message"].is_object()) {
        const std::string piece = obj["message"].value("content", std::string{});
        if (!piece.empty()) {
          if (firstToken < 0.0) {
            firstToken = secondsSince(start);
            stage(LlmStage::Speaking);
          }
          content += piece;
          LlmEvent delta;
          delta.kind = LlmEvent::Kind::Delta;
          delta.text = extractPartialReply(content);
          push(std::move(delta));
        }
      }
      if (obj.value("done", false)) return false;
    }
    return true;
  };
  // The request is "sent" once the connection is there; from then on the model is thinking.
  // httpRequest has no hook for that, so the stage is switched just before: connecting to this
  // computer takes a few milliseconds, the wait that matters is the thinking.
  stage(LlmStage::Thinking);
  const HttpResult r = httpRequest(host, port, "POST", "/api/chat", job.body, options, onBody, cancel_);

  LlmResult result;
  result.firstToken = firstToken < 0.0 ? secondsSince(start) : firstToken;
  if (!streamError.empty()) {
    result.error = "LLM のエラー: " + streamError;
  } else if (!r.ok && content.empty()) {
    result.error = r.timedOut ? "LLM の返事が 来ませんでした（時間切れ）" : "LLM（Ollama）に つながりません";
  } else if (r.status != 200 && content.empty()) {
    result.error = "LLM のエラー（" + std::to_string(r.status) + "）";
  } else {
    const json parsed = json::parse(content, nullptr, false);
    if (parsed.is_object()) {
      if (parsed.contains("reply") && parsed["reply"].is_string()) result.reply = trim(parsed["reply"].get<std::string>());
      if (parsed.contains("tone") && parsed["tone"].is_number()) result.tone = parsed["tone"].get<float>();
      if (parsed.contains("remember") && parsed["remember"].is_string()) result.remember = trim(parsed["remember"].get<std::string>());
    } else {
      result.reply = trim(extractPartialReply(content));  // cut off in the middle: use what arrived
    }
    result.ok = !result.reply.empty();
    if (!result.ok) result.error = "LLM の返事が空でした";
  }
  finish(std::move(result));
}

}  // namespace devibe::companion
