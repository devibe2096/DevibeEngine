// UI layer: Canvas Conductor format, layout, clicks and typing. No window or GPU needed.
#include "devibe/canvas/canvas.h"
#include "devibe/canvas/font.h"
#include "test_framework.h"

using namespace devibe;
using namespace devibe::canvas;

namespace {

// Exactly what Canvas Conductor's toExport() produces (no ids, props only when set).
const char* kConductorExport = R"({
  "type": "Panel", "name": "Root", "props": {"background": "#00000000"},
  "children": [
    {"type": "VBox", "name": "Menu", "props": {"gap": 10}, "children": [
      {"type": "Label", "name": "Title", "props": {"text": "タイトル"}, "children": []},
      {"type": "Button", "name": "Start", "props": {"text": "はじめる"}, "children": []},
      {"type": "Button", "name": "Locked", "props": {"text": "つづき", "disabled": true}, "children": []},
      {"type": "CheckBox", "name": "Sound", "props": {}, "children": []},
      {"type": "Slider", "name": "Volume", "props": {"value": 20, "min": 0, "max": 100}, "children": []},
      {"type": "TextInput", "name": "Name", "props": {"placeholder": "名前"}, "children": []}
    ]}
  ]
})";

UiInput at(const CanvasLayer& l, const Node* n, float fx = 0.5f) {
  UiInput in;
  in.mouse = l.toWindow({n->rect.x + n->rect.w * fx, n->rect.y + n->rect.h * 0.5f});
  return in;
}

std::vector<UiEvent> click(CanvasLayer& l, const ComponentCatalog& cat, const Node* n, float fx = 0.5f) {
  UiInput in = at(l, n, fx);
  in.mouseDown = in.mousePressed = true;
  auto a = l.update(in, cat);
  in.mouseDown = in.mousePressed = false;
  in.mouseReleased = true;
  auto b = l.update(in, cat);
  a.insert(a.end(), b.begin(), b.end());
  return a;
}

bool has(const std::vector<UiEvent>& events, UiEvent::Kind kind, const std::string& name) {
  for (const auto& e : events) {
    if (e.kind == kind && e.name == name) return true;
  }
  return false;
}

}  // namespace

TEST_CASE(builtin_parts_match_canvas_conductor) {
  ComponentCatalog cat;
  for (const char* id : {"Panel", "Label", "Button", "Image", "HBox", "VBox", "CheckBox", "Slider", "TextInput",
                         "ScrollContainer"}) {
    CHECK(cat.find(id) != nullptr);
  }
  const ComponentDef* button = cat.find("Button");
  CHECK(button && button->defaultSize == glm::vec2(120, 40) && !button->isContainer);
  CHECK(button && std::get<std::string>(button->props.at("text").defaultValue) == "OK");
  CHECK(cat.find("HBox")->direction == Direction::Row);
  CHECK(cat.find("VBox")->direction == Direction::Column);
  CHECK(cat.find("Slider")->props.size() == 3);
  CHECK(cat.find("Panel")->targetsJson.find("PanelContainer") != std::string::npos);
  CHECK(cat.find("Panel")->targetsJson.find("devibe") != std::string::npos);
}

TEST_CASE(reads_canvas_conductor_export_and_round_trips) {
  UiDocument doc;
  std::string error;
  CHECK(documentFromJson(kConductorExport, doc, &error));
  CHECK(doc.root.type == "Panel" && doc.root.children.size() == 1);
  CHECK(doc.root.children[0].children.size() == 6);
  CHECK(doc.designSize == glm::vec2(0.0f));
  UiDocument back;
  CHECK(documentFromJson(documentToJson(doc), back, &error));
  CHECK(nodeToJson(back.root) == nodeToJson(doc.root));
  // bad files are refused politely
  CHECK(!documentFromJson("{\"name\": \"no type\"}", back, &error));
  CHECK(!error.empty());
  CHECK(!documentFromJson("[1,2]", back, &error));
}

TEST_CASE(layout_follows_canvas_conductor_preview) {
  ComponentCatalog cat;
  CanvasLayer layer;
  UiDocument doc;
  CHECK(documentFromJson(kConductorExport, doc, nullptr));
  layer.load(doc);
  layer.layout({800, 600}, cat);
  const Node* menu = layer.find("Menu");
  const Node* title = layer.find("Title");
  const Node* start = layer.find("Start");
  CHECK(layer.document().root.rect.w == 800 && layer.document().root.rect.h == 600);  // root fills the screen
  CHECK(menu->rect.x == 8 && menu->rect.y == 8);              // padding 8
  CHECK(menu->rect.w == 800 - 16);                            // a container stretches across a column
  CHECK(title->rect.x == 16 && title->rect.y == 16);          // padding again inside the VBox
  CHECK(title->rect.w == 120 && title->rect.h == 24);         // Label defaultSize
  CHECK(start->rect.y == title->rect.y + 24 + 10);            // gap 10
  CHECK(start->rect.w == 120 && start->rect.h == 40);         // Button defaultSize
}

TEST_CASE(design_size_scales_to_the_window) {
  ComponentCatalog cat;
  CanvasLayer layer;
  UiDocument doc;
  CHECK(documentFromJson(kConductorExport, doc, nullptr));
  doc.designSize = {640, 360};
  layer.load(doc);
  layer.layout({1280, 900}, cat);  // 2x, with bars above and below
  CHECK(layer.scale() == 2.0f);
  const glm::vec2 corner = layer.toWindow({0, 0});
  CHECK(corner.x == 0.0f && corner.y == (900.0f - 720.0f) * 0.5f);
  CHECK(layer.toDesign(layer.toWindow({12, 34})) == glm::vec2(12, 34));
}

