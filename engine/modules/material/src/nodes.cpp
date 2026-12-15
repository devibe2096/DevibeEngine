// The kinds of nodes a material graph can have, and the compiler that turns a graph into a
// render::MaterialProgram.

#include <algorithm>
#include <cmath>
#include <set>

#include "devibe/material/material.h"

namespace devibe::material {

using render::MatInstr;
using render::MatOp;
using render::MatType;

// ---------------------------------------------------------------- node types

namespace {

InputDef in(std::string id, std::string ja, std::string en, PinKind kind, glm::vec4 fallback = glm::vec4{0.0f}, bool editable = true) {
  return InputDef{std::move(id), std::move(ja), std::move(en), kind, fallback, editable};
}
OutputDef out(std::string id, std::string ja, std::string en, PinKind kind) { return OutputDef{std::move(id), std::move(ja), std::move(en), kind}; }

FieldDef field(std::string id, std::string ja, std::string en, FieldKind kind, glm::vec4 value = glm::vec4{0.0f}, float min = 0.0f, float max = 0.0f,
               float step = 0.01f) {
  FieldDef f;
  f.id = std::move(id);
  f.labelJa = std::move(ja);
  f.labelEn = std::move(en);
  f.kind = kind;
  f.value = value;
  f.min = min;
  f.max = max;
  f.step = step;
  return f;
}

NodeType node(std::string id, std::string ja, std::string en, std::string category, std::string note, std::vector<InputDef> inputs,
              std::vector<OutputDef> outputs, std::vector<FieldDef> fields = {}) {
  return NodeType{std::move(id), std::move(ja), std::move(en), std::move(category), std::move(note), std::move(inputs), std::move(outputs), std::move(fields)};
}

std::vector<NodeType> makeNodeTypes() {
  const glm::vec4 zero{0.0f}, one{1.0f, 0.0f, 0.0f, 0.0f}, half{0.5f, 0.0f, 0.0f, 0.0f};
  const OutputDef result = out("out", "結果", "Result", PinKind::Any);
  const OutputDef number = out("out", "結果", "Result", PinKind::Float);
  std::vector<NodeType> t;

  // ---- the output (Unreal's main material node)
  {
    NodeType o = node("Output", "マテリアルの出力", "Material Output", "output", "ここにつないだ値で、物の見た目が決まります",
                      {in("baseColor", "ベースカラー", "Base Color", PinKind::Vec3, {0.8f, 0.8f, 0.8f, 0.0f}),
                       in("metallic", "メタリック", "Metallic", PinKind::Float, zero), in("specular", "スペキュラー", "Specular", PinKind::Float, half),
                       in("roughness", "ラフネス", "Roughness", PinKind::Float, half), in("emissive", "エミッシブ（光る色）", "Emissive Color", PinKind::Vec3, zero),
                       in("opacity", "オパシティ（不透明度）", "Opacity", PinKind::Float, one)},
                      {});
    FieldDef blend = field("blend", "ブレンド", "Blend Mode", FieldKind::Choice);
    blend.choicesJa = {"不透明", "マスク（穴あき）", "半透明", "加算（光を足す）"};
    blend.choicesEn = {"Opaque", "Masked", "Translucent", "Additive"};
    FieldDef shading = field("shading", "シェーディング", "Shading Model", FieldKind::Choice);
    shading.choicesJa = {"ライティングあり", "ライティングなし"};
    shading.choicesEn = {"Lit", "Unlit"};
    o.fields = {blend, shading, field("opacityClip", "マスクのしきい値", "Opacity Mask Clip", FieldKind::Float, {0.3333f, 0, 0, 0}, 0.0f, 1.0f)};
    t.push_back(o);
  }

  // ---- constants
  t.push_back(node("Constant", "数", "Constant", "constant", "1 つの数", {}, {number}, {field("value", "値", "Value", FieldKind::Float, zero, 0.0f, 0.0f, 0.01f)}));
  t.push_back(node("Constant2", "2 つの数", "Constant2Vector", "constant", "数 2 つ（UV の倍率など）", {}, {out("out", "結果", "Result", PinKind::Vec2)},
                   {field("value", "値", "Value", FieldKind::Vec2, glm::vec4{1.0f, 1.0f, 0.0f, 0.0f})}));
  t.push_back(node("Constant3", "色", "Constant3Vector", "constant", "色（赤・緑・青）", {}, {out("out", "結果", "Result", PinKind::Vec3)},
                   {field("value", "色", "Color", FieldKind::Color3, glm::vec4{1.0f, 1.0f, 1.0f, 0.0f})}));
  t.push_back(node("Constant4", "色と不透明度", "Constant4Vector", "constant", "色と、不透明度（アルファ）",
                   {}, {out("out", "RGBA", "RGBA", PinKind::Vec4), out("rgb", "色", "RGB", PinKind::Vec3), out("a", "不透明度", "A", PinKind::Float)},
                   {field("value", "色", "Color", FieldKind::Color4, glm::vec4{1.0f})}));

  // ---- parameters: values with a name
  {
    FieldDef name = field("name", "名前", "Name", FieldKind::Text);
    name.text = "Param";
    t.push_back(node("ScalarParameter", "数のパラメーター", "Scalar Parameter", "parameter", "名前の付いた数。あとから値だけ変えられます", {}, {number},
                     {name, field("value", "値", "Value", FieldKind::Float, zero)}));
    name.text = "Color";
    t.push_back(node("ColorParameter", "色のパラメーター", "Vector Parameter", "parameter", "名前の付いた色。あとから色だけ変えられます", {},
                     {out("rgb", "色", "RGB", PinKind::Vec3), out("a", "不透明度", "A", PinKind::Float), out("rgba", "RGBA", "RGBA", PinKind::Vec4)},
                     {name, field("value", "色", "Color", FieldKind::Color4, glm::vec4{1.0f})}));
  }

  // ---- what the mesh and the frame give
  const FieldDef tiling = field("tiling", "くり返す回数", "Tiling", FieldKind::Vec2, glm::vec4{1.0f, 1.0f, 0.0f, 0.0f});
  t.push_back(node("TexCoord", "UV（メッシュ）", "Texture Coordinate", "input", "形にもともと付いている、絵の貼り方の座標（0〜1）", {}, {out("out", "UV", "UV", PinKind::Vec2)}, {tiling}));
  t.push_back(node("WorldUV", "ワールドの UV", "World UV", "input", "世界の位置から決める UV（1 m で 1 回）。物を伸ばしても模様が伸びません", {},
                   {out("out", "UV", "UV", PinKind::Vec2)}, {tiling}));
  t.push_back(node("WorldPosition", "ワールドの位置", "World Position", "input", "世界の中の位置（m）", {}, {out("out", "位置", "XYZ", PinKind::Vec3)}));
  t.push_back(node("LocalPosition", "物の中での位置", "Local Position", "input", "物の中での位置（物と一緒に動く）", {}, {out("out", "位置", "XYZ", PinKind::Vec3)}));
  t.push_back(node("Normal", "面の向き", "Vertex Normal", "input", "面が向いている方向（法線）", {}, {out("out", "向き", "XYZ", PinKind::Vec3)}));
  t.push_back(node("ViewDirection", "カメラへの向き", "Camera Vector", "input", "面からカメラへ向かう方向", {}, {out("out", "向き", "XYZ", PinKind::Vec3)}));
  t.push_back(node("Time", "時間", "Time", "input", "進み続ける秒数（動く模様に使う）", {}, {out("out", "秒", "Seconds", PinKind::Float)},
                   {field("speed", "速さ", "Speed", FieldKind::Float, one)}));
  t.push_back(node("ObjectColor", "物の色", "Object Color", "input", "インスペクターの「色」（2D では「色をかける」）", {},
                   {out("rgb", "色", "RGB", PinKind::Vec3), out("a", "不透明度", "A", PinKind::Float)}));

  // ---- pictures
  {
    FieldDef file = field("file", "絵のファイル", "Texture", FieldKind::File);
    const std::vector<OutputDef> outs = {out("rgb", "色", "RGB", PinKind::Vec3), out("r", "赤", "R", PinKind::Float), out("g", "緑", "G", PinKind::Float),
                                         out("b", "青", "B", PinKind::Float), out("a", "不透明度", "A", PinKind::Float), out("rgba", "RGBA", "RGBA", PinKind::Vec4)};
    t.push_back(node("TextureSample", "絵（テクスチャ）", "Texture Sample", "texture", "絵のファイルの色。UV をつながなければ、メッシュの UV",
                     {in("uv", "UV", "UVs", PinKind::Vec2, zero, false)}, outs, {file, field("pixel", "ドット絵（ぼかさない）", "Sharp pixels", FieldKind::Bool)}));
    t.push_back(node("ItemTexture", "この物の絵", "Own Texture", "texture", "材質を付けた物そのものの絵（スプライトの絵など）。絵がなければ白",
                     {in("uv", "UV", "UVs", PinKind::Vec2, zero, false)},
                     {out("rgb", "色", "RGB", PinKind::Vec3), out("a", "不透明度", "A", PinKind::Float), out("rgba", "RGBA", "RGBA", PinKind::Vec4)}));
  }

  // ---- math (a number and a vector go together: the number is used for every component)
  auto two = [&](const char* id, const char* ja, const char* en, const char* note, glm::vec4 a, glm::vec4 b, const char* la = "A", const char* lb = "B") {
    t.push_back(node(id, ja, en, "math", note, {in("a", la, la, PinKind::Any, a), in("b", lb, lb, PinKind::Any, b)}, {result}));
  };
  auto single = [&](const char* id, const char* ja, const char* en, const char* note, const char* category = "math") {
    t.push_back(node(id, ja, en, category, note, {in("a", "入力", "Input", PinKind::Any, zero)}, {result}));
  };
  two("Add", "足す", "Add", "A + B", zero, zero);
  two("Subtract", "引く", "Subtract", "A - B", zero, zero);
  two("Multiply", "掛ける", "Multiply", "A × B（色を暗く・明るくするのにも使う）", one, one);
  two("Divide", "割る", "Divide", "A ÷ B（0 で割ると 0）", one, one);
  two("Power", "べき乗", "Power", "A の B 乗（コントラストを強める）", one, glm::vec4{2.0f, 0, 0, 0}, "元の数", "指数");
  two("Min", "小さい方", "Min", "A と B の小さい方", zero, zero);
  two("Max", "大きい方", "Max", "A と B の大きい方", zero, zero);
  two("Mod", "割った余り", "Fmod", "A を B で割った余り（くり返す模様）", zero, one);
  two("Step", "段", "Step", "入力がしきい値より小さければ 0、そうでなければ 1", half, zero, "しきい値", "入力");
  single("Abs", "絶対値", "Abs", "マイナスをプラスにする");
  single("OneMinus", "1 から引く", "One Minus", "1 - 入力（白と黒を入れ替える）");
  single("Saturate", "0〜1 に収める", "Saturate", "0 より小さければ 0、1 より大きければ 1");
  single("Floor", "切り捨て", "Floor", "小数を切り捨てる");
  single("Ceil", "切り上げ", "Ceil", "小数を切り上げる");
  single("Frac", "小数だけ", "Frac", "小数の部分だけ（0〜1 をくり返す）");
  single("Sqrt", "平方根", "Square Root", "ルート");
  single("Sine", "サイン", "Sine", "波（-1〜1）。入力はラジアン");
  single("Cosine", "コサイン", "Cosine", "波（-1〜1）。入力はラジアン");
  single("Negate", "符号を反対に", "Negate", "-入力");
  t.push_back(node("Lerp", "混ぜる（Lerp）", "Lerp", "math", "A と B を「割合」で混ぜる（0 なら A、1 なら B）",
                   {in("a", "A", "A", PinKind::Any, zero), in("b", "B", "B", PinKind::Any, one), in("alpha", "割合", "Alpha", PinKind::Any, half)}, {result}));
  t.push_back(node("Clamp", "範囲に収める", "Clamp", "math", "入力を「最小」と「最大」の間に収める",
                   {in("a", "入力", "Input", PinKind::Any, zero), in("min", "最小", "Min", PinKind::Any, zero), in("max", "最大", "Max", PinKind::Any, one)}, {result}));
  t.push_back(node("SmoothStep", "なめらかな段", "Smooth Step", "math", "入力が「下」から「上」へ行く間に、0 から 1 へなめらかに変わる",
                   {in("min", "下", "Min", PinKind::Any, zero), in("max", "上", "Max", PinKind::Any, one), in("a", "入力", "Value", PinKind::Any, half)}, {result}));

  // ---- vectors
  t.push_back(node("Append", "つなげる", "Append", "vector", "A の数の後ろに B の数をつなげる（数 2 つ → UV、色 + 数 → RGBA）",
                   {in("a", "A", "A", PinKind::Any, zero), in("b", "B", "B", PinKind::Any, zero)}, {result}));
  t.push_back(node("Mask", "成分を取り出す", "Component Mask", "vector", "選んだ成分だけを取り出す（色の赤だけ、位置の X と Z だけ、など）",
                   {in("a", "入力", "Input", PinKind::Any, zero, false)}, {result},
                   {field("x", "R / X", "R", FieldKind::Bool, one), field("y", "G / Y", "G", FieldKind::Bool, one), field("z", "B / Z", "B", FieldKind::Bool),
                    field("w", "A / W", "A", FieldKind::Bool)}));
  t.push_back(node("Dot", "内積", "Dot", "vector", "2 つの向きがどれだけ同じか（同じ向きで 1、直角で 0）",
                   {in("a", "A", "A", PinKind::Any, zero, false), in("b", "B", "B", PinKind::Any, zero, false)}, {number}));
  t.push_back(node("Cross", "外積", "Cross", "vector", "2 つの向きの両方に直角な向き",
                   {in("a", "A", "A", PinKind::Vec3, zero, false), in("b", "B", "B", PinKind::Vec3, zero, false)}, {out("out", "結果", "Result", PinKind::Vec3)}));
  single("Normalize", "長さ 1 にする", "Normalize", "向きはそのまま、長さを 1 にする", "vector");
  t.push_back(node("Length", "長さ", "Length", "vector", "ベクトルの長さ", {in("a", "入力", "Input", PinKind::Any, zero, false)}, {number}));
  t.push_back(node("Distance", "距離", "Distance", "vector", "2 つの位置の間の距離",
                   {in("a", "A", "A", PinKind::Any, zero, false), in("b", "B", "B", PinKind::Any, zero, false)}, {number}));

  // ---- patterns
  t.push_back(node("Noise", "ノイズ", "Noise", "pattern", "なめらかなむら（0〜1）。場所をつながなければ、メッシュの UV",
                   {in("a", "場所", "Position", PinKind::Any, zero, false)}, {number}, {field("scale", "細かさ", "Scale", FieldKind::Float, glm::vec4{4.0f, 0, 0, 0})}));
  t.push_back(node("Checker", "市松模様", "Checker", "pattern", "白黒のマス（0 か 1）", {in("uv", "UV", "UVs", PinKind::Vec2, zero, false)}, {number},
                   {field("count", "マスの数", "Count", FieldKind::Float, glm::vec4{8.0f, 0, 0, 0})}));
  t.push_back(node("Fresnel", "フレネル", "Fresnel", "pattern", "カメラから見て斜めの所ほど大きい（丸い物のふちが光る）",
                   {in("exponent", "するどさ", "Exponent", PinKind::Float, glm::vec4{5.0f, 0, 0, 0}), in("base", "正面での値", "Base Reflect Fraction", PinKind::Float, glm::vec4{0.04f, 0, 0, 0})},
                   {number}));
  t.push_back(node("Panner", "流す（Panner）", "Panner", "pattern", "UV を時間でずらす（流れる水・動く雲）",
                   {in("uv", "UV", "Coordinate", PinKind::Vec2, zero, false), in("time", "時間", "Time", PinKind::Float, zero, false)}, {out("out", "UV", "UV", PinKind::Vec2)},
                   {field("speed", "速さ（横・縦）", "Speed", FieldKind::Vec2, glm::vec4{0.1f, 0.0f, 0.0f, 0.0f})}));
  t.push_back(node("Pulse", "点滅", "Pulse", "pattern", "0〜1 をゆっくり行き来する（光の点滅）", {in("time", "時間", "Time", PinKind::Float, zero, false)}, {number},
                   {field("speed", "1 秒の回数", "Per second", FieldKind::Float, one)}));
  return t;
}

}  // namespace

const std::vector<NodeType>& nodeTypes() {
  static const std::vector<NodeType> types = makeNodeTypes();
  return types;
}

const NodeType* findNodeType(const std::string& id) {
  for (const NodeType& t : nodeTypes())
    if (t.id == id) return &t;
  return nullptr;
}

const std::vector<CategoryInfo>& categories() {
  static const std::vector<CategoryInfo> list = {{"constant", "定数", "Constants"},   {"parameter", "パラメーター", "Parameters"}, {"input", "入力", "Inputs"},
                                                 {"texture", "絵", "Textures"},       {"math", "計算", "Math"},                    {"vector", "ベクトル", "Vectors"},
                                                 {"pattern", "模様・動き", "Patterns"}, {"output", "出力", "Output"}};
  return list;
}

std::string outputKey(int node, const std::string& pin) { return std::to_string(node) + ":" + pin; }

// ---------------------------------------------------------------- the compiler

namespace {

struct Val {
  int step = -1;
  MatType type = MatType::Float;
  bool ok() const { return step >= 0; }
};

const char* kindLabel(MatType t) {
  switch (t) {
    case MatType::Float: return "数";
    case MatType::Vec2: return "数 2 つ";
    case MatType::Vec3: return "数 3 つ（色）";
    case MatType::Vec4: return "数 4 つ（色と不透明度）";
  }
  return "数";
}

struct Compiler {
  const Graph& g;
  Compiled& r;
  std::map<std::string, Val> done;
  std::set<int> visiting;

