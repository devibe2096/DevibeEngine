#pragma once
// Module "audio": sound as nodes (Godot's AudioStreamPlayer), played with miniaudio.
//
//   AudioStreamPlayer    a sound or music, the same loudness everywhere (BGM, UI sounds)
//   AudioStreamPlayer3D  a sound at a place in the 3D world: quieter far from the listener (camera),
//                        left / right by direction
//
// Files: .wav .mp3 .flac (paths inside the project). In play, players with autoplay start by
// themselves; leaving play stops every sound. Hidden runs (tests, the AI's console) use a
// silent mixer: sounds are mixed but never reach the speakers.
//
// Turn this module off with -DDEVIBE_MODULE_AUDIO=OFF (docs/modules.md).

#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "devibe/nodes/node.h"

namespace devibe::audio {

void registerModule();  // safe to call more than once

class AudioPlayer {
 public:
  // silent = no speakers (tests, hidden runs). Sample rate / channels of the silent mixer: 48000 / 2.
  explicit AudioPlayer(bool silent);
  ~AudioPlayer();
  AudioPlayer(const AudioPlayer&) = delete;
  AudioPlayer& operator=(const AudioPlayer&) = delete;

  bool ready() const;           // false when no audio device could be opened (then nothing plays)
  void setRoot(std::string dir);  // the project folder: "stream" paths are relative to it

  void start(nodes::SceneTree& tree);  // play the players with autoplay
  bool play(nodes::SceneTree& tree, nodes::NodeId id);
  void stop(nodes::NodeId id);
  void stopAll();
  bool playing(nodes::NodeId id) const;
  // Every frame in play: volume / pitch / 3D place from the nodes, the listener from the camera.
  void update(const nodes::SceneTree& tree, glm::vec3 listenerPos, glm::vec3 listenerForward);

  // Silent mixer only: mixes `frames` frames and returns the loudest sample (for tests).
  float mixForTest(int frames);
  std::string lastError() const { return error_; }

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  std::string error_;
};

}  // namespace devibe::audio
