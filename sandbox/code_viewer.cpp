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

#include "os_open.h"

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


const ImVec4 kColSearch{0.95f, 0.75f, 0.10f, 0.35f};
const ImVec4 kColSearchCurrent{1.0f, 0.55f, 0.10f, 0.65f};
const ImVec4 kColMarkAdd{0.35f, 0.80f, 0.35f, 1.0f};
const ImVec4 kColMarkMod{0.35f, 0.60f, 0.95f, 1.0f};
const ImVec4 kColMarkDel{0.95f, 0.40f, 0.40f, 1.0f};

std::string lowerAscii(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

std::string fileTimeText(fs::file_time_type t) {
  const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(t);
  const std::time_t tt = std::chrono::system_clock::to_time_t(sys);
  std::tm tmv{};
#if defined(_WIN32)
  localtime_s(&tmv, &tt);
#else
  localtime_r(&tt, &tmv);
#endif
  char buf[64] = {};
  std::strftime(buf, sizeof(buf), "%m/%d %H:%M:%S", &tmv);
  return buf;
}

}  // namespace

// ------------------------------------------------------------------------ data

void CodeViewer::setRoot(const fs::path& root) {
  root_ = root;
  loaded_ = false;
}

std::string CodeViewer::relative(const fs::path& p) const {
  std::error_code ec;
  return toUtf8(fs::relative(p, root_, ec));
}

