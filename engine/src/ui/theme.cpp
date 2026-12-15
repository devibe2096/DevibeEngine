// The editor theme: colors and widget shapes after Unreal Engine 5's default dark theme.

#include "devibe/ui/theme.h"

#include <cstdarg>

namespace devibe::ui {
namespace {

constexpr ImVec4 hex(unsigned rgb, float a = 1.0f) {
  return ImVec4{static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                static_cast<float>(rgb & 0xFF) / 255.0f, a};
}

Palette makePalette() {
  Palette p;
  p.background = hex(0x151515);
  p.recessed = hex(0x1A1A1A);
  p.panel = hex(0x242424);
  p.header = hex(0x2F2F2F);
  p.input = hex(0x0F0F0F);
  p.inputOutline = hex(0x383838);
  p.dropdown = hex(0x383838);
  p.dropdownOutline = hex(0x4C4C4C);
  p.hover = hex(0x575757);
  p.hover2 = hex(0x808080);
  p.foreground = hex(0xC0C0C0);
  p.foregroundHover = hex(0xFFFFFF);
  p.foregroundHeader = hex(0xC8C8C8);
  p.foregroundDim = hex(0x767676);
  p.primary = hex(0x0070E0);
  p.primaryHover = hex(0x0E86FF);
  p.primaryPress = hex(0x0050A0);
  p.select = hex(0x0070E0);
  p.selectInactive = hex(0x40576F);
  p.selectParent = hex(0x2C323A);
  p.accentBlue = hex(0x26BBFF);
  p.accentPurple = hex(0xA139BF);
  p.accentPink = hex(0xFF729C);
  p.accentRed = hex(0xFF4040);
  p.accentOrange = hex(0xFE9B07);
  p.accentYellow = hex(0xFFDC1A);
  p.accentGreen = hex(0x8BC24A);
  p.accentBrown = hex(0x804D39);
  p.accentGray = hex(0x808080);
  p.accentWhite = hex(0xFFFFFF);
  p.accentFolder = hex(0xB68F55);
  p.warning = hex(0xFFB800);
  p.error = hex(0xEF3535);
  p.success = hex(0x1FE44B);
  return p;
}

ImFont* g_boldFont = nullptr;

}  // namespace

const Palette& palette() {
  static const Palette p = makePalette();
  return p;
}

ImVec4 withAlpha(ImVec4 color, float alpha) {
  color.w = alpha;
  return color;
}

ImU32 toU32(const ImVec4& color, float alphaScale) {
  return ImGui::ColorConvertFloat4ToU32(ImVec4{color.x, color.y, color.z, color.w * alphaScale});
}

void setBoldFont(ImFont* font) { g_boldFont = font; }
ImFont* boldFont() { return g_boldFont; }

void applyUnrealTheme() {
  const Palette& p = palette();
  ImGuiStyle& s = ImGui::GetStyle();
  ImGui::StyleColorsDark(&s);

  // shape: square panels, softly rounded fields and buttons, thin scroll bars
  s.WindowPadding = ImVec2{8.0f, 8.0f};
  s.FramePadding = ImVec2{8.0f, 4.0f};
  s.CellPadding = ImVec2{6.0f, 3.0f};
  s.ItemSpacing = ImVec2{8.0f, 5.0f};
  s.ItemInnerSpacing = ImVec2{6.0f, 4.0f};
  s.IndentSpacing = 18.0f;
  s.ScrollbarSize = 12.0f;
  s.GrabMinSize = 10.0f;
  s.WindowRounding = 4.0f;
  s.ChildRounding = 4.0f;
  s.FrameRounding = 4.0f;
  s.PopupRounding = 4.0f;
  s.ScrollbarRounding = 6.0f;
  s.GrabRounding = 3.0f;
  s.TabRounding = 4.0f;
  s.MenuItemRounding = 3.0f;
  s.SelectableRounding = 2.0f;
  s.WindowBorderSize = 1.0f;
  s.ChildBorderSize = 1.0f;
  s.PopupBorderSize = 1.0f;
  s.FrameBorderSize = 1.0f;  // the outline of text and number fields
  s.TabBorderSize = 0.0f;
  s.TabBarBorderSize = 1.0f;
  s.TabBarOverlineSize = 2.0f;
  s.DockingSeparatorSize = 2.0f;
  s.SeparatorTextBorderSize = 1.0f;
  s.WindowMenuButtonPosition = ImGuiDir_None;  // no little triangle on docked tab bars
  s.WindowTitleAlign = ImVec2{0.0f, 0.5f};
  s.ColorButtonPosition = ImGuiDir_Right;
  s.DisabledAlpha = 0.45f;

  ImVec4* c = s.Colors;
  c[ImGuiCol_Text] = p.foreground;
  c[ImGuiCol_TextDisabled] = p.foregroundDim;
  c[ImGuiCol_WindowBg] = p.panel;
  c[ImGuiCol_ChildBg] = ImVec4{0, 0, 0, 0};
  c[ImGuiCol_PopupBg] = p.recessed;
  c[ImGuiCol_Border] = p.inputOutline;
  c[ImGuiCol_BorderShadow] = ImVec4{0, 0, 0, 0};
  c[ImGuiCol_FrameBg] = p.input;
  c[ImGuiCol_FrameBgHovered] = p.recessed;
  c[ImGuiCol_FrameBgActive] = p.recessed;
  c[ImGuiCol_TitleBg] = p.background;
  c[ImGuiCol_TitleBgActive] = p.background;
  c[ImGuiCol_TitleBgCollapsed] = p.background;
  c[ImGuiCol_MenuBarBg] = p.background;
  c[ImGuiCol_ScrollbarBg] = withAlpha(p.recessed, 0.0f);
  c[ImGuiCol_ScrollbarGrab] = p.hover;
  c[ImGuiCol_ScrollbarGrabHovered] = p.hover2;
  c[ImGuiCol_ScrollbarGrabActive] = p.hover2;
  c[ImGuiCol_CheckMark] = p.foregroundHover;
  c[ImGuiCol_CheckboxSelectedBg] = p.primary;
  c[ImGuiCol_SliderGrab] = p.hover2;
  c[ImGuiCol_SliderGrabActive] = p.primaryHover;
  c[ImGuiCol_Button] = p.dropdown;
  c[ImGuiCol_ButtonHovered] = p.hover;
  c[ImGuiCol_ButtonActive] = p.header;
  // Header* colors: the selected row of lists and trees, menu items (category bars use collapsingHeader())
  c[ImGuiCol_Header] = p.select;
  c[ImGuiCol_HeaderHovered] = withAlpha(p.hover, 0.55f);
  c[ImGuiCol_HeaderActive] = p.primaryPress;
  c[ImGuiCol_Separator] = p.background;
  c[ImGuiCol_SeparatorHovered] = p.primary;
  c[ImGuiCol_SeparatorActive] = p.primaryHover;
  c[ImGuiCol_ResizeGrip] = withAlpha(p.hover, 0.0f);
  c[ImGuiCol_ResizeGripHovered] = p.primary;
  c[ImGuiCol_ResizeGripActive] = p.primaryHover;
  c[ImGuiCol_InputTextCursor] = p.foregroundHover;
  c[ImGuiCol_TabHovered] = p.header;
  c[ImGuiCol_Tab] = p.background;
  c[ImGuiCol_TabSelected] = p.panel;
  c[ImGuiCol_TabSelectedOverline] = p.primary;
  c[ImGuiCol_TabDimmed] = p.background;
  c[ImGuiCol_TabDimmedSelected] = p.panel;
  c[ImGuiCol_TabDimmedSelectedOverline] = withAlpha(p.primary, 0.0f);
  c[ImGuiCol_DockingPreview] = withAlpha(p.primary, 0.55f);
  c[ImGuiCol_DockingEmptyBg] = p.background;
  c[ImGuiCol_PlotLines] = p.accentBlue;
  c[ImGuiCol_PlotLinesHovered] = p.accentWhite;
  c[ImGuiCol_PlotHistogram] = p.primary;
  c[ImGuiCol_PlotHistogramHovered] = p.primaryHover;
  c[ImGuiCol_TableHeaderBg] = p.header;
  c[ImGuiCol_TableBorderStrong] = p.background;
  c[ImGuiCol_TableBorderLight] = p.header;
  c[ImGuiCol_TableRowBg] = ImVec4{0, 0, 0, 0};
  c[ImGuiCol_TableRowBgAlt] = ImVec4{1.0f, 1.0f, 1.0f, 0.025f};
  c[ImGuiCol_TextLink] = p.accentBlue;
  c[ImGuiCol_TextSelectedBg] = withAlpha(p.primary, 0.60f);
  c[ImGuiCol_TreeLines] = p.dropdownOutline;
  c[ImGuiCol_DragDropTarget] = p.accentYellow;
  c[ImGuiCol_DragDropTargetBg] = withAlpha(p.accentYellow, 0.12f);
  c[ImGuiCol_UnsavedMarker] = p.foregroundHover;
  c[ImGuiCol_NavCursor] = p.primaryHover;
  c[ImGuiCol_NavWindowingHighlight] = p.foregroundHover;
  c[ImGuiCol_NavWindowingDimBg] = ImVec4{0, 0, 0, 0.45f};
  c[ImGuiCol_ModalWindowDimBg] = ImVec4{0, 0, 0, 0.55f};
}

bool primaryButton(const char* label, ImVec2 size) {
  const Palette& p = palette();
  ImGui::PushStyleColor(ImGuiCol_Button, p.primary);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, p.primaryHover);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, p.primaryPress);
  ImGui::PushStyleColor(ImGuiCol_Text, p.foregroundHover);
  const bool pressed = ImGui::Button(label, size);
  ImGui::PopStyleColor(4);
  return pressed;
}

