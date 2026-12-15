#pragma once
// The OpenGL 3.3 functions this engine uses, loaded at run time.
// Only files inside engine/src/render/gl/ may include this.

#include <cstddef>

#if defined(_WIN32)
#define DEVIBE_GLAPI __stdcall
#else
#define DEVIBE_GLAPI
#endif

namespace devibe::gl {

using GLenum = unsigned int;
using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLboolean = unsigned char;
using GLbitfield = unsigned int;
using GLfloat = float;
using GLchar = char;
using GLubyte = unsigned char;
using GLsizeiptr = std::ptrdiff_t;

inline constexpr GLenum kFalse = 0;
inline constexpr GLenum kTrue = 1;
inline constexpr GLbitfield kColorBufferBit = 0x4000;
inline constexpr GLbitfield kDepthBufferBit = 0x0100;
inline constexpr GLenum kDepthTest = 0x0B71;
inline constexpr GLenum kBlend = 0x0BE2;
inline constexpr GLenum kCullFace = 0x0B44;
inline constexpr GLenum kMultisample = 0x809D;
inline constexpr GLenum kSrcAlpha = 0x0302;
inline constexpr GLenum kOneMinusSrcAlpha = 0x0303;
inline constexpr GLenum kLequal = 0x0203;
inline constexpr GLenum kTriangles = 0x0004;
inline constexpr GLenum kUnsignedByte = 0x1401;
inline constexpr GLenum kUnsignedInt = 0x1405;
inline constexpr GLenum kFloat = 0x1406;
inline constexpr GLenum kArrayBuffer = 0x8892;
inline constexpr GLenum kElementArrayBuffer = 0x8893;
inline constexpr GLenum kStaticDraw = 0x88E4;
inline constexpr GLenum kStreamDraw = 0x88E0;
inline constexpr GLenum kScissorTest = 0x0C11;
inline constexpr GLenum kVertexShader = 0x8B31;
inline constexpr GLenum kFragmentShader = 0x8B30;
inline constexpr GLenum kCompileStatus = 0x8B81;
inline constexpr GLenum kLinkStatus = 0x8B82;
inline constexpr GLenum kTexture2D = 0x0DE1;
inline constexpr GLenum kTexture0 = 0x84C0;
inline constexpr GLenum kTextureMinFilter = 0x2801;
inline constexpr GLenum kTextureMagFilter = 0x2800;
inline constexpr GLenum kTextureWrapS = 0x2802;
inline constexpr GLenum kTextureWrapT = 0x2803;
inline constexpr GLenum kNearest = 0x2600;
inline constexpr GLenum kLinear = 0x2601;
inline constexpr GLenum kNearestMipmapLinear = 0x2702;
inline constexpr GLenum kLinearMipmapLinear = 0x2703;
inline constexpr GLenum kRepeat = 0x2901;
inline constexpr GLenum kClampToEdge = 0x812F;
inline constexpr GLenum kRGBA = 0x1908;
inline constexpr GLenum kRGBA8 = 0x8058;
inline constexpr GLenum kPackAlignment = 0x0D05;
inline constexpr GLenum kUnpackAlignment = 0x0CF5;
inline constexpr GLenum kVersion = 0x1F02;
inline constexpr GLenum kRendererString = 0x1F01;
inline constexpr GLenum kFramebuffer = 0x8D40;
inline constexpr GLenum kColorAttachment0 = 0x8CE0;
inline constexpr GLenum kDepthAttachment = 0x8D00;
inline constexpr GLenum kFramebufferComplete = 0x8CD5;
inline constexpr GLenum kRGBA16F = 0x881A;
inline constexpr GLenum kHalfFloat = 0x140B;
inline constexpr GLenum kDepthComponent = 0x1902;
inline constexpr GLenum kDepthComponent24 = 0x81A6;
inline constexpr GLenum kOne = 1;
inline constexpr GLenum kPoints = 0x0000;
inline constexpr GLenum kLines = 0x0001;
inline constexpr GLenum kTriangleStrip = 0x0005;
inline constexpr GLenum kDynamicCopy = 0x88EA;
inline constexpr GLenum kDynamicDraw = 0x88E8;
inline constexpr GLenum kRasterizerDiscard = 0x8C89;
inline constexpr GLenum kTransformFeedbackBuffer = 0x8C8E;
inline constexpr GLenum kInterleavedAttribs = 0x8C8C;
inline constexpr GLenum kTexture1 = 0x84C1;
inline constexpr GLenum kTextureCompareMode = 0x884C;
inline constexpr GLenum kTextureCompareFunc = 0x884D;
inline constexpr GLenum kCompareRefToTexture = 0x884E;
inline constexpr GLenum kNone = 0;
inline constexpr GLenum kFront = 0x0404;
inline constexpr GLenum kBack = 0x0405;
inline constexpr GLenum kLess = 0x0201;
inline constexpr GLenum kPolygonOffsetFill = 0x8037;
inline constexpr GLenum kClampToBorder = 0x812D;
inline constexpr GLenum kTextureBorderColor = 0x1004;
inline constexpr GLenum kR8 = 0x8229;
inline constexpr GLenum kRed = 0x1903;
inline constexpr GLenum kRGB16F = 0x881B;
inline constexpr GLenum kRGB = 0x1907;
inline constexpr GLenum kSrcColor = 0x0300;
inline constexpr GLenum kDstColor = 0x0306;
inline constexpr GLenum kZero = 0;

// X(return type, name without "gl", parameter types...)
#define DEVIBE_GL_FUNCTIONS(X)                                                                  \
  X(void, Viewport, GLint, GLint, GLsizei, GLsizei)                                             \
  X(void, ClearColor, GLfloat, GLfloat, GLfloat, GLfloat)                                       \
  X(void, Clear, GLbitfield)                                                                    \
  X(void, Enable, GLenum)                                                                       \
  X(void, Disable, GLenum)                                                                      \
  X(void, DepthFunc, GLenum)                                                                    \
  X(void, DepthMask, GLboolean)                                                                 \
  X(void, BlendFunc, GLenum, GLenum)                                                            \
  X(GLenum, GetError)                                                                           \
  X(const GLubyte*, GetString, GLenum)                                                          \
  X(void, GenTextures, GLsizei, GLuint*)                                                        \
  X(void, DeleteTextures, GLsizei, const GLuint*)                                               \
  X(void, BindTexture, GLenum, GLuint)                                                          \
  X(void, TexImage2D, GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) \
  X(void, TexParameteri, GLenum, GLenum, GLint)                                                 \
  X(void, PixelStorei, GLenum, GLint)                                                           \
  X(void, ReadPixels, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*)                    \
  X(void, DrawElements, GLenum, GLsizei, GLenum, const void*)                                   \
  X(void, ActiveTexture, GLenum)                                                                \
  X(void, GenerateMipmap, GLenum)                                                               \
  X(void, GenVertexArrays, GLsizei, GLuint*)                                                    \
  X(void, DeleteVertexArrays, GLsizei, const GLuint*)                                           \
  X(void, BindVertexArray, GLuint)                                                              \
  X(void, GenBuffers, GLsizei, GLuint*)                                                         \
  X(void, DeleteBuffers, GLsizei, const GLuint*)                                                \
  X(void, BindBuffer, GLenum, GLuint)                                                           \
  X(void, BufferData, GLenum, GLsizeiptr, const void*, GLenum)                                  \
  X(void, EnableVertexAttribArray, GLuint)                                                      \
  X(void, VertexAttribPointer, GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)          \
  X(GLuint, CreateShader, GLenum)                                                               \
  X(void, ShaderSource, GLuint, GLsizei, const GLchar* const*, const GLint*)                    \
  X(void, CompileShader, GLuint)                                                                \
  X(void, GetShaderiv, GLuint, GLenum, GLint*)                                                  \
  X(void, GetShaderInfoLog, GLuint, GLsizei, GLsizei*, GLchar*)                                 \
  X(void, DeleteShader, GLuint)                                                                 \
  X(GLuint, CreateProgram)                                                                      \
  X(void, AttachShader, GLuint, GLuint)                                                         \
  X(void, LinkProgram, GLuint)                                                                  \
  X(void, GetProgramiv, GLuint, GLenum, GLint*)                                                 \
  X(void, GetProgramInfoLog, GLuint, GLsizei, GLsizei*, GLchar*)                                \
  X(void, DeleteProgram, GLuint)                                                                \
  X(void, UseProgram, GLuint)                                                                   \
  X(GLint, GetUniformLocation, GLuint, const GLchar*)                                           \
  X(void, UniformMatrix4fv, GLint, GLsizei, GLboolean, const GLfloat*)                          \
  X(void, Uniform4fv, GLint, GLsizei, const GLfloat*)                                           \
  X(void, Uniform2fv, GLint, GLsizei, const GLfloat*)                                           \
  X(void, Uniform3f, GLint, GLfloat, GLfloat, GLfloat)                                          \
  X(void, Uniform1i, GLint, GLint)                                                              \
  X(void, Uniform1f, GLint, GLfloat)                                                            \
  X(void, TexSubImage2D, GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*) \
  X(void, Scissor, GLint, GLint, GLsizei, GLsizei)                                              \
  X(void, Uniform3fv, GLint, GLsizei, const GLfloat*)                                           \
  X(void, DrawArrays, GLenum, GLint, GLsizei)                                                   \
  X(void, GenFramebuffers, GLsizei, GLuint*)                                                    \
  X(void, DeleteFramebuffers, GLsizei, const GLuint*)                                           \
  X(void, BindFramebuffer, GLenum, GLuint)                                                      \
  X(void, FramebufferTexture2D, GLenum, GLenum, GLenum, GLuint, GLint)                          \
  X(GLenum, CheckFramebufferStatus, GLenum)                                                     \
  X(void, TransformFeedbackVaryings, GLuint, GLsizei, const GLchar* const*, GLenum)             \
  X(void, BeginTransformFeedback, GLenum)                                                       \
  X(void, EndTransformFeedback)                                                                 \
  X(void, BindBufferBase, GLenum, GLuint, GLuint)                                               \
  X(void, VertexAttribDivisor, GLuint, GLuint)                                                  \
  X(void, DrawArraysInstanced, GLenum, GLint, GLsizei, GLsizei)                                 \
  X(void, DrawElementsInstanced, GLenum, GLsizei, GLenum, const void*, GLsizei)                 \
  X(void, GetBufferSubData, GLenum, GLsizeiptr, GLsizeiptr, void*)                              \
  X(void, BufferSubData, GLenum, GLsizeiptr, GLsizeiptr, const void*)                           \
  X(void, Uniform1fv, GLint, GLsizei, const GLfloat*)                                           \
  X(void, UniformMatrix3fv, GLint, GLsizei, GLboolean, const GLfloat*)                          \
  X(void, DisableVertexAttribArray, GLuint)                                                     \
  X(void, DrawBuffer, GLenum)                                                                   \
  X(void, ReadBuffer, GLenum)                                                                   \
  X(void, CullFace, GLenum)                                                                     \
  X(void, PolygonOffset, GLfloat, GLfloat)                                                      \
  X(void, TexParameterfv, GLenum, GLenum, const GLfloat*)                                       \
  X(void, ColorMask, GLboolean, GLboolean, GLboolean, GLboolean)

#define DEVIBE_GL_DECLARE(ret, name, ...)                    \
  using PFN_##name = ret(DEVIBE_GLAPI*)(__VA_ARGS__);        \
  extern PFN_##name name;
DEVIBE_GL_FUNCTIONS(DEVIBE_GL_DECLARE)
#undef DEVIBE_GL_DECLARE

using ProcLoader = void* (*)(const char* name);

// Loads every function above. On failure returns false and sets *missing to the first missing name.
bool loadFunctions(ProcLoader loader, const char** missing);

}  // namespace devibe::gl