  void error(int nodeId, const std::string& text) { r.issues.push_back({nodeId, text, true}); }
  void hint(int nodeId, const std::string& text) { r.issues.push_back({nodeId, text, false}); }

  Val emit(MatOp op, MatType type, Val a = {}, Val b = {}, Val c = {}) {
    MatInstr in;
    in.op = op;
    in.type = type;
    in.a = a.step;
    in.b = b.step;
    in.c = c.step;
    r.program.code.push_back(in);
    return {static_cast<int>(r.program.code.size()) - 1, type};
  }

  Val constant(glm::vec4 v, MatType type) {
    MatInstr in;
    in.op = MatOp::Constant;
    in.type = type;
    for (int i = componentCount(type); i < 4; ++i) v[i] = 0.0f;
    in.value = v;
    r.program.code.push_back(in);
    return {static_cast<int>(r.program.code.size()) - 1, type};
  }

  Val swizzle(Val v, MatType type, std::array<std::uint8_t, 4> mask) {
    MatInstr in;
    in.op = MatOp::Swizzle;
    in.type = type;
    in.a = v.step;
    in.mask = mask;
    r.program.code.push_back(in);
    return {static_cast<int>(r.program.code.size()) - 1, type};
  }

  // A value as a fixed kind: a number widens to every component, a longer vector is cut short.
  Val as(Val v, MatType want, int nodeId, const std::string& pinLabel) {
    if (!v.ok() || v.type == want) return v;
    if (v.type == MatType::Float) return emit(MatOp::Splat, want, v);
    if (componentCount(v.type) > componentCount(want)) return swizzle(v, want, {0, 1, 2, 3});
    error(nodeId, "「" + pinLabel + "」には " + kindLabel(want) + " が要りますが、つないであるのは " + kindLabel(v.type) + " です");
    return {};
  }

