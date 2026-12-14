#include "devibe/core/diff.h"

#include <cstdlib>
#include <sstream>

namespace devibe {
namespace {

// "@@ -12,3 +14,5 @@ ..." -> old start/count, new start/count. Counts default to 1.
bool parseHunkHeader(const std::string& line, int& oldStart, int& oldCount, int& newStart, int& newCount) {
  if (line.rfind("@@ -", 0) != 0) return false;
  const char* p = line.c_str() + 4;
  char* end = nullptr;
  oldStart = static_cast<int>(std::strtol(p, &end, 10));
  oldCount = 1;
  if (*end == ',') oldCount = static_cast<int>(std::strtol(end + 1, &end, 10));
  if (end[0] != ' ' || end[1] != '+') return false;
  newStart = static_cast<int>(std::strtol(end + 2, &end, 10));
  newCount = 1;
  if (*end == ',') newCount = static_cast<int>(std::strtol(end + 1, &end, 10));
  return true;
}

std::string stripPrefix(std::string path) {
  if (path.rfind("a/", 0) == 0 || path.rfind("b/", 0) == 0) path = path.substr(2);
  const auto tab = path.find('\t');
  if (tab != std::string::npos) path.resize(tab);
  return path;
}

std::vector<std::string> splitLines(const std::string& text) {
  std::vector<std::string> out;
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    out.push_back(line);
  }
  return out;
}

}  // namespace

std::vector<DiffLine> annotateUnifiedDiff(const std::string& diffText) {
  std::vector<DiffLine> out;
  std::string file;
  int oldNo = 0, newNo = 0;
  bool inHunk = false;
  for (const std::string& raw : splitLines(diffText)) {
    DiffLine d;
    d.text = raw;
    if (raw.rfind("diff ", 0) == 0 || raw.rfind("commit ", 0) == 0) {
      d.kind = DiffLine::Kind::FileHeader;
      inHunk = false;
    } else if (!inHunk && raw.rfind("--- ", 0) == 0) {
      d.kind = DiffLine::Kind::OldFile;
    } else if (!inHunk && raw.rfind("+++ ", 0) == 0) {
      d.kind = DiffLine::Kind::NewFile;
      const std::string p = stripPrefix(raw.substr(4));
      if (p != "/dev/null") file = p;
    } else if (raw.rfind("@@", 0) == 0) {
      int os = 0, oc = 0, ns = 0, nc = 0;
      d.kind = DiffLine::Kind::Hunk;
      if (parseHunkHeader(raw, os, oc, ns, nc)) {
        oldNo = os;
        newNo = ns;
        inHunk = true;
        d.newLine = ns;
      }
    } else if (inHunk && !raw.empty() && raw[0] == '+') {
      d.kind = DiffLine::Kind::Added;
      d.newLine = newNo++;
    } else if (inHunk && !raw.empty() && raw[0] == '-') {
      d.kind = DiffLine::Kind::Removed;
      d.oldLine = oldNo++;
    } else if (inHunk && (raw.empty() || raw[0] == ' ')) {
      d.kind = DiffLine::Kind::Context;
      d.oldLine = oldNo++;
      d.newLine = newNo++;
    } else {
      d.kind = DiffLine::Kind::Info;  // "\ No newline at end of file", stat lines, etc.
      if (raw.rfind("\\", 0) != 0) inHunk = false;
    }
    d.file = file;
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<LineChange> lineChangesFromDiff(const std::string& diffText, std::size_t lineCount) {
  std::vector<LineChange> marks(lineCount, LineChange::None);
  auto mark = [&](int line, LineChange c) {
    if (line >= 1 && static_cast<std::size_t>(line) <= lineCount) {
      LineChange& m = marks[static_cast<std::size_t>(line - 1)];
      if (m == LineChange::None || c != LineChange::DeletedAfter) m = c;
    }
  };
  // Walk hunks: a run of '-' lines followed by '+' lines = modified; '+' alone = added;
  // '-' alone = deleted (marked on the line before).
  const auto lines = annotateUnifiedDiff(diffText);
  int pendingRemoved = 0;
  int lastNewLine = 0;
  for (const DiffLine& d : lines) {
    switch (d.kind) {
      case DiffLine::Kind::Hunk:
        if (pendingRemoved > 0) mark(lastNewLine == 0 ? 1 : lastNewLine, LineChange::DeletedAfter);
        pendingRemoved = 0;
        // "+N,0" means "nothing new, the removal sits right after line N"; otherwise N is the
        // first new line and the line before it is N-1.
        {
          const auto plus = d.text.find('+');
          const auto end = d.text.find(' ', plus == std::string::npos ? 0 : plus);
          const std::string range = plus == std::string::npos ? std::string() : d.text.substr(plus, end - plus);
          const bool empty = range.size() > 2 && range.compare(range.size() - 2, 2, ",0") == 0;
          lastNewLine = empty ? d.newLine : d.newLine - 1;
        }
        break;
      case DiffLine::Kind::Removed:
        ++pendingRemoved;
        break;
      case DiffLine::Kind::Added:
        mark(d.newLine, pendingRemoved > 0 ? LineChange::Modified : LineChange::Added);
        if (pendingRemoved > 0) --pendingRemoved;
        lastNewLine = d.newLine;
        break;
      case DiffLine::Kind::Context:
        if (pendingRemoved > 0) mark(lastNewLine, LineChange::DeletedAfter);
        pendingRemoved = 0;
        lastNewLine = d.newLine;
        break;
      default:
        if (pendingRemoved > 0) mark(lastNewLine, LineChange::DeletedAfter);
        pendingRemoved = 0;
        break;
    }
  }
  if (pendingRemoved > 0) mark(lastNewLine == 0 ? 1 : lastNewLine, LineChange::DeletedAfter);
  return marks;
}

}  // namespace devibe
