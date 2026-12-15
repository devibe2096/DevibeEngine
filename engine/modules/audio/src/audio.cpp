#include "devibe/audio/audio.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>

#include "devibe/nodes/transform.h"
#include "miniaudio.h"

namespace devibe::audio {

using nodes::ClassDB;
using nodes::ClassInfo;
using nodes::Node;
using nodes::prop;
using nodes::rangeProp;

void registerModule() {
  ClassDB& db = ClassDB::instance();
  if (db.exists("AudioStreamPlayer")) return;
  auto common = [] {
    nodes::PropertyInfo stream = prop("stream", std::string{}, "音のファイル", "音");
    stream.hint = nodes::Hint::File;
    stream.filter = ".wav;.mp3;.flac";
    return std::vector<nodes::PropertyInfo>{
        stream,
        rangeProp("volume_db", 0.0f, -80.0f, 24.0f, 0.1f, "音量（dB、0 がそのまま）", "音"),
        rangeProp("pitch_scale", 1.0f, 0.1f, 4.0f, 0.01f, "高さ・速さ（1 がそのまま）", "音"),
        prop("autoplay", false, "プレイで鳴らす", "音"),
        prop("loop", false, "くり返す", "音")};
  };
  ClassInfo p;
  p.name = "AudioStreamPlayer";
  p.parent = "Node";
  p.labelJa = "音を鳴らす";
  p.descriptionJa = "BGM や UI の音。どこでも同じ大きさで聞こえる";
  p.module = "audio";
  p.properties = common();
  db.registerClass(p);

  ClassInfo p3;
  p3.name = "AudioStreamPlayer3D";
  p3.parent = "Node3D";
  p3.labelJa = "3D の音";
  p3.descriptionJa = "置いた場所から鳴る音。カメラから遠いと小さく、左右も分かれる";
  p3.module = "audio";
  p3.properties = common();
  p3.properties.push_back(rangeProp("unit_size", 3.0f, 0.1f, 100.0f, 0.1f, "この距離までは同じ大きさ（m）", "3D"));
  p3.properties.push_back(rangeProp("max_distance", 50.0f, 1.0f, 1000.0f, 1.0f, "これより遠くは小さくならない（m）", "3D"));
  db.registerClass(p3);
}

struct AudioPlayer::Impl {
  ma_engine engine{};
  bool ok = false;
  bool silent = false;
  std::string root;
  struct Voice {
    std::unique_ptr<ma_sound> sound;
    std::string file;
  };
  std::map<nodes::NodeId, Voice> voices;

