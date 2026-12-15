#pragma once
// The editor's look: one place for every color and for the shape of the widgets, after Unreal
// Engine 5's default dark editor theme. Panels take their colors from palette() and use the small
// widgets below, so everything (and every new panel) matches.

#include <imgui.h>

namespace devibe::ui {

// Names follow Unreal's style colors; the values are its default dark theme.
struct Palette {
  ImVec4 background;        // #151515  gaps between panels, title and menu bars, tabs that are not in front
  ImVec4 recessed;          // #1A1A1A  sunken areas: lists, menus, the status bar
  ImVec4 panel;             // #242424  panel bodies, the tab in front
  ImVec4 header;            // #2F2F2F  category headers, table headers, toolbars
  ImVec4 input;             // #0F0F0F  text and number fields
  ImVec4 inputOutline;      // #383838
  ImVec4 dropdown;          // #383838  buttons and combo boxes
  ImVec4 dropdownOutline;   // #4C4C4C
  ImVec4 hover;             // #575757
  ImVec4 hover2;            // #808080
  ImVec4 foreground;        // #C0C0C0  text
  ImVec4 foregroundHover;   // #FFFFFF
  ImVec4 foregroundHeader;  // #C8C8C8
  ImVec4 foregroundDim;     // #767676  disabled and secondary text
  ImVec4 primary;           // #0070E0  the blue of "do it" buttons and of the selection
  ImVec4 primaryHover;      // #0E86FF
  ImVec4 primaryPress;      // #0050A0
  ImVec4 select;            // #0070E0
  ImVec4 selectInactive;    // #40576F
  ImVec4 selectParent;      // #2C323A
  ImVec4 accentBlue;        // #26BBFF
  ImVec4 accentPurple;      // #A139BF
  ImVec4 accentPink;        // #FF729C
  ImVec4 accentRed;         // #FF4040
  ImVec4 accentOrange;      // #FE9B07
  ImVec4 accentYellow;      // #FFDC1A
  ImVec4 accentGreen;       // #8BC24A
  ImVec4 accentBrown;       // #804D39
  ImVec4 accentGray;        // #808080
  ImVec4 accentWhite;       // #FFFFFF
  ImVec4 accentFolder;      // #B68F55  folders in the content browser
  ImVec4 warning;           // #FFB800
  ImVec4 error;             // #EF3535
  ImVec4 success;           // #1FE44B
};

const Palette& palette();
ImVec4 withAlpha(ImVec4 color, float alpha);
ImU32 toU32(const ImVec4& color, float alphaScale = 1.0f);

// Sets Dear ImGui's colors, rounding and spacing. Call once after ImGui::CreateContext().
void applyUnrealTheme();

// The font for category headers and titles (bold). nullptr = the normal font. Set by ImGuiLayer.
void setBoldFont(ImFont* font);
ImFont* boldFont();

// ---- widgets in the theme's look ----

// The blue button for the main action of a window ("create", "save", "apply").
bool primaryButton(const char* label, ImVec2 size = ImVec2{0, 0});
// A dark button whose text has an accent color (green Play, red Stop).
bool accentButton(const char* label, const ImVec4& accent, ImVec2 size = ImVec2{0, 0});
// A button that stays lit (blue) while `active`.
bool toggleButton(const char* label, bool active, ImVec2 size = ImVec2{0, 0});
// A category bar like the ones in Unreal's Details panel (gray, bold; not the selection blue).
bool collapsingHeader(const char* label, ImGuiTreeNodeFlags flags = 0);
// A small dim heading above a group of controls.
void sectionLabel(const char* text);
// A small colored square on the current line (what kind of thing a row is). The line goes on after it.
void colorChip(const ImVec4& color, float size = 0.0f);
// Dim text (secondary information).
void textDim(const char* fmt, ...) IM_FMTARGS(1);
// A thin vertical line between groups of buttons on a toolbar (the line goes on after it).
void toolbarSeparator();

// The color a kind of file has in the content browser (Unreal's asset type colors).
enum class AssetColor { Scene, Material, Texture, Mesh, Audio, Ui, Script, Font, Data, Particle, Sequence, Other };
ImVec4 assetColor(AssetColor kind);

}  // namespace devibe::ui