  // Makes several values the same kind (numbers widen to the vectors' kind). False: vectors of different lengths.
  bool unify(std::vector<Val*> values, int nodeId) {
    MatType wide = MatType::Float;
    for (Val* v : values) {
      if (!v->ok()) return false;
      if (v->type == MatType::Float) continue;
      if (wide != MatType::Float && wide != v->type) {
        error(nodeId, std::string("長さの違うもの同士は計算できません（") + kindLabel(wide) + " と " + kindLabel(v->type) + "）。「成分を取り出す」や「つなげる」で長さをそろえてください");
        return false;
      }
      wide = v->type;
    }
    for (Val* v : values)
      if (v->type != wide) *v = emit(MatOp::Splat, wide, *v);
    return true;
  }

  // The value at an input: what is wired to it, else the number shown on the node.
  Val input(const GraphNode& n, const InputDef& def) {
    if (const Link* l = g.linkTo(n.id, def.id)) return output(l->fromNode, l->fromPin);
    const glm::vec4 v = g.value(n, def.id);
    switch (def.kind) {
      case PinKind::Vec2: return constant(v, MatType::Vec2);
      case PinKind::Vec3: return constant(v, MatType::Vec3);
      case PinKind::Vec4: return constant(v, MatType::Vec4);
      default: return constant(v, MatType::Float);
    }
  }
  const InputDef* inputDef(const NodeType& t, const char* id) {
    for (const InputDef& d : t.inputs)
      if (d.id == id) return &d;
    return nullptr;
  }
  Val input(const GraphNode& n, const NodeType& t, const char* id) {
    const InputDef* d = inputDef(t, id);
    return d ? input(n, *d) : Val{};
  }
  bool wired(const GraphNode& n, const char* id) { return g.linkTo(n.id, id) != nullptr; }

