#pragma once
// Starting another program without any window and reading what it prints.

#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

namespace devibe::packaging {

struct ProcessResult {
  bool started = false;
  bool timedOut = false;
  int exitCode = -1;
  std::string output;  // what it printed (both normal and error output)
};

// Waits until the program ends, the time is up, or *cancel becomes true (then it is stopped).
ProcessResult runHidden(const std::filesystem::path& program, const std::vector<std::string>& arguments,
                        const std::filesystem::path& workingDir, double timeoutSeconds,
                        const std::atomic<bool>* cancel = nullptr);

}  // namespace devibe::packaging