bool accentButton(const char* label, const ImVec4& accent, ImVec2 size) {
  ImGui::PushStyleColor(ImGuiCol_Text, accent);
  const bool pressed = ImGui::Button(label, size);
  ImGui::PopStyleColor();
  return pressed;
}

bool toggleButton(const char* label, bool active, ImVec2 size) {
  if (!active) return ImGui::Button(label, size);
  return primaryButton(label, size);
}

bool collapsingHeader(const char* label, ImGuiTreeNodeFlags flags) {
  const Palette& p = palette();
  ImGui::PushStyleColor(ImGuiCol_Header, p.header);
  ImGui::PushStyleColor(ImGuiCol_HeaderHovered, p.dropdown);
  ImGui::PushStyleColor(ImGuiCol_HeaderActive, p.dropdown);
  ImGui::PushStyleColor(ImGuiCol_Text, p.foregroundHeader);
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{0, 0, 0, 0});
  if (g_boldFont) ImGui::PushFont(g_boldFont, 0.0f);
  const bool open = ImGui::CollapsingHeader(label, flags);
  if (g_boldFont) ImGui::PopFont();
  ImGui::PopStyleColor(5);
  return open;
}

void sectionLabel(const char* text) {
  ImGui::Spacing();
  ImGui::PushStyleColor(ImGuiCol_Text, palette().foregroundDim);
  ImGui::SeparatorText(text);
  ImGui::PopStyleColor();
}

