#pragma once
// Turns a material (devibe/render/material_ir.h) into GLSL 3.30 fragment shaders. Only text is
// made here; renderer_gl.cpp compiles it and draws with it.

#include <string>

#include "devibe/render/material_ir.h"

namespace devibe::render {

// For things in the 3D scene, drawn with the scene's vertex shader: the material's steps, then
// physically based lighting by the sun, the sky and the lamps (or none, for Unlit).
// Uniforms: those of the scene shader, plus uEye, uTime, uParams[], uTex0 .. uTexN, uItemTex
// (the item's own texture, on texture unit kMaxMaterialTextures), uOpacityClip.
std::string materialSceneFragment(const MaterialProgram& program);

// For 2D things on the canvas (sprites, UI), drawn with the overlay vertex shader: no lights;
// the color is base color + emissive (the item's own color is the "object color" input; its
// alpha fades the result).
// Uniforms: uScreen (pixels), uTime, uParams[], uTex0 .. uTexN, uOpacityClip.
std::string materialCanvasFragment(const MaterialProgram& program);

inline constexpr int kMaxMaterialTextures = 8;
inline constexpr int kMaxMaterialParams = 32;

// The sun's shadow map: its texture unit in every shader that draws scene items (after the
// material's textures and the item's own), and the GLSL both the built-in scene shader and the
// materials' shaders use: the uniforms uShadowMap, uShadowMatrix, uShadowParams and
// float sunShadow(vec3 position, vec3 normal) = how much of the sun's light arrives (1 in the light).
inline constexpr int kShadowTextureUnit = 9;
extern const char* const kSunShadowGlsl;

}  // namespace devibe::render
