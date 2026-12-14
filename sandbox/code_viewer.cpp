#include "code_viewer.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstring>
#include <ctime>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <unordered_set>

#include <imgui.h>

namespace devibe::app {
namespace {

namespace fs = std::filesystem;

const ImVec4 kColText{0.86f, 0.86f, 0.86f, 1.0f};
const ImVec4 kColDim{0.45f, 0.48f, 0.52f, 1.0f};
const ImVec4 kColKeyword{0.47f, 0.67f, 0.98f, 1.0f};
const ImVec4 kColString{0.92f, 0.66f, 0.45f, 1.0f};
const ImVec4 kColComment{0.45f, 0.72f, 0.45f, 1.0f};
const ImVec4 kColPreproc{0.78f, 0.56f, 0.92f, 1.0f};
const ImVec4 kColNumber{0.72f, 0.86f, 0.60f, 1.0f};
const ImVec4 kColAdd{0.45f, 0.85f, 0.45f, 1.0f};
const ImVec4 kColDel{0.95f, 0.45f, 0.45f, 1.0f};
const ImVec4 kColHunk{0.40f, 0.80f, 0.90f, 1.0f};
const ImVec4 kColFile{0.98f, 0.85f, 0.40f, 1.0f};
const ImVec4 kColLineHighlight{0.95f, 0.80f, 0.20f, 0.22f};

const char* T(bool ja, const char* jp, const char* en) { return ja ? jp : en; }

std::string toUtf8(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return std::string(s.begin(), s.end());
}

fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

bool isSourceFile(const fs::path& p) {
  static const std::unordered_set<std::string> exts = {
      ".h", ".hpp", ".cpp", ".c", ".inl", ".cmake", ".txt", ".json", ".md", ".ps1", ".bat", ".glsl"};
  std::string ext = p.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return exts.count(ext) > 0;
}

std::string readTextFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  std::string s = ss.str();
  if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB &&
      static_cast<unsigned char>(s[2]) == 0xBF) {
    s.erase(0, 3);  // UTF-8 BOM
  }
  return s;
}

std::vector<std::string> splitLines(const std::string& text) {
  std::vector<std::string> lines;
  std::string cur;
  for (char c : text) {
    if (c == '\n') {
      lines.push_back(std::move(cur));
      cur.clear();
    } else if (c == '\t') {
      cur += "    ";
    } else if (c != '\r') {
      cur += c;
    }
  }
  if (!cur.empty()) lines.push_back(std::move(cur));
  return lines;
}

bool isKeyword(const std::string& w) {
  static const std::unordered_set<std::string> kw = {
      "alignas", "auto", "bool", "break", "case", "catch", "char", "class", "const", "constexpr",
      "continue", "default", "delete", "do", "double", "else", "enum", "explicit", "extern", "false",
      "float", "for", "friend", "if", "inline", "int", "long", "namespace", "new", "noexcept",
      "nullptr", "operator", "override", "private", "protected", "public", "return", "short",
      "signed", "sizeof", "static", "static_cast", "reinterpret_cast", "struct", "switch",
      "template", "this", "throw", "true", "try", "typename", "unsigned", "using", "virtual",
      "void", "volatile", "while", "final", "uint32_t", "uint64_t", "uint8_t", "int32_t",
      "size_t", "std", "if constexpr", "co_await", "concept", "requires", "decltype", "mutable",
      "function", "param", "switch", "foreach", "endforeach", "endif", "set", "add_library",
      "add_executable", "target_link_libraries", "uniform", "in", "out", "vec2", "vec3", "vec4", "mat4"};
  return kw.count(w) > 0;
}