  Val mesh(MatOp op, MatType type) { return emit(op, type); }

  Val scaled(Val v, glm::vec4 factor, MatType type) {
    bool unit = true;
    for (int i = 0; i < componentCount(type); ++i) unit = unit && factor[i] == 1.0f;
    return unit ? v : emit(MatOp::Mul, type, v, constant(factor, type));
  }

  void set(const GraphNode& n, const char* pin, Val v) {
    const std::string key = outputKey(n.id, pin);
    done[key] = v;
    if (v.ok()) {
      r.pinTypes[key] = v.type;
      r.pinSteps[key] = v.step;
    }
  }

  // The outputs of a picture node from its rgba value.
  void colorOutputs(const GraphNode& n, const NodeType& t, Val rgba) {
    for (const OutputDef& o : t.outputs) {
      if (o.id == "rgba" || (o.id == "out" && o.kind == PinKind::Vec4)) set(n, o.id.c_str(), rgba);
      else if (o.id == "rgb") set(n, "rgb", swizzle(rgba, MatType::Vec3, {0, 1, 2, 3}));
      else if (o.id == "r") set(n, "r", swizzle(rgba, MatType::Float, {0, 0, 0, 0}));
      else if (o.id == "g") set(n, "g", swizzle(rgba, MatType::Float, {1, 0, 0, 0}));
      else if (o.id == "b") set(n, "b", swizzle(rgba, MatType::Float, {2, 0, 0, 0}));
      else if (o.id == "a") set(n, "a", swizzle(rgba, MatType::Float, {3, 0, 0, 0}));
    }
  }

