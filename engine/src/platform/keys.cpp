#include "devibe/platform/input.h"

namespace devibe::platform {

namespace {
constexpr const char* kKeyNames[] = {
#define DEVIBE_KEY_NAME(name) #name,
    DEVIBE_KEYS(DEVIBE_KEY_NAME)
#undef DEVIBE_KEY_NAME
};
}  // namespace

const char* keyName(Key k) {
  const auto i = static_cast<std::size_t>(k);
  return i < std::size(kKeyNames) ? kKeyNames[i] : "?";
}

bool keyFromName(std::string_view name, Key& out) {
  for (std::size_t i = 0; i < std::size(kKeyNames); ++i) {
    if (name == kKeyNames[i]) {
      out = static_cast<Key>(i);
      return true;
    }
  }
  return false;
}

}  // namespace devibe::platform