void drawSpan(const char* b, const char* e, const ImVec4& color, bool& first) {
  if (b >= e) return;
  if (!first) ImGui::SameLine(0.0f, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextUnformatted(b, e);
  ImGui::PopStyleColor();
  first = false;
}

// Draws one line of code with simple colors. `inComment` carries /* */ state between lines.
void drawCodeLine(const std::string& line, bool& inComment) {
  const char* s = line.c_str();
  const char* end = s + line.size();
  const char* p = s;
  bool first = true;
  if (line.empty()) {
    ImGui::TextUnformatted("");
    return;
  }
  // preprocessor line
  const char* q = s;
  while (q < end && *q == ' ') ++q;
  if (!inComment && q < end && *q == '#') {
    const char* c = strstr(q, "//");
    drawSpan(s, c ? c : end, kColPreproc, first);
    if (c) drawSpan(c, end, kColComment, first);
    return;
  }
  const char* runStart = p;
  auto flush = [&](const char* upTo) {
    drawSpan(runStart, upTo, kColText, first);
    runStart = upTo;
  };
  while (p < end) {
    if (inComment) {
      const char* c = strstr(p, "*/");
      const char* stop = c ? c + 2 : end;
      drawSpan(p, stop, kColComment, first);
      p = runStart = stop;
      if (c) inComment = false;
      continue;
    }
    if (p + 1 < end && p[0] == '/' && p[1] == '/') {
      flush(p);
      drawSpan(p, end, kColComment, first);
      p = runStart = end;
      break;
    }
    if (p + 1 < end && p[0] == '/' && p[1] == '*') {
      flush(p);
      inComment = true;
      continue;
    }
    if (*p == '"' || *p == '\'') {
      flush(p);
      const char quote = *p;
      const char* r = p + 1;
      while (r < end && *r != quote) r += (*r == '\\' && r + 1 < end) ? 2 : 1;
      if (r < end) ++r;
      drawSpan(p, r, kColString, first);
      p = runStart = r;
      continue;
    }
    if (std::isalpha(static_cast<unsigned char>(*p)) || *p == '_') {
      const char* r = p;
      while (r < end && (std::isalnum(static_cast<unsigned char>(*r)) || *r == '_')) ++r;
      if (isKeyword(std::string(p, r))) {
        flush(p);
        drawSpan(p, r, kColKeyword, first);
        runStart = r;
      }
      p = r;
      continue;
    }
    if (std::isdigit(static_cast<unsigned char>(*p))) {
      const char* r = p;
      while (r < end && (std::isalnum(static_cast<unsigned char>(*r)) || *r == '.')) ++r;
      flush(p);
      drawSpan(p, r, kColNumber, first);
      p = runStart = r;
      continue;
    }
    ++p;
  }
  flush(end);
  if (first) ImGui::TextUnformatted("");
}

void highlightCurrentLineBackground() {
  const ImVec2 min = ImGui::GetItemRectMin();
  const ImVec2 max{min.x + ImGui::GetContentRegionAvail().x + 4000.0f, ImGui::GetItemRectMax().y};
  ImGui::GetWindowDrawList()->AddRectFilled({ImGui::GetWindowPos().x, min.y}, max,
                                            ImGui::GetColorU32(kColLineHighlight));
}

}  // namespace

void CodeViewer::setRoot(const fs::path& root) {
  root_ = root;
  loaded_ = false;
}

std::string CodeViewer::git(const std::string& args) const {
  const std::string cmd = "git -C \"" + toUtf8(root_) + "\" -c core.quotepath=off -c core.safecrlf=false " + args + " 2>&1";
#if defined(_WIN32)
  FILE* pipe = _popen(cmd.c_str(), "rb");
#else
  FILE* pipe = popen(cmd.c_str(), "r");
#endif
  if (!pipe) return {};
  std::string out;
  std::array<char, 4096> buf{};
  std::size_t n = 0;
  while ((n = fread(buf.data(), 1, buf.size(), pipe)) > 0) out.append(buf.data(), n);
#if defined(_WIN32)
  _pclose(pipe);
#else
  pclose(pipe);
#endif
  return out;
}

