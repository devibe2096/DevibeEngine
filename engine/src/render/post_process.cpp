#include "devibe/render/post_process.h"

namespace devibe::render {

PostProcessSettings lerp(const PostProcessSettings& a, const PostProcessSettings& b, float t) {
  auto m = [t](auto x, auto y) { return x + (y - x) * t; };
  PostProcessSettings r;
  r.sunColor = m(a.sunColor, b.sunColor);
  r.sunIntensity = m(a.sunIntensity, b.sunIntensity);
  r.ambientColor = m(a.ambientColor, b.ambientColor);
  r.ambientIntensity = m(a.ambientIntensity, b.ambientIntensity);
  r.exposure = m(a.exposure, b.exposure);
  r.contrast = m(a.contrast, b.contrast);
  r.saturation = m(a.saturation, b.saturation);
  r.temperature = m(a.temperature, b.temperature);
  r.colorFilter = m(a.colorFilter, b.colorFilter);
  r.bloomIntensity = m(a.bloomIntensity, b.bloomIntensity);
  r.bloomThreshold = m(a.bloomThreshold, b.bloomThreshold);
  r.bloomRadius = m(a.bloomRadius, b.bloomRadius);
  r.dofAmount = m(a.dofAmount, b.dofAmount);
  r.autoFocus = t < 0.5f ? a.autoFocus : b.autoFocus;
  r.focusDistance = m(a.focusDistance, b.focusDistance);
  r.focusRange = m(a.focusRange, b.focusRange);
  r.tiltShift = m(a.tiltShift, b.tiltShift);
  r.vignette = m(a.vignette, b.vignette);
  r.tonemapper = t < 0.5f ? a.tonemapper : b.tonemapper;
  r.chromaticAberration = m(a.chromaticAberration, b.chromaticAberration);
  r.filmGrain = m(a.filmGrain, b.filmGrain);
  r.aoIntensity = m(a.aoIntensity, b.aoIntensity);
  r.aoRadius = m(a.aoRadius, b.aoRadius);
  return r;
}

bool needsPostPasses(const PostProcessSettings& s) {
  const PostProcessSettings n;
  return s.exposure != n.exposure || s.contrast != n.contrast || s.saturation != n.saturation ||
         s.temperature != n.temperature || s.colorFilter != n.colorFilter || s.bloomIntensity > 0.0f ||
         s.dofAmount > 0.0f || s.tiltShift > 0.0f || s.vignette > 0.0f || s.tonemapper != 0 || s.chromaticAberration > 0.0f ||
         s.filmGrain > 0.0f || s.aoIntensity > 0.0f;
}

PostProcessSettings hd2dPreset() {
  PostProcessSettings s;
  s.sunColor = {1.0f, 0.93f, 0.80f};
  s.sunIntensity = 1.15f;
  s.ambientColor = {0.82f, 0.88f, 1.05f};
  s.ambientIntensity = 0.95f;
  s.exposure = 0.0f;
  s.contrast = 1.12f;
  s.saturation = 1.18f;
  s.temperature = 0.15f;
  s.bloomIntensity = 0.45f;
  s.bloomThreshold = 0.78f;
  s.bloomRadius = 1.3f;
  s.dofAmount = 0.8f;
  s.autoFocus = true;
  s.focusRange = 5.0f;
  s.tiltShift = 0.55f;
  s.vignette = 0.35f;
  return s;
}

}  // namespace devibe::render