  void drop(nodes::NodeId id) {
    auto it = voices.find(id);
    if (it == voices.end()) return;
    ma_sound_uninit(it->second.sound.get());
    voices.erase(it);
  }
};

AudioPlayer::AudioPlayer(bool silent) : impl_(std::make_unique<Impl>()) {
  ma_engine_config cfg = ma_engine_config_init();
  if (silent) {
    cfg.noDevice = MA_TRUE;
    cfg.channels = 2;
    cfg.sampleRate = 48000;
  }
  impl_->silent = silent;
  impl_->ok = ma_engine_init(&cfg, &impl_->engine) == MA_SUCCESS;
  if (!impl_->ok) error_ = "音の出力を開けませんでした（音は鳴りません）";
}

AudioPlayer::~AudioPlayer() {
  stopAll();
  if (impl_->ok) ma_engine_uninit(&impl_->engine);
}

bool AudioPlayer::ready() const { return impl_->ok; }
void AudioPlayer::setRoot(std::string dir) { impl_->root = std::move(dir); }

static std::filesystem::path utf8Path(const std::string& s) {
  return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

static bool isPlayer(const Node& n) { return n.type() == "AudioStreamPlayer" || n.type() == "AudioStreamPlayer3D"; }

bool AudioPlayer::play(nodes::SceneTree& tree, nodes::NodeId id) {
  if (!impl_->ok) return false;
  Node* n = tree.find(id);
  if (!n || !isPlayer(*n)) return false;
  const std::string stream = n->getString("stream");
  if (stream.empty()) return false;
  std::filesystem::path file = utf8Path(stream);
  if (file.is_relative() && !impl_->root.empty()) file = utf8Path(impl_->root) / file;
  impl_->drop(id);
  auto sound = std::make_unique<ma_sound>();
  const ma_uint32 flags = MA_SOUND_FLAG_DECODE;  // decode once when loading (short sounds and BGM alike)
#ifdef _WIN32
  const ma_result r = ma_sound_init_from_file_w(&impl_->engine, file.wstring().c_str(), flags, nullptr, nullptr, sound.get());
#else
  const ma_result r = ma_sound_init_from_file(&impl_->engine, file.string().c_str(), flags, nullptr, nullptr, sound.get());
#endif
  if (r != MA_SUCCESS) {
    error_ = "音のファイルを読めませんでした: " + stream;
    return false;
  }
  const bool is3D = n->type() == "AudioStreamPlayer3D";
  ma_sound_set_spatialization_enabled(sound.get(), is3D ? MA_TRUE : MA_FALSE);
  ma_sound_set_looping(sound.get(), n->getBool("loop") ? MA_TRUE : MA_FALSE);
  ma_sound_start(sound.get());
  impl_->voices[id] = {std::move(sound), stream};
  return true;
}

void AudioPlayer::start(nodes::SceneTree& tree) {
  stopAll();
  for (Node* n : tree.all())
    if (isPlayer(*n) && n->getBool("autoplay") && nodes::isVisibleInTree(*n)) play(tree, n->id());
}

void AudioPlayer::stop(nodes::NodeId id) { impl_->drop(id); }

void AudioPlayer::stopAll() {
  std::vector<nodes::NodeId> ids;
  for (const auto& [id, v] : impl_->voices) ids.push_back(id);
  for (nodes::NodeId id : ids) impl_->drop(id);
}

bool AudioPlayer::playing(nodes::NodeId id) const {
  auto it = impl_->voices.find(id);
  return it != impl_->voices.end() && ma_sound_is_playing(it->second.sound.get()) == MA_TRUE;
}

void AudioPlayer::update(const nodes::SceneTree& tree, glm::vec3 listenerPos, glm::vec3 listenerForward) {
  if (!impl_->ok) return;
  ma_engine_listener_set_position(&impl_->engine, 0, listenerPos.x, listenerPos.y, listenerPos.z);
  if (glm::length(listenerForward) > 1e-4f) {
    const glm::vec3 f = glm::normalize(listenerForward);
    ma_engine_listener_set_direction(&impl_->engine, 0, f.x, f.y, f.z);
  }
  std::vector<nodes::NodeId> gone;
  for (auto& [id, v] : impl_->voices) {
    const Node* n = tree.find(id);
    if (!n) {
      gone.push_back(id);
      continue;
    }
    ma_sound* s = v.sound.get();
    ma_sound_set_volume(s, ma_volume_db_to_linear(n->getFloat("volume_db")));
    ma_sound_set_pitch(s, std::max(0.01f, n->getFloat("pitch_scale")));
    ma_sound_set_looping(s, n->getBool("loop") ? MA_TRUE : MA_FALSE);
    if (n->type() == "AudioStreamPlayer3D") {
      const glm::vec3 p = nodes::globalPosition3D(*n);
      ma_sound_set_position(s, p.x, p.y, p.z);
      ma_sound_set_min_distance(s, n->getFloat("unit_size"));
      ma_sound_set_max_distance(s, n->getFloat("max_distance"));
    }
  }
  for (nodes::NodeId id : gone) impl_->drop(id);
}

float AudioPlayer::mixForTest(int frames) {
  if (!impl_->ok || !impl_->silent) return 0.0f;
  std::vector<float> buf(static_cast<std::size_t>(frames) * 2);
  ma_uint64 read = 0;
  ma_engine_read_pcm_frames(&impl_->engine, buf.data(), static_cast<ma_uint64>(frames), &read);
  float peak = 0.0f;
  for (std::size_t i = 0; i < static_cast<std::size_t>(read) * 2; ++i) peak = std::max(peak, std::abs(buf[i]));
  return peak;
}

}  // namespace devibe::audio