void CodeViewer::refresh() {
  loaded_ = true;
  // source files
  files_.clear();
  std::error_code ec;
  for (const char* dir : {"engine", "sandbox", "tests", "cmake", "scripts", "scenes"}) {
    const fs::path d = root_ / dir;
    if (!fs::exists(d, ec)) continue;
    for (auto it = fs::recursive_directory_iterator(d, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if (ec) break;
      if (it->is_regular_file(ec) && isSourceFile(it->path())) files_.push_back(toUtf8(fs::relative(it->path(), root_, ec)));
    }
  }
  for (auto it = fs::directory_iterator(root_, ec); it != fs::directory_iterator(); it.increment(ec)) {
    if (ec) break;
    if (it->is_regular_file(ec) && isSourceFile(it->path())) files_.push_back(toUtf8(it->path().filename()));
  }
  std::sort(files_.begin(), files_.end());

  // git
  const std::string version = git("--version");
  gitAvailable_ = version.rfind("git version", 0) == 0 && fs::exists(root_ / ".git", ec);
  changes_.clear();
  commits_.clear();
  if (gitAvailable_) {
    for (const std::string& l : splitLines(git("status --porcelain=v1 -uall"))) {
      if (l.size() < 4) continue;
      ChangedFile c;
      c.status = l.substr(0, 2);
      c.status.erase(std::remove(c.status.begin(), c.status.end(), ' '), c.status.end());
      c.path = l.substr(3);
      const auto arrow = c.path.find(" -> ");
      if (arrow != std::string::npos) c.path = c.path.substr(arrow + 4);
      changes_.push_back(c);
    }
    for (const std::string& l : splitLines(git("log -30 --date=format:%m/%d_%H:%M --pretty=format:%h%x1f%ad%x1f%s"))) {
      const auto a = l.find('\x1f');
      const auto b = l.find('\x1f', a + 1);
      if (a == std::string::npos || b == std::string::npos) continue;
      Commit c{l.substr(0, a), l.substr(a + 1, b - a - 1), l.substr(b + 1)};
      std::replace(c.date.begin(), c.date.end(), '_', ' ');
      commits_.push_back(c);
    }
    if (selectedChange_ == -1) loadDiff("diff HEAD", "");
  }

  // build log
  messages_.clear();
  const fs::path logPath = root_ / "build" / "last_build.log";
  if (fs::exists(logPath, ec)) {
    messages_ = parseBuildLog(readTextFile(logPath));
    const auto when = fs::last_write_time(logPath, ec);
    const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(when);
    const std::time_t t = std::chrono::system_clock::to_time_t(sys);
    char buf[64] = {};
    std::tm tmv{};
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    std::strftime(buf, sizeof(buf), "%m/%d %H:%M", &tmv);
    buildLogInfo_ = buf;
  } else {
    buildLogInfo_.clear();
  }
}

const CodeViewer::ChangedFile* CodeViewer::changeFor(const std::string& relPath) const {
  for (const ChangedFile& c : changes_)
    if (c.path == relPath) return &c;
  return nullptr;
}

void CodeViewer::loadDiff(const std::string& gitArgs, const std::string& title) {
  diffTitle_ = title;
  diffLines_ = splitLines(git(gitArgs));
}

void CodeViewer::openFile(const fs::path& path, int line) {
  fs::path p = path.is_absolute() ? path : root_ / path;
  currentFile_ = p;
  lines_ = splitLines(readTextFile(p));
  lineStartsInComment_.assign(lines_.size(), false);
  bool inComment = false;
  for (std::size_t i = 0; i < lines_.size(); ++i) {
    lineStartsInComment_[i] = inComment;
    const std::string& l = lines_[i];
    std::size_t pos = 0;
    while (true) {  // rough scan for /* */ (ignores ones inside strings)
      if (inComment) {
        pos = l.find("*/", pos);
        if (pos == std::string::npos) break;
        inComment = false;
        pos += 2;
      } else {
        const std::size_t lc = l.find("//", pos);
        const std::size_t bc = l.find("/*", pos);
        if (bc == std::string::npos || (lc != std::string::npos && lc < bc)) break;
        inComment = true;
        pos = bc + 2;
      }
    }
  }
  targetLine_ = line;
  scrollToTarget_ = line > 0;
  requestedTab_ = 0;
}

void CodeViewer::draw(bool* open, bool ja, ImFont* codeFont) {
  if (!loaded_) refresh();
  ImGui::SetNextWindowSize(ImVec2{980, 640}, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2{0.5f, 0.5f});
  if (!ImGui::Begin(T(ja, "コードを見る", "Code"), open)) {
    ImGui::End();
    return;
  }
  if (ImGui::Button(T(ja, "最新にする", "Refresh"))) refresh();
  ImGui::SameLine();
  ImGui::TextDisabled("%s", toUtf8(root_).c_str());

  if (ImGui::BeginTabBar("code_tabs")) {
    auto tabFlags = [&](int i) {
      const ImGuiTabItemFlags f = requestedTab_ == i ? ImGuiTabItemFlags_SetSelected : 0;
      return f;
    };
    char changesLabel[64];
    std::snprintf(changesLabel, sizeof(changesLabel), "%s (%zu)###changes", T(ja, "変更", "Changes"), changes_.size());
    int errors = 0;
    for (const auto& m : messages_) errors += m.isError ? 1 : 0;
    char errorsLabel[64];
    std::snprintf(errorsLabel, sizeof(errorsLabel), "%s (%d)###errors", T(ja, "ビルドエラー", "Build errors"), errors);

    if (ImGui::BeginTabItem(T(ja, "ファイル###files", "Files###files"), nullptr, tabFlags(0))) {
      drawFilesTab(ja, codeFont);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(changesLabel, nullptr, tabFlags(1))) {
      drawChangesTab(ja, codeFont);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(errorsLabel, nullptr, tabFlags(2))) {
      drawErrorsTab(ja);
      ImGui::EndTabItem();
    }
    requestedTab_ = -1;
    ImGui::EndTabBar();
  }
  ImGui::End();
}

void CodeViewer::drawFilesTab(bool ja, ImFont* codeFont) {
  // left: file list
  ImGui::BeginChild("file_list", ImVec2{290, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##filter", T(ja, "ファイル名で絞り込み", "Filter"), filter_, sizeof(filter_));
  std::string lowerFilter = filter_;
  std::transform(lowerFilter.begin(), lowerFilter.end(), lowerFilter.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  const std::string current = currentFile_.empty() ? std::string{} : toUtf8(fs::relative(currentFile_, root_));
  for (const std::string& f : files_) {
    std::string lower = f;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!lowerFilter.empty() && lower.find(lowerFilter) == std::string::npos) continue;
    const ChangedFile* ch = changeFor(f);
    if (ch) ImGui::PushStyleColor(ImGuiCol_Text, ch->status == "??" || ch->status == "A" ? kColAdd : kColFile);
    std::string label = ch ? f + "  [" + (ch->status == "??" ? std::string(T(ja, "新規", "new")) : std::string(T(ja, "変更", "changed"))) + "]" : f;
    if (ImGui::Selectable(label.c_str(), f == current)) openFile(fromUtf8(f));
    if (ch) ImGui::PopStyleColor();
  }
  ImGui::EndChild();
  ImGui::SameLine();

  // right: file content
  ImGui::BeginChild("file_view", ImVec2{0, 0}, ImGuiChildFlags_Borders);
  if (currentFile_.empty()) {
    ImGui::TextWrapped("%s", T(ja, "左のリストからファイルを選ぶと、ここに中身が出ます。名前の横に［変更］とあるのは、まだ記録（コミット）していない変更があるファイルです。",
                               "Pick a file on the left."));
    ImGui::EndChild();
    return;
  }
  const std::string rel = toUtf8(fs::relative(currentFile_, root_));
  ImGui::TextUnformatted(rel.c_str());
  ImGui::SameLine();
  ImGui::TextDisabled("(%zu %s)", lines_.size(), T(ja, "行", "lines"));
  if (const ChangedFile* ch = changeFor(rel)) {
    ImGui::SameLine();
    if (ImGui::SmallButton(T(ja, "このファイルの差分を見る", "Show diff"))) {
      if (ch->status == "??") {
        loadDiff("diff --no-index -- /dev/null \"" + rel + "\"", rel);
      } else {
        loadDiff("diff HEAD -- \"" + rel + "\"", rel);
      }
      requestedTab_ = 1;
    }
  }
  ImGui::SameLine();
  if (ImGui::SmallButton(T(ja, "場所をコピー", "Copy path"))) ImGui::SetClipboardText(toUtf8(currentFile_).c_str());
  ImGui::Separator();

  ImGui::BeginChild("code", ImVec2{0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
  if (codeFont) ImGui::PushFont(codeFont, 0.0f);
  const float lineH = ImGui::GetTextLineHeightWithSpacing();
  if (scrollToTarget_) {
    ImGui::SetScrollY(std::max(0.0f, (targetLine_ - 1) * lineH - ImGui::GetWindowHeight() * 0.4f));
    scrollToTarget_ = false;
  }
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(lines_.size()), lineH);
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::Text("%5d ", i + 1);
      ImGui::PopStyleColor();
      if (i + 1 == targetLine_) highlightCurrentLineBackground();
      ImGui::SameLine(0.0f, 0.0f);
      bool inComment = lineStartsInComment_[static_cast<std::size_t>(i)];
      drawCodeLine(lines_[static_cast<std::size_t>(i)], inComment);
    }
  }
  if (codeFont) ImGui::PopFont();
  ImGui::EndChild();
  ImGui::EndChild();
}

void CodeViewer::drawChangesTab(bool ja, ImFont* codeFont) {
  if (!gitAvailable_) {
    ImGui::TextWrapped("%s", T(ja, "Git が見つからないか、このフォルダは Git で管理されていません。", "Git not available."));
    return;
  }
  ImGui::BeginChild("change_list", ImVec2{300, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
  ImGui::SeparatorText(T(ja, "まだ記録していない変更", "Not committed yet"));
  if (ImGui::Selectable(T(ja, "すべてまとめて見る", "All changes"), selectedChange_ == -1 && diffTitle_.empty())) {
    selectedChange_ = -1;
    loadDiff("diff HEAD", "");
  }
  if (changes_.empty()) ImGui::TextDisabled("%s", T(ja, "（なし）", "(none)"));
  for (int i = 0; i < static_cast<int>(changes_.size()); ++i) {
    const ChangedFile& c = changes_[static_cast<std::size_t>(i)];
    const char* what = c.status == "??" ? T(ja, "新規", "new") : c.status.find('D') != std::string::npos ? T(ja, "削除", "deleted") : T(ja, "変更", "changed");
    std::string label = std::string(what) + "  " + c.path + "##c" + std::to_string(i);
    if (ImGui::Selectable(label.c_str(), diffTitle_ == c.path)) {
      selectedChange_ = i;
      if (c.status == "??") loadDiff("diff --no-index -- /dev/null \"" + c.path + "\"", c.path);
      else loadDiff("diff HEAD -- \"" + c.path + "\"", c.path);
    }
  }
  ImGui::SeparatorText(T(ja, "記録済み（コミット）の履歴", "Commits"));
  for (int i = 0; i < static_cast<int>(commits_.size()); ++i) {
    const Commit& c = commits_[static_cast<std::size_t>(i)];
    std::string label = c.date + "  " + c.subject + "##k" + std::to_string(i);
    if (ImGui::Selectable(label.c_str(), diffTitle_ == c.hash)) {
      selectedChange_ = -2;
      loadDiff("show --stat --patch " + c.hash, c.hash);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s  %s", c.hash.c_str(), c.subject.c_str());
  }
  ImGui::EndChild();
  ImGui::SameLine();

  ImGui::BeginChild("diff_view", ImVec2{0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
  ImGui::TextDisabled("%s", T(ja, "緑 = 足された行 / 赤 = 消された行。ファイル名（黄色）を押すとそのファイルを開きます。",
                              "Green = added, red = removed. Click a yellow file name to open it."));
  if (diffLines_.empty()) ImGui::TextUnformatted(T(ja, "差分はありません。", "No differences."));
  if (codeFont) ImGui::PushFont(codeFont, 0.0f);
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(diffLines_.size()));
  int newLine = 0;  // not tracked across clipping; jump uses hunk headers
  (void)newLine;
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      const std::string& l = diffLines_[static_cast<std::size_t>(i)];
      if (l.rfind("+++ ", 0) == 0 || l.rfind("--- ", 0) == 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, kColFile);
        std::string path = l.substr(4);
        if (path.rfind("a/", 0) == 0 || path.rfind("b/", 0) == 0) path = path.substr(2);
        const bool openable = l[0] == '+' && path != "/dev/null";
        if (openable) {
          if (ImGui::Selectable((l + "##d" + std::to_string(i)).c_str())) openFile(fromUtf8(path));
        } else {
          ImGui::TextUnformatted(l.c_str());
        }
        ImGui::PopStyleColor();
        continue;
      }
      const ImVec4* color = &kColText;
      if (l.rfind("diff ", 0) == 0 || l.rfind("commit ", 0) == 0) color = &kColFile;
      else if (!l.empty() && l[0] == '+') color = &kColAdd;
      else if (!l.empty() && l[0] == '-') color = &kColDel;
      else if (l.rfind("@@", 0) == 0) color = &kColHunk;
      ImGui::PushStyleColor(ImGuiCol_Text, *color);
      ImGui::TextUnformatted(l.empty() ? " " : l.c_str());
      ImGui::PopStyleColor();
    }
  }
  if (codeFont) ImGui::PopFont();
  ImGui::EndChild();
}

void CodeViewer::drawErrorsTab(bool ja) {
  if (buildLogInfo_.empty()) {
    ImGui::TextWrapped("%s", T(ja, "まだビルドの記録がありません。run.bat か test.bat でビルドすると、ここにエラーと警告が出ます。",
                               "No build log yet. Build with run.bat or test.bat."));
    return;
  }
  ImGui::Text("%s %s", T(ja, "最後のビルド:", "Last build:"), buildLogInfo_.c_str());
  if (messages_.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, kColAdd);
    ImGui::TextUnformatted(T(ja, "エラーも警告もありません。", "No errors or warnings."));
    ImGui::PopStyleColor();
    return;
  }
  ImGui::TextDisabled("%s", T(ja, "行を押すと、そのファイルの該当行を開きます。", "Click a row to open the file at that line."));
  if (ImGui::BeginTable("errors", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY)) {
    ImGui::TableSetupColumn(T(ja, "種類", "Kind"), ImGuiTableColumnFlags_WidthFixed, 70);
    ImGui::TableSetupColumn(T(ja, "場所", "Where"), ImGuiTableColumnFlags_WidthFixed, 260);
    ImGui::TableSetupColumn(T(ja, "内容", "Message"));
    ImGui::TableHeadersRow();
    for (std::size_t i = 0; i < messages_.size(); ++i) {
      const BuildMessage& m = messages_[i];
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::PushStyleColor(ImGuiCol_Text, m.isError ? kColDel : kColFile);
      const std::string kind = std::string(m.isError ? T(ja, "エラー", "error") : T(ja, "警告", "warning")) + "##e" + std::to_string(i);
      const bool clicked = ImGui::Selectable(kind.c_str(), false, ImGuiSelectableFlags_SpanAllColumns);
      ImGui::PopStyleColor();
      ImGui::TableNextColumn();
      const fs::path p = fromUtf8(m.file);
      ImGui::Text("%s:%d", toUtf8(p.filename()).c_str(), m.line);
      ImGui::TableNextColumn();
      ImGui::TextWrapped("%s %s", m.code.c_str(), m.text.c_str());
      if (clicked) openFile(p, m.line);
    }
    ImGui::EndTable();
  }
}

}  // namespace devibe::app