TEST_CASE(clicks_and_values) {
  ComponentCatalog cat;
  CanvasLayer layer;
  UiDocument doc;
  CHECK(documentFromJson(kConductorExport, doc, nullptr));
  layer.load(doc);
  layer.layout({800, 600}, cat);
  CHECK(has(click(layer, cat, layer.find("Start")), UiEvent::Kind::Pressed, "Start"));
  CHECK(click(layer, cat, layer.find("Locked")).empty());  // disabled
  CHECK(has(click(layer, cat, layer.find("Sound")), UiEvent::Kind::Changed, "Sound"));
  CHECK(layer.flag("Sound") == true);
  CHECK(has(click(layer, cat, layer.find("Volume"), 0.99f), UiEvent::Kind::Changed, "Volume"));
  CHECK(layer.number("Volume").value_or(0) > 95.0);
  // pressing on a button and letting go somewhere else is not a click
  UiInput in = at(layer, layer.find("Start"));
  in.mouseDown = in.mousePressed = true;
  layer.update(in, cat);
  in = at(layer, layer.find("Title"));
  in.mouseReleased = true;
  CHECK(layer.update(in, cat).empty());
  // the mouse over a part is "taken"; over the see-through root it is not
  in = at(layer, layer.find("Start"));
  layer.update(in, cat);
  CHECK(layer.wantsMouse());
  in.mouse = {700, 500};
  layer.update(in, cat);
  CHECK(!layer.wantsMouse());
}

TEST_CASE(typing_into_a_text_field) {
  ComponentCatalog cat;
  CanvasLayer layer;
  UiDocument doc;
  CHECK(documentFromJson(kConductorExport, doc, nullptr));
  layer.load(doc);
  layer.layout({800, 600}, cat);
  click(layer, cat, layer.find("Name"));
  CHECK(layer.wantsKeyboard());
  UiInput in;
  in.mouse = {700, 500};
  in.typed = U"ゆうき";
  CHECK(has(layer.update(in, cat), UiEvent::Kind::Changed, "Name"));
  in.typed.clear();
  in.backspace = true;
  layer.update(in, cat);
  CHECK(layer.text("Name") == "ゆう");
  in.backspace = false;
  in.enter = true;
  CHECK(has(layer.update(in, cat), UiEvent::Kind::Pressed, "Name"));
  CHECK(!layer.wantsKeyboard());
}

TEST_CASE(scroll_container_scrolls_and_clips) {
  ComponentCatalog cat;
  CanvasLayer layer;
  UiDocument doc;
  doc.root.type = "Panel";
  Node scroll;
  scroll.type = "ScrollContainer";
  scroll.name = "List";
  for (int i = 0; i < 20; ++i) {
    Node b;
    b.type = "Button";
    b.name = "Item" + std::to_string(i);
    scroll.children.push_back(b);
  }
  doc.root.children.push_back(scroll);
  layer.load(doc);
  layer.layout({800, 600}, cat);
  const Node* list = layer.find("List");
  CHECK(list->rect.h == 200);  // keeps its default height
  CHECK(list->contentHeight > 200);
  const float before = layer.find("Item0")->rect.y;
  UiInput in = at(layer, list);
  in.wheel = -2.0f;  // scroll down
  layer.update(in, cat);
  CHECK(layer.find("Item0")->rect.y < before);
  // an item scrolled out of view cannot be clicked through the frame
  const Node* item0 = layer.find("Item0");
  UiInput miss;
  miss.mouse = {item0->rect.x + 5, item0->rect.y + 5};
  miss.mouseDown = miss.mousePressed = true;
  layer.update(miss, cat);
  miss.mouseDown = miss.mousePressed = false;
  miss.mouseReleased = true;
  CHECK(!has(layer.update(miss, cat), UiEvent::Kind::Pressed, "Item0"));
}

TEST_CASE(colors_and_text_helpers) {
  CHECK(parseColor("#ff0000") == glm::vec4(1, 0, 0, 1));
  CHECK(parseColor("#00000000").a == 0.0f);
  CHECK(parseColor("#fff") == glm::vec4(1, 1, 1, 1));
  CHECK(parseColor("nope", glm::vec4(0.5f)) == glm::vec4(0.5f));
  CHECK(utf32ToUtf8(utf8ToUtf32("あいう abc")) == "あいう abc");
  CHECK(utf8ToUtf32("\xff") == U"�");
}

TEST_CASE(draw_list_uses_the_font) {
  FontAtlas font;
  if (!font.loadSystemFont()) return;  // machines without a Japanese font: nothing to check
  ComponentCatalog cat;
  CanvasLayer layer;
  UiDocument doc;
  CHECK(documentFromJson(kConductorExport, doc, nullptr));
  layer.load(doc);
  layer.layout({800, 600}, cat, &font);
  CHECK(layer.find("Title")->rect.w >= 120);
  DrawList list;
  layer.buildDrawList(list, cat, font);
  CHECK(!list.commands.empty());
  CHECK(list.indices.size() % 6 == 0);
  bool fontUsed = false;
  for (const auto& c : list.commands) fontUsed = fontUsed || c.source == DrawCommand::Source::Font;
  CHECK(fontUsed);
  CHECK(font.glyph(U'あ', 16).size.x > 0);
}