std::string CodeViewer::git(const std::string& args) const {
  const std::string cmd =
      "git -C \"" + toUtf8(root_) + "\" -c core.quotepath=off -c core.safecrlf=false " + args + " 2>&1";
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
  lastPoll_ = ImGui::GetTime();
  files_.clear();
  tree_ = DirNode{};
  std::error_code ec;
  for (const char* dir : {"engine", "sandbox", "tests", "cmake", "scripts", "scenes", "docs", "schemas"}) {
    const fs::path d = root_ / dir;
    if (!fs::exists(d, ec)) continue;
    for (auto it = fs::recursive_directory_iterator(d, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if (ec) break;
      if (it->is_regular_file(ec) && isSourceFile(it->path())) files_.push_back(relative(it->path()));
    }
  }
  for (auto it = fs::directory_iterator(root_, ec); it != fs::directory_iterator(); it.increment(ec)) {
    if (ec) break;
    if (it->is_regular_file(ec) && isSourceFile(it->path())) files_.push_back(toUtf8(it->path().filename()));
  }
  std::sort(files_.begin(), files_.end());
  for (const std::string& f : files_) {
    DirNode* node = &tree_;
    std::size_t start = 0, slash = 0;
    while ((slash = f.find('/', start)) != std::string::npos) {
      node = &node->dirs[f.substr(start, slash - start)];
      start = slash + 1;
    }
    node->files.push_back(f);
  }

  // git
  const std::string version = git("--version");
  gitAvailable_ = version.rfind("git version", 0) == 0 && fs::exists(root_ / ".git", ec);
  changes_.clear();
  commits_.clear();
  if (gitAvailable_) {
    lastStatusText_ = git("status --porcelain=v1 -uall");
    for (const std::string& l : splitLines(lastStatusText_)) {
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
    if (diffArgs_.empty()) diffArgs_ = "diff HEAD";
    loadDiff(diffArgs_, diffTitle_);
  }

  // build log
  messages_.clear();
  buildLogInfo_.clear();
  const fs::path logPath = root_ / "build" / "last_build.log";
  if (fs::exists(logPath, ec)) {
    messages_ = parseBuildLog(readTextFile(logPath));
    buildLogTime_ = fs::last_write_time(logPath, ec);
    buildLogInfo_ = fileTimeText(buildLogTime_);
  }
  if (!currentFile_.empty()) reloadCurrentFile();
}

void CodeViewer::pollForChanges() {
  const double now = ImGui::GetTime();
  if (now - lastPoll_ < 2.0) return;
  lastPoll_ = now;
  std::error_code ec;
  bool changed = false;
  if (!currentFile_.empty() && fs::exists(currentFile_, ec) && fs::last_write_time(currentFile_, ec) != currentFileTime_)
    changed = true;
  const fs::path logPath = root_ / "build" / "last_build.log";
  if (fs::exists(logPath, ec) && fs::last_write_time(logPath, ec) != buildLogTime_) changed = true;
  if (gitAvailable_ && git("status --porcelain=v1 -uall") != lastStatusText_) changed = true;
  if (changed) refresh();
}

const CodeViewer::ChangedFile* CodeViewer::changeFor(const std::string& relPath) const {
  for (const ChangedFile& c : changes_)
    if (c.path == relPath) return &c;
  return nullptr;
}

void CodeViewer::loadDiff(const std::string& gitArgs, const std::string& title) {
  diffArgs_ = gitArgs;
  diffTitle_ = title;
  diff_ = annotateUnifiedDiff(git(gitArgs));
}

void CodeViewer::openFile(const fs::path& path, int line) {
  currentFile_ = path.is_absolute() ? path : root_ / path;
  reloadCurrentFile();
  targetLine_ = line;
  scrollToTarget_ = line > 0;
  requestedTab_ = 0;
}

void CodeViewer::reloadCurrentFile() {
  std::error_code ec;
  currentFileTime_ = fs::last_write_time(currentFile_, ec);
  lines_ = splitLines(readTextFile(currentFile_));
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
  // which lines changed since the last commit
  marks_.assign(lines_.size(), LineChange::None);
  if (gitAvailable_) {
    const std::string rel = relative(currentFile_);
    if (const ChangedFile* ch = changeFor(rel)) {
      if (ch->status == "??" || ch->status == "A") {
        marks_.assign(lines_.size(), LineChange::Added);
      } else {
        marks_ = lineChangesFromDiff(git("diff -U0 HEAD -- \"" + rel + "\""), lines_.size());
      }
    }
  }
  lastSearch_.clear();  // recompute matches
  updateSearch();
}

void CodeViewer::setSearch(const std::string& text) {
  std::snprintf(search_, sizeof(search_), "%s", text.c_str());
  updateSearch();
  if (!matches_.empty()) jumpToMatch(0);
}

void CodeViewer::updateSearch() {
  const std::string needle = lowerAscii(search_);
  if (needle == lastSearch_) return;
  lastSearch_ = needle;
  matches_.clear();
  currentMatch_ = -1;
  if (needle.empty()) return;
  for (std::size_t i = 0; i < lines_.size(); ++i) {
    const std::string hay = lowerAscii(lines_[i]);
    for (std::size_t pos = hay.find(needle); pos != std::string::npos; pos = hay.find(needle, pos + needle.size()))
      matches_.push_back({static_cast<int>(i), static_cast<int>(pos)});
  }
}

void CodeViewer::jumpToMatch(int index) {
  if (matches_.empty()) return;
  const int n = static_cast<int>(matches_.size());
  currentMatch_ = ((index % n) + n) % n;
  targetLine_ = matches_[static_cast<std::size_t>(currentMatch_)].line + 1;
  scrollToTarget_ = true;
}

// ------------------------------------------------------------------------ UI

void CodeViewer::draw(bool* open, bool ja, ImFont* codeFont) {
  if (!loaded_) refresh();
  if (autoRefresh_) pollForChanges();
  ImGui::SetNextWindowSize(ImVec2{1000, 640}, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2{0.5f, 0.5f});
  if (!ImGui::Begin(T(ja, "コードを見る###code", "Code###code"), open)) {
    ImGui::End();
    return;
  }
  if (ImGui::Button(T(ja, "最新にする", "Refresh"))) refresh();
  ImGui::SameLine();
  ImGui::Checkbox(T(ja, "自動で最新にする", "Auto refresh"), &autoRefresh_);
  ImGui::SameLine();
  ImGui::TextDisabled("|");
  ImGui::SameLine();
  ImGui::TextUnformatted(T(ja, "文字の大きさ", "Text size"));
  ImGui::SameLine();
  if (ImGui::SmallButton("-")) fontSize_ = std::max(10.0f, fontSize_ - 1.0f);
  ImGui::SameLine();
  ImGui::Text("%.0f", fontSize_);
  ImGui::SameLine();
  if (ImGui::SmallButton("+")) fontSize_ = std::min(32.0f, fontSize_ + 1.0f);
  ImGui::SameLine();
  ImGui::TextDisabled("  %s", toUtf8(root_).c_str());

  if (ImGui::BeginTabBar("code_tabs")) {
    auto tabFlags = [&](int i) { return requestedTab_ == i ? ImGuiTabItemFlags_SetSelected : 0; };
    char changesLabel[64];
    std::snprintf(changesLabel, sizeof(changesLabel), "%s (%zu)###changes", T(ja, "変更", "Changes"), changes_.size());
    int errors = 0, warnings = 0;
    for (const auto& m : messages_) (m.isError ? errors : warnings) += 1;
    char errorsLabel[80];
    std::snprintf(errorsLabel, sizeof(errorsLabel), "%s (%d / %d)###errors", T(ja, "ビルドエラー / 警告", "Errors / warnings"),
                  errors, warnings);
    if (ImGui::BeginTabItem(T(ja, "ファイル###files", "Files###files"), nullptr, tabFlags(0))) {
      drawFilesTab(ja, codeFont);
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem(changesLabel, nullptr, tabFlags(1))) {
      drawChangesTab(ja, codeFont);
      ImGui::EndTabItem();
    }
    if (errors > 0) ImGui::PushStyleColor(ImGuiCol_Text, kColDel);
    const bool errorsOpen = ImGui::BeginTabItem(errorsLabel, nullptr, tabFlags(2));
    if (errors > 0) ImGui::PopStyleColor();
    if (errorsOpen) {
      drawErrorsTab(ja);
      ImGui::EndTabItem();
    }
    requestedTab_ = -1;
    ImGui::EndTabBar();
  }
  ImGui::End();
}

void CodeViewer::drawFileTree(const DirNode& node, const std::string& current, bool ja) {
  for (const auto& [name, child] : node.dirs) {
    // open the folders on the way to the current file
    const bool onPath = !current.empty() && current.find(name + "/") != std::string::npos;
    if (onPath) ImGui::SetNextItemOpen(true, ImGuiCond_Once);
    if (ImGui::TreeNodeEx(name.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth)) {
      drawFileTree(child, current, ja);
      ImGui::TreePop();
    }
  }
  for (const std::string& f : node.files) {
    const ChangedFile* ch = changeFor(f);
    const std::string name = f.substr(f.find_last_of('/') == std::string::npos ? 0 : f.find_last_of('/') + 1);
    std::string label = name;
    if (ch) label += ch->status == "??" ? std::string("  ") + T(ja, "[新規]", "[new]") : std::string("  ") + T(ja, "[変更]", "[changed]");
    label += "##" + f;
    if (ch) ImGui::PushStyleColor(ImGuiCol_Text, ch->status == "??" || ch->status == "A" ? kColAdd : kColFile);
    ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                         ImGuiTreeNodeFlags_SpanAvailWidth |
                                         (f == current ? ImGuiTreeNodeFlags_Selected : 0));
    if (ImGui::IsItemClicked()) openFile(fromUtf8(f));
    if (ch) ImGui::PopStyleColor();
  }
}

void CodeViewer::drawFilesTab(bool ja, ImFont* codeFont) {
  ImGui::BeginChild("file_list", ImVec2{280, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##filter", T(ja, "ファイル名で絞り込み", "Filter by name"), filter_, sizeof(filter_));
  const std::string current = currentFile_.empty() ? std::string{} : relative(currentFile_);
  const std::string lowerFilter = lowerAscii(filter_);
  if (lowerFilter.empty()) {
    drawFileTree(tree_, current, ja);
  } else {
    for (const std::string& f : files_) {
      if (lowerAscii(f).find(lowerFilter) == std::string::npos) continue;
      if (ImGui::Selectable(f.c_str(), f == current)) openFile(fromUtf8(f));
    }
  }
  ImGui::EndChild();
  ImGui::SameLine();
  ImGui::BeginChild("file_view", ImVec2{0, 0}, ImGuiChildFlags_Borders);
  drawFileView(ja, codeFont);
  ImGui::EndChild();
}

void CodeViewer::drawFileView(bool ja, ImFont* codeFont) {
  if (currentFile_.empty()) {
    ImGui::TextWrapped("%s", T(ja,
        "左の一覧からファイルを選ぶと、ここに中身が出ます。\n"
        "［変更］はまだ記録（コミット）していない変更があるファイル、［新規］は新しく増えたファイルです。\n"
        "ファイルの中では、変わった行の左に印が出ます（緑=足した行、青=書き換えた行、赤=この下で行を消した）。",
        "Pick a file on the left."));
    return;
  }
  const std::string rel = relative(currentFile_);
  ImGui::TextUnformatted(rel.c_str());
  ImGui::SameLine();
  ImGui::TextDisabled("(%zu %s / %s %s)", lines_.size(), T(ja, "行", "lines"), T(ja, "更新", "saved"),
                      fileTimeText(currentFileTime_).c_str());

  // tool row: search, diff, open
  ImGui::SetNextItemWidth(220);
  if (focusSearch_) {
    ImGui::SetKeyboardFocusHere();
    focusSearch_ = false;
  }
  const bool enter = ImGui::InputTextWithHint("##search", T(ja, "このファイル内を検索 (Ctrl+F)", "Search (Ctrl+F)"), search_,
                                              sizeof(search_), ImGuiInputTextFlags_EnterReturnsTrue);
  updateSearch();
  if (enter) jumpToMatch(currentMatch_ + (ImGui::GetIO().KeyShift ? -1 : 1));
  ImGui::SameLine();
  if (ImGui::ArrowButton("##prev", ImGuiDir_Up)) jumpToMatch(currentMatch_ - 1);
  ImGui::SameLine();
  if (ImGui::ArrowButton("##next", ImGuiDir_Down)) jumpToMatch(currentMatch_ + 1);
  ImGui::SameLine();
  if (search_[0] != '\0') {
    if (matches_.empty()) ImGui::TextColored(kColDel, "%s", T(ja, "見つかりません", "no match"));
    else ImGui::Text("%d / %zu", currentMatch_ + 1, matches_.size());
    ImGui::SameLine();
  }
  if (const ChangedFile* ch = changeFor(rel)) {
    if (ImGui::SmallButton(T(ja, "差分を見る", "Show diff"))) {
      if (ch->status == "??") loadDiff("diff --no-index -- /dev/null \"" + rel + "\"", rel);
      else loadDiff("diff HEAD -- \"" + rel + "\"", rel);
      requestedTab_ = 1;
    }
    ImGui::SameLine();
  }
  if (ImGui::SmallButton(T(ja, "いつものアプリで開く", "Open externally"))) openWithSystem(currentFile_);
  ImGui::SameLine();
  if (ImGui::SmallButton(T(ja, "場所をコピー", "Copy path"))) ImGui::SetClipboardText(toUtf8(currentFile_).c_str());
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::GetIO().KeyCtrl &&
      ImGui::IsKeyPressed(ImGuiKey_F)) {
    focusSearch_ = true;
  }
  ImGui::Separator();

  ImGui::BeginChild("code", ImVec2{0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
  if (codeFont) ImGui::PushFont(codeFont, fontSize_);
  const float lineH = ImGui::GetTextLineHeightWithSpacing();
  if (scrollToTarget_) {
    ImGui::SetScrollY(std::max(0.0f, (targetLine_ - 1) * lineH - ImGui::GetWindowHeight() * 0.4f));
    scrollToTarget_ = false;
  }
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float charW = ImGui::CalcTextSize("0").x;
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(lines_.size()), lineH);
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      const ImVec2 rowPos = ImGui::GetCursorScreenPos();
      // change mark in the gutter
      const LineChange mark = marks_.empty() ? LineChange::None : marks_[static_cast<std::size_t>(i)];
      if (mark == LineChange::Added || mark == LineChange::Modified) {
        dl->AddRectFilled(rowPos, {rowPos.x + 4, rowPos.y + lineH},
                          ImGui::GetColorU32(mark == LineChange::Added ? kColMarkAdd : kColMarkMod));
      } else if (mark == LineChange::DeletedAfter) {
        dl->AddTriangleFilled({rowPos.x, rowPos.y + lineH - 5}, {rowPos.x + 7, rowPos.y + lineH},
                              {rowPos.x, rowPos.y + lineH + 5}, ImGui::GetColorU32(kColMarkDel));
      }
      if (i + 1 == targetLine_) {
        dl->AddRectFilled(rowPos, {rowPos.x + ImGui::GetWindowWidth() + ImGui::GetScrollMaxX() + 2000, rowPos.y + lineH},
                          ImGui::GetColorU32(kColLineHighlight));
      }
      ImGui::SetCursorScreenPos({rowPos.x + 8, rowPos.y});
      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::Text("%5d ", i + 1);
      ImGui::PopStyleColor();
      ImGui::SameLine(0.0f, 0.0f);
      const ImVec2 textPos = ImGui::GetCursorScreenPos();
      // search highlights (fixed-width font: column * char width)
      if (!matches_.empty()) {
        const float w = charW * static_cast<float>(std::strlen(search_));
        for (std::size_t m = 0; m < matches_.size(); ++m) {
          if (matches_[m].line != i) continue;
          const float x = textPos.x + ImGui::CalcTextSize(lines_[static_cast<std::size_t>(i)].c_str(),
                                                           lines_[static_cast<std::size_t>(i)].c_str() + matches_[m].column).x;
          dl->AddRectFilled({x, textPos.y}, {x + w, textPos.y + ImGui::GetTextLineHeight()},
                            ImGui::GetColorU32(static_cast<int>(m) == currentMatch_ ? kColSearchCurrent : kColSearch), 2.0f);
        }
      }
      bool inComment = lineStartsInComment_[static_cast<std::size_t>(i)];
      drawCodeLine(lines_[static_cast<std::size_t>(i)], inComment);
    }
  }
  if (codeFont) ImGui::PopFont();
  ImGui::EndChild();
}

void CodeViewer::drawChangesTab(bool ja, ImFont* codeFont) {
  if (!gitAvailable_) {
    ImGui::TextWrapped("%s", T(ja, "Git が見つからないか、このフォルダは Git で管理されていません。", "Git not available."));
    return;
  }
  ImGui::BeginChild("change_list", ImVec2{300, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
  ImGui::SeparatorText(T(ja, "まだ記録していない変更", "Not committed yet"));
  if (ImGui::Selectable(T(ja, "すべてまとめて見る", "All changes"), diffArgs_ == "diff HEAD")) loadDiff("diff HEAD", "");
  if (changes_.empty()) ImGui::TextDisabled("%s", T(ja, "（なし）", "(none)"));
  for (std::size_t i = 0; i < changes_.size(); ++i) {
    const ChangedFile& c = changes_[i];
    const char* what = c.status == "??" ? T(ja, "新規", "new")
                       : c.status.find('D') != std::string::npos ? T(ja, "削除", "deleted")
                                                                  : T(ja, "変更", "changed");
    const std::string label = std::string(what) + "  " + c.path + "##c" + std::to_string(i);
    if (ImGui::Selectable(label.c_str(), diffTitle_ == c.path)) {
      if (c.status == "??") loadDiff("diff --no-index -- /dev/null \"" + c.path + "\"", c.path);
      else loadDiff("diff HEAD -- \"" + c.path + "\"", c.path);
    }
  }
  ImGui::SeparatorText(T(ja, "記録済み（コミット）の履歴", "Commits"));
  for (std::size_t i = 0; i < commits_.size(); ++i) {
    const Commit& c = commits_[i];
    const std::string label = c.date + "  " + c.subject + "##k" + std::to_string(i);
    if (ImGui::Selectable(label.c_str(), diffTitle_ == c.hash)) loadDiff("show --stat --patch " + c.hash, c.hash);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s  %s", c.hash.c_str(), c.subject.c_str());
  }
  ImGui::EndChild();
  ImGui::SameLine();

  ImGui::BeginChild("diff_view", ImVec2{0, 0}, ImGuiChildFlags_Borders);
  int added = 0, removed = 0;
  for (const DiffLine& d : diff_) {
    added += d.kind == DiffLine::Kind::Added;
    removed += d.kind == DiffLine::Kind::Removed;
  }
  ImGui::TextColored(kColAdd, "+%d", added);
  ImGui::SameLine();
  ImGui::TextColored(kColDel, "-%d", removed);
  ImGui::SameLine();
  ImGui::TextDisabled("%s", T(ja, "緑=足した行 / 赤=消した行。行を押すと、そのファイルのその行を開きます。",
                              "Green = added, red = removed. Click a line to open the file there."));
  ImGui::Separator();
  ImGui::BeginChild("diff_lines", ImVec2{0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
  if (diff_.empty()) ImGui::TextUnformatted(T(ja, "差分はありません。", "No differences."));
  if (codeFont) ImGui::PushFont(codeFont, fontSize_);
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(diff_.size()));
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
      const DiffLine& d = diff_[static_cast<std::size_t>(i)];
      const ImVec4* color = &kColText;
      switch (d.kind) {
        case DiffLine::Kind::FileHeader:
        case DiffLine::Kind::OldFile:
        case DiffLine::Kind::NewFile: color = &kColFile; break;
        case DiffLine::Kind::Hunk: color = &kColHunk; break;
        case DiffLine::Kind::Added: color = &kColAdd; break;
        case DiffLine::Kind::Removed: color = &kColDel; break;
        default: break;
      }
      char nums[32];
      std::snprintf(nums, sizeof(nums), "%5s %5s ", d.oldLine ? std::to_string(d.oldLine).c_str() : "",
                    d.newLine && d.kind != DiffLine::Kind::Hunk ? std::to_string(d.newLine).c_str() : "");
      ImGui::PushStyleColor(ImGuiCol_Text, kColDim);
      ImGui::TextUnformatted(nums);
      ImGui::PopStyleColor();
      ImGui::SameLine(0.0f, 0.0f);
      ImGui::PushStyleColor(ImGuiCol_Text, *color);
      const std::string label = (d.text.empty() ? std::string(" ") : d.text) + "##d" + std::to_string(i);
      const bool canOpen = !d.file.empty() && (d.newLine > 0 || d.kind == DiffLine::Kind::NewFile);
      if (ImGui::Selectable(label.c_str(), false, canOpen ? 0 : ImGuiSelectableFlags_Disabled) && canOpen) {
        openFile(fromUtf8(d.file), d.newLine);
      }
      ImGui::PopStyleColor();
    }
  }
  if (codeFont) ImGui::PopFont();
  ImGui::EndChild();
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
    ImGui::TextColored(kColAdd, "%s", T(ja, "エラーも警告もありません。", "No errors or warnings."));
    return;
  }
  ImGui::TextDisabled("%s", T(ja, "行を押すと、そのファイルの該当行を開きます。", "Click a row to open the file at that line."));
  if (ImGui::BeginTable("errors", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY)) {
    ImGui::TableSetupScrollFreeze(0, 1);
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