  int parameter(const GraphNode& n, MatType type) {
    std::string name = g.text(n, "name");
    if (name.empty()) name = "Param" + std::to_string(n.id);
    for (std::size_t i = 0; i < r.program.params.size(); ++i) {
      if (r.program.params[i].name != name) continue;
      if (r.program.params[i].type != type) {
        error(n.id, "同じ名前「" + name + "」で、数と色のパラメーターがあります。名前を変えてください");
        return -1;
      }
      return static_cast<int>(i);  // the same name is the same parameter
    }
    // Nodes with one name are one parameter: the value of the node made first (lowest id) counts.
    const GraphNode* first = &n;
    for (const GraphNode& other : g.nodes)
      if (other.type == n.type && other.id < first->id && g.text(other, "name") == name) first = &other;
    r.program.params.push_back({name, type, g.value(*first, "value")});
    return static_cast<int>(r.program.params.size()) - 1;
  }

  int textureSlot(const std::string& file) {
    for (std::size_t i = 0; i < r.program.textures.size(); ++i)
      if (r.program.textures[i] == file) return static_cast<int>(i);
    r.program.textures.push_back(file);
    return static_cast<int>(r.program.textures.size()) - 1;
  }

  // Computes every output of a node (once) and gives the asked one.
  Val output(int nodeId, const std::string& pin) {
    const std::string key = outputKey(nodeId, pin);
    if (auto it = done.find(key); it != done.end()) return it->second;
    const GraphNode* n = g.find(nodeId);
    const NodeType* t = n ? findNodeType(n->type) : nullptr;
    if (!n || !t) {
      error(nodeId, "知らない種類のノードです");
      return done[key] = Val{};
    }
    if (visiting.count(nodeId)) {
      error(nodeId, "つなぎ方が輪になっています（自分の結果を自分に入れている）");
      return Val{};
    }
    visiting.insert(nodeId);
    build(*n, *t);
    visiting.erase(nodeId);
    if (auto it = done.find(key); it != done.end()) return it->second;
    return done[key] = Val{};  // (an error was reported, or the node has no such pin)
  }

