#include "gl_functions.h"

namespace devibe::gl {

#define DEVIBE_GL_DEFINE(ret, name, ...) PFN_##name name = nullptr;
DEVIBE_GL_FUNCTIONS(DEVIBE_GL_DEFINE)
#undef DEVIBE_GL_DEFINE

bool loadFunctions(ProcLoader loader, const char** missing) {
#define DEVIBE_GL_LOAD(ret, name, ...)                                  \
  name = reinterpret_cast<PFN_##name>(loader("gl" #name));             \
  if (!name) {                                                          \
    if (missing) *missing = "gl" #name;                                 \
    return false;                                                       \
  }
  DEVIBE_GL_FUNCTIONS(DEVIBE_GL_LOAD)
#undef DEVIBE_GL_LOAD
  return true;
}

}  // namespace devibe::gl
