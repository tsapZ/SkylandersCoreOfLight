// wiiu_manifest.cpp's tests: the manifest SkyP4tcher's installer writes (made by its install.py on a scratch folder
// with made-up bytes: a replaced archive, an added one, an .igx edited twice, a toml setting), plus hand-made edge cases.
// No game data and no files.

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "wiiu_manifest.h"

namespace fs = std::filesystem;
using coreoflight::ParseWiiuManifest;
using coreoflight::WiiuChangedFile;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

// install.py's Installer, json.dumps(indent=1), as written (2026-12-15, CoreOfLight-WiiU-Tools-3).
static const char kInstalled[] = R"({
 "tool": "imagipatcher",
 "files": [
  {
   "path": "rom/archives/permanent.pak",
   "old": "6dbf9d7b4eb01a85e974d53efd1976637f461b46fd3c6ac1bb119b2e0c6d9986",
   "new": "e03cae23d8a45d916c74fe7b8c39f4b65f357264f65f62c24654d7e39e7ddf76"
  },
  {
   "path": "rom/archives/Bowser.pak",
   "new": "99406b8d0d29aca6634d214a88dd021362c23dbf00cacb85c1ce1771a1fed698"
  },
  {
   "path": "rom/MemoryPoolConfigs.igx",
   "old": "97bb83ba6d6bef5ee43581b50a2c32fad5e4a6af8dcb68e8835a8ad9e7767fc3",
   "new": "3c331cb568fbebb6e1ac871ef8c536e8d9e56ba9346a62067e3f6e47ac015be1"
  },
  {
   "path": "rom/MemoryPoolConfigs.igx",
   "old": "3c331cb568fbebb6e1ac871ef8c536e8d9e56ba9346a62067e3f6e47ac015be1",
   "new": "da13a5620a1f550fd3ade923ddd1ea6bf61c7e87def89b86b5809c52b47ba2bb"
  }
 ],
 "toml": [
  {
   "file": "imaginatorsrecomp.toml",
   "section": "Portal",
   "key": "portal_menu_nintendo",
   "old": "false",
   "new": "true"
  }
 ]
})";

static const WiiuChangedFile* Find(const std::vector<WiiuChangedFile>& files, const std::string& path) {
  for (const WiiuChangedFile& file : files) {
    if (file.path == path) return &file;
  }
  return nullptr;
}

int main() {
  const fs::path backup = fs::path("game") / "imagipatcher-backup";
  {
    std::vector<WiiuChangedFile> files;
    ParseWiiuManifest(kInstalled, backup, files);
    CHECK(files.size() == 3);  // the .igx once, the toml entry not at all
    const WiiuChangedFile* pak = Find(files, "archives/permanent.pak");
    CHECK(pak && !pak->added);
    CHECK(pak && pak->new_sha256 == "e03cae23d8a45d916c74fe7b8c39f4b65f357264f65f62c24654d7e39e7ddf76");
    CHECK(pak && pak->original == backup / "rom/archives/permanent.pak");
    const WiiuChangedFile* toy = Find(files, "archives/Bowser.pak");
    CHECK(toy && toy->added && toy->original.empty());
    // Written twice: the disc had it (the first entry), and the file now is the second write.
    const WiiuChangedFile* igx = Find(files, "MemoryPoolConfigs.igx");
    CHECK(igx && !igx->added);
    CHECK(igx && igx->new_sha256 == "da13a5620a1f550fd3ade923ddd1ea6bf61c7e87def89b86b5809c52b47ba2bb");
  }
  {
    // An install stopped between recording and writing a file: no "new", so nothing it can vouch for.
    std::vector<WiiuChangedFile> files;
    ParseWiiuManifest(R"({"tool": "superpatcher", "files": [{"path": "rom/archives/a.pak", "old": "11"}]})", backup,
                      files);
    CHECK(files.size() == 1 && files[0].new_sha256.empty() && !files[0].added);
  }
  {
    // Not disc files (the exe beside rom\), and strings that hold brackets, braces and escaped quotes.
    std::vector<WiiuChangedFile> files;
    ParseWiiuManifest(R"({"files": [{"path": "superchargersrecompiled.exe", "old": "1", "new": "2"},
                       {"path": "rom/odd ]}{ \"name\".pak", "new": "3"}], "toml": [{"path": "rom/not-a-file"}]})",
                      backup, files);
    CHECK(files.size() == 1);
    CHECK(files.size() == 1 && files[0].path == "odd ]}{ \"name\".pak" && files[0].added && files[0].new_sha256 == "3");
  }
  {
    // Nothing usable: no files key, an empty text, a cut-off file.
    std::vector<WiiuChangedFile> files;
    ParseWiiuManifest(R"({"tool": "imagipatcher", "toml": []})", backup, files);
    ParseWiiuManifest("", backup, files);
    ParseWiiuManifest(R"({"files": [{"path": "rom/archives/cut.pak", "ne)", backup, files);
    CHECK(files.empty());
  }
  if (g_failures) return 1;
  std::printf("wiiu_manifest_test: all passed\n");
  return 0;
}
