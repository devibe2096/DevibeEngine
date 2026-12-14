#include "devibe/core/build_log.h"

#include <regex>
#include <set>
#include <sstream>
#include <tuple>

namespace devibe {

std::vector<BuildMessage> parseBuildLog(const std::string& log) {
  static const std::regex msvc(
      R"(^\s*(.+?)\((\d+)(?:,(\d+))?\)\s*:\s*(?:fatal\s+)?(error|warning)\s+([A-Za-z]+\d+)\s*:\s*(.*?)\s*(?:\[[^\]]*\])?\s*$)");
  static const std::regex gcc(R"(^\s*(.+?):(\d+):(\d+):\s*(?:fatal\s+)?(error|warning):\s*(.*?)\s*$)");

  std::vector<BuildMessage> out;
  std::set<std::tuple<std::string, int, int, std::string>> seen;
  std::istringstream in(log);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::smatch m;
    BuildMessage msg;
    if (std::regex_match(line, m, msvc)) {
      msg.file = m[1];
      msg.line = std::stoi(m[2]);
      msg.column = m[3].matched ? std::stoi(m[3]) : 0;
      msg.isError = m[4] == "error";
      msg.code = m[5];
      msg.text = m[6];
    } else if (std::regex_match(line, m, gcc)) {
      msg.file = m[1];
      msg.line = std::stoi(m[2]);
      msg.column = std::stoi(m[3]);
      msg.isError = m[4] == "error";
      msg.text = m[5];
    } else {
      continue;
    }
    if (seen.insert({msg.file, msg.line, msg.column, msg.text}).second) out.push_back(std::move(msg));
  }
  return out;
}

}  // namespace devibe
