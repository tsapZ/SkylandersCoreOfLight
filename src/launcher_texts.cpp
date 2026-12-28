#include "launcher_texts.h"

#include <cstddef>
#include <string_view>

#include "platform.h"

namespace coreoflight {

// lang/<language>.txt as bytes, made by CMakeLists.txt; the last one has no language.
struct LauncherTextFile {
  const char* language;
  const unsigned char* bytes;
  size_t size;
};
extern const LauncherTextFile kLauncherTextFiles[];

void SetMenuLanguage(const std::string& language) {
  static const bool added = [] {
    for (const LauncherTextFile* file = kLauncherTextFiles; file->language; ++file) {
      texts::AddBuiltIn(file->language, {reinterpret_cast<const char*>(file->bytes), file->size});
    }
    return true;
  }();
  (void)added;
  texts::SetLanguage(language, SelfExePath().parent_path());
}

}  // namespace coreoflight
