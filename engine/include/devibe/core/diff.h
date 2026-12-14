#pragma once
// Reading "git diff" output (unified diff) so tools can show line numbers and change marks.

#include <cstdint>
#include <string>
#include <vector>

namespace devibe {

struct DiffLine {
  enum class Kind : std::uint8_t { Info, FileHeader, OldFile, NewFile, Hunk, Added, Removed, Context };
  Kind kind = Kind::Info;
  std::string text;  // the raw line
  std::string file;  // path of the file this line belongs to (new name, as written by git, "a/" "b/" removed)
  int oldLine = 0;   // line number in the old file (0 = none)
  int newLine = 0;   // line number in the new file (0 = none)
};

std::vector<DiffLine> annotateUnifiedDiff(const std::string& diffText);

enum class LineChange : std::uint8_t {
  None,
  Added,        // new line
  Modified,     // line replaced something
  DeletedAfter  // one or more lines were removed right after this line
};

// From the diff of ONE file (any context size), the change mark of each line of the new file.
std::vector<LineChange> lineChangesFromDiff(const std::string& diffText, std::size_t lineCount);

}  // namespace devibe