  void build(const GraphNode& n, const NodeType& t) {
    const std::string& id = t.id;
    auto unary = [&](MatOp op) {
      Val a = input(n, t, "a");
      if (a.ok()) set(n, "out", emit(op, a.type, a));
    };
    auto binary = [&](MatOp op) {
      Val a = input(n, t, "a"), b = input(n, t, "b");
      if (unify({&a, &b}, n.id)) set(n, "out", emit(op, a.type, a, b));
    };
    // constants and parameters
    if (id == "Constant") return set(n, "out", constant(g.value(n, "value"), MatType::Float));
    if (id == "Constant2") return set(n, "out", constant(g.value(n, "value"), MatType::Vec2));
    if (id == "Constant3") return set(n, "out", constant(g.value(n, "value"), MatType::Vec3));
    if (id == "Constant4") return colorOutputs(n, t, constant(g.value(n, "value"), MatType::Vec4));
    if (id == "ScalarParameter" || id == "ColorParameter") {
      const MatType type = id == "ScalarParameter" ? MatType::Float : MatType::Vec4;
      const int index = parameter(n, type);
      if (index < 0) return;
      MatInstr in;
      in.op = MatOp::Parameter;
      in.type = type;
      in.index = index;
      r.program.code.push_back(in);
      const Val v{static_cast<int>(r.program.code.size()) - 1, type};
      if (type == MatType::Float) set(n, "out", v);
      else colorOutputs(n, t, v);
      return;
    }
    // what the mesh and the frame give
    if (id == "TexCoord") return set(n, "out", scaled(mesh(MatOp::TexCoord, MatType::Vec2), g.value(n, "tiling"), MatType::Vec2));
    if (id == "WorldUV") return set(n, "out", scaled(mesh(MatOp::WorldUV, MatType::Vec2), g.value(n, "tiling"), MatType::Vec2));
    if (id == "WorldPosition") return set(n, "out", mesh(MatOp::WorldPosition, MatType::Vec3));
    if (id == "LocalPosition") return set(n, "out", mesh(MatOp::LocalPosition, MatType::Vec3));
    if (id == "Normal") return set(n, "out", mesh(MatOp::Normal, MatType::Vec3));
    if (id == "ViewDirection") return set(n, "out", mesh(MatOp::ViewDirection, MatType::Vec3));
    if (id == "Time") return set(n, "out", scaled(mesh(MatOp::Time, MatType::Float), g.value(n, "speed"), MatType::Float));
    if (id == "ObjectColor") return colorOutputs(n, t, mesh(MatOp::ObjectColor, MatType::Vec4));
    // pictures
    if (id == "TextureSample" || id == "ItemTexture") {
      Val uv = wired(n, "uv") ? as(input(n, t, "uv"), MatType::Vec2, n.id, "UV") : mesh(MatOp::TexCoord, MatType::Vec2);
      if (!uv.ok()) return;
      if (id == "ItemTexture") return colorOutputs(n, t, emit(MatOp::ItemTexture, MatType::Vec4, uv));
      const std::string file = g.text(n, "file");
      if (file.empty()) {
        hint(n.id, "絵のファイルがまだ選ばれていません（白として扱います）");
        return colorOutputs(n, t, constant(glm::vec4{1.0f}, MatType::Vec4));
      }
      Val v = emit(MatOp::Texture, MatType::Vec4, uv);
      r.program.code.back().index = textureSlot(file + (g.value(n, "pixel").x >= 0.5f ? "#pixel" : ""));
      return colorOutputs(n, t, v);
    }
    // math
    static const std::pair<const char*, MatOp> kUnary[] = {{"Abs", MatOp::Abs},     {"OneMinus", MatOp::OneMinus}, {"Saturate", MatOp::Saturate}, {"Floor", MatOp::Floor},
                                                           {"Ceil", MatOp::Ceil},   {"Frac", MatOp::Fract},        {"Sqrt", MatOp::Sqrt},         {"Sine", MatOp::Sin},
                                                           {"Cosine", MatOp::Cos},  {"Negate", MatOp::Neg},        {"Normalize", MatOp::Normalize}};
    for (const auto& [name, op] : kUnary)
      if (id == name) return unary(op);
    static const std::pair<const char*, MatOp> kBinary[] = {{"Add", MatOp::Add}, {"Subtract", MatOp::Sub}, {"Multiply", MatOp::Mul}, {"Divide", MatOp::Div}, {"Power", MatOp::Pow},
                                                            {"Min", MatOp::Min}, {"Max", MatOp::Max},      {"Mod", MatOp::Mod},      {"Step", MatOp::Step}};
    for (const auto& [name, op] : kBinary)
      if (id == name) return binary(op);
    if (id == "Lerp") {
      Val a = input(n, t, "a"), b = input(n, t, "b"), alpha = input(n, t, "alpha");
      if (unify({&a, &b, &alpha}, n.id)) set(n, "out", emit(MatOp::Lerp, a.type, a, b, alpha));
      return;
    }
    if (id == "Clamp") {
      Val a = input(n, t, "a"), lo = input(n, t, "min"), hi = input(n, t, "max");
      if (unify({&a, &lo, &hi}, n.id)) set(n, "out", emit(MatOp::Clamp, a.type, a, lo, hi));
      return;
    }
    if (id == "SmoothStep") {
      Val lo = input(n, t, "min"), hi = input(n, t, "max"), a = input(n, t, "a");
      if (unify({&lo, &hi, &a}, n.id)) set(n, "out", emit(MatOp::SmoothStep, a.type, lo, hi, a));
      return;
    }
    // vectors
    if (id == "Append") {
      const Val a = input(n, t, "a"), b = input(n, t, "b");
      if (!a.ok() || !b.ok()) return;
      const int count = componentCount(a.type) + componentCount(b.type);
      if (count > 4) return error(n.id, "つなげると数が 5 つ以上になります（4 つまで）");
      return set(n, "out", emit(MatOp::Append, static_cast<MatType>(count), a, b));
    }
    if (id == "Mask") {
      if (!wired(n, "a")) return error(n.id, "「入力」に何かつないでください");
      const Val a = input(n, t, "a");
      if (!a.ok()) return;
      std::array<std::uint8_t, 4> mask{0, 0, 0, 0};
      int count = 0;
      static const char* const kFields[] = {"x", "y", "z", "w"};
      for (int i = 0; i < 4; ++i) {
        if (g.value(n, kFields[i]).x < 0.5f) continue;
        if (i >= componentCount(a.type)) return error(n.id, std::string("入力（") + kindLabel(a.type) + "）にない成分が選ばれています");
        mask[static_cast<std::size_t>(count++)] = static_cast<std::uint8_t>(i);
      }
      if (count == 0) return error(n.id, "取り出す成分を 1 つ以上選んでください");
      return set(n, "out", swizzle(a, static_cast<MatType>(count), mask));
    }
    if (id == "Dot" || id == "Distance") {
      if (!wired(n, "a") || !wired(n, "b")) return error(n.id, "A と B の両方に何かつないでください");
      Val a = input(n, t, "a"), b = input(n, t, "b");
      if (unify({&a, &b}, n.id)) set(n, "out", emit(id == "Dot" ? MatOp::Dot : MatOp::Distance, MatType::Float, a, b));
      return;
    }
    if (id == "Cross") {
      if (!wired(n, "a") || !wired(n, "b")) return error(n.id, "A と B の両方に何かつないでください");
      const Val a = as(input(n, t, "a"), MatType::Vec3, n.id, "A"), b = as(input(n, t, "b"), MatType::Vec3, n.id, "B");
      if (a.ok() && b.ok()) set(n, "out", emit(MatOp::Cross, MatType::Vec3, a, b));
      return;
    }
    if (id == "Length") {
      if (!wired(n, "a")) return error(n.id, "「入力」に何かつないでください");
      const Val a = input(n, t, "a");
      if (a.ok()) set(n, "out", emit(MatOp::Length, MatType::Float, a));
      return;
    }
    // patterns
    if (id == "Noise") {
      Val p = wired(n, "a") ? input(n, t, "a") : mesh(MatOp::TexCoord, MatType::Vec2);
      if (!p.ok()) return;
      if (p.type == MatType::Float) p = emit(MatOp::Splat, MatType::Vec2, p);
      if (p.type == MatType::Vec4) p = swizzle(p, MatType::Vec3, {0, 1, 2, 3});
      const float scale = g.value(n, "scale").x;
      p = scaled(p, glm::vec4{scale}, p.type);
      return set(n, "out", emit(MatOp::Noise, MatType::Float, p));
    }
    if (id == "Checker") {
      Val uv = wired(n, "uv") ? as(input(n, t, "uv"), MatType::Vec2, n.id, "UV") : mesh(MatOp::TexCoord, MatType::Vec2);
      if (!uv.ok()) return;
      const float count = g.value(n, "count").x;
      return set(n, "out", emit(MatOp::Checker, MatType::Float, scaled(uv, glm::vec4{count}, MatType::Vec2)));
    }
    if (id == "Fresnel") {
      const Val e = as(input(n, t, "exponent"), MatType::Float, n.id, "するどさ"), b = as(input(n, t, "base"), MatType::Float, n.id, "正面での値");
      if (e.ok() && b.ok()) set(n, "out", emit(MatOp::Fresnel, MatType::Float, e, b));
      return;
    }
    if (id == "Panner") {
      const Val uv = wired(n, "uv") ? as(input(n, t, "uv"), MatType::Vec2, n.id, "UV") : mesh(MatOp::TexCoord, MatType::Vec2);
      const Val time = wired(n, "time") ? as(input(n, t, "time"), MatType::Float, n.id, "時間") : mesh(MatOp::Time, MatType::Float);
      if (!uv.ok() || !time.ok()) return;
      const Val moved = emit(MatOp::Mul, MatType::Vec2, emit(MatOp::Splat, MatType::Vec2, time), constant(g.value(n, "speed"), MatType::Vec2));
      return set(n, "out", emit(MatOp::Add, MatType::Vec2, uv, moved));
    }
    if (id == "Pulse") {
      const Val time = wired(n, "time") ? as(input(n, t, "time"), MatType::Float, n.id, "時間") : mesh(MatOp::Time, MatType::Float);
      if (!time.ok()) return;
      const Val angle = emit(MatOp::Mul, MatType::Float, time, constant(glm::vec4{g.value(n, "speed").x * 6.2831853f}, MatType::Float));
      const Val wave = emit(MatOp::Sin, MatType::Float, angle);
      const Val half = constant(glm::vec4{0.5f}, MatType::Float);
      return set(n, "out", emit(MatOp::Add, MatType::Float, emit(MatOp::Mul, MatType::Float, wave, half), half));
    }
    if (id == "Output") return;  // (nothing reads from it)
    error(n.id, "このノードはまだ計算できません: " + id);
  }
};

}  // namespace

Compiled compile(const Graph& graph) {
  Compiled r;
  const GraphNode* output = graph.output();
  const NodeType* type = findNodeType("Output");
  if (!output || !type) {
    r.issues.push_back({0, "「マテリアルの出力」ノードがありません", true});
    return r;
  }
  Compiler c{graph, r, {}, {}};
  auto pin = [&](const char* id, MatType want, int& slot) {
    const InputDef* def = c.inputDef(*type, id);
    if (!def) return;
    if (const Link* l = graph.linkTo(output->id, id)) {
      const Val v = c.as(c.output(l->fromNode, l->fromPin), want, output->id, def->labelJa);
      slot = v.step;
    } else if (output->values.count(id)) {  // a value set on the output node itself
      slot = c.constant(graph.value(*output, id), want).step;
    }
  };
  pin("baseColor", MatType::Vec3, r.program.baseColor);
  pin("metallic", MatType::Float, r.program.metallic);
  pin("specular", MatType::Float, r.program.specular);
  pin("roughness", MatType::Float, r.program.roughness);
  pin("emissive", MatType::Vec3, r.program.emissive);
  pin("opacity", MatType::Float, r.program.opacity);
  r.program.blend = static_cast<render::MatBlend>(std::clamp(static_cast<int>(std::lround(graph.value(*output, "blend").x)), 0, 3));
  r.program.shading = graph.value(*output, "shading").x >= 0.5f ? render::MatShading::Unlit : render::MatShading::Lit;
  r.program.opacityClip = std::clamp(graph.value(*output, "opacityClip").x, 0.0f, 1.0f);

  bool errors = false;
  for (const Issue& i : r.issues) errors = errors || i.error;
  if (!errors) {
    if (const std::string problem = render::checkMaterial(r.program); !problem.empty()) {
      r.issues.push_back({0, "マテリアルを組み立てられませんでした: " + problem, true});
      errors = true;
    }
  }
  if ((r.program.blend == render::MatBlend::Translucent || r.program.blend == render::MatBlend::Masked) && r.program.opacity < 0)
    r.issues.push_back({output->id, "ブレンドが「半透明」「マスク」のときは、オパシティに何かつなぐと効きます", false});
  r.ok = !errors;
  return r;
}

}  // namespace devibe::material