void colorChip(const ImVec4& color, float size) {
  const float line = ImGui::GetTextLineHeight();
  if (size <= 0.0f) size = line * 0.55f;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float top = at.y + (ImGui::GetFrameHeight() - size) * 0.5f;
  ImGui::GetWindowDrawList()->AddRectFilled(ImVec2{at.x, top}, ImVec2{at.x + size, top + size}, toU32(color), 2.0f);
  ImGui::Dummy(ImVec2{size, ImGui::GetFrameHeight()});
  ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
}

void textDim(const char* fmt, ...) {
  va_list args;
  va_start(args, fmt);
  ImGui::TextDisabledV(fmt, args);
  va_end(args);
}

void toolbarSeparator() {
  ImGui::SameLine(0.0f, 6.0f);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float h = ImGui::GetFrameHeight();
  ImGui::GetWindowDrawList()->AddLine(ImVec2{at.x, at.y + 3.0f}, ImVec2{at.x, at.y + h - 3.0f}, toU32(palette().dropdownOutline));
  ImGui::Dummy(ImVec2{1.0f, h});
  ImGui::SameLine(0.0f, 6.0f);
}

ImVec4 assetColor(AssetColor kind) {
  switch (kind) {
    case AssetColor::Scene: return hex(0xFF9C00);     // level: orange
    case AssetColor::Material: return hex(0x40C040);  // material: green
    case AssetColor::Texture: return hex(0xC04040);   // texture: red
    case AssetColor::Mesh: return hex(0x00E0E0);      // static mesh: cyan
    case AssetColor::Audio: return hex(0x6155D4);     // sound: violet
    case AssetColor::Ui: return hex(0x2C59B4);        // widget: dark blue
    case AssetColor::Script: return hex(0x3F7EFF);    // blueprint: blue
    case AssetColor::Font: return hex(0x808040);
    case AssetColor::Data: return hex(0x3E8C23);
    case AssetColor::Particle: return hex(0x01CAFC);  // Niagara system: light blue
    case AssetColor::Sequence: return hex(0xC85050);  // level sequence: red
    case AssetColor::Other: break;
  }
  return palette().accentGray;
}

}  // namespace devibe::ui
