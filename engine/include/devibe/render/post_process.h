#pragma once
// How the finished picture is treated: light, color, bloom, depth-of-field blur and vignette.
// A scene sets these with post process volumes (devibe/scene/post_volume.h), like Unreal's
// Post Process Volume. The default values change nothing.

#include <glm/glm.hpp>

namespace devibe::render {

struct PostProcessSettings {
  // light (applied while drawing lit objects)
  glm::vec3 sunColor{1.0f};
  float sunIntensity = 1.0f;
  glm::vec3 ambientColor{1.0f};
  float ambientIntensity = 1.0f;

  // color
  float exposure = 0.0f;     // in stops: +1 is twice as bright
  float contrast = 1.0f;
  float saturation = 1.0f;
  float temperature = 0.0f;  // -1 cool (blue) .. +1 warm (orange)
  glm::vec3 colorFilter{1.0f};

  // bloom: bright parts glow
  float bloomIntensity = 0.0f;
  float bloomThreshold = 0.8f;  // how bright a pixel must be to glow (0..1)
  float bloomRadius = 1.0f;     // size of the glow

  // depth of field: things away from the focus are blurred
  float dofAmount = 0.0f;   // 0 off .. 1 strong
  bool autoFocus = true;    // focus on what the camera looks at (the player)
  float focusDistance = 10.0f;  // meters from the camera, when autoFocus is off
  float focusRange = 4.0f;      // meters around the focus that stay sharp
  float tiltShift = 0.0f;       // extra blur toward the top and bottom of the screen (miniature look)

  float vignette = 0.0f;  // darker corners

  bool operator==(const PostProcessSettings&) const = default;
};

// Blend from a to b (t = 0 gives a, 1 gives b).
PostProcessSettings lerp(const PostProcessSettings& a, const PostProcessSettings& b, float t);

// True when the settings change the picture after drawing (bloom, blur, color or vignette),
// so the renderer needs its extra passes. Light alone does not need them.
bool needsPostPasses(const PostProcessSettings& s);

// A starting point for a "HD-2D"-like look: soft glow, a sharp band around the player with the
// near and far parts blurred like a miniature, warm light and slightly rich colors.
PostProcessSettings hd2dPreset();

}  // namespace devibe::render
