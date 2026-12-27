// portable.cpp's ReadZipFiles, on synthetic ZIPs only: the launcher's portable update package as the
// packaging lays it out, a folder entry (skipped), an unsafe ".." member, a broken CRC and a broken
// central directory. Then ApplyPortableUpdate as a whole, from the ZIP and (Linux) from the tarball: the
// new files in, the player's own left alone, nothing changed by a broken package (#253). Nothing here
// needs a real release asset.

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <archive.h>
#include <archive_entry.h>
#endif

#include "portable.h"

namespace fs = std::filesystem;
using coreoflight::ApplyPortableUpdate;
using coreoflight::ReadZipFiles;
using coreoflight::ZipFile;

// Deflated entries are not exercised here (the packages' plain files are stored); portable.cpp calls
// this for method 8, which the update reader's own CRC and directory checks cover elsewhere.
namespace coreoflight {
bool InflateRaw(const char*, size_t, size_t, std::vector<char>&) { return false; }
}  // namespace coreoflight

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

namespace {

void Put16(std::string& s, size_t at, uint16_t v) {
  s[at] = char(v);
  s[at + 1] = char(v >> 8);
}

void Put32(std::string& s, size_t at, uint32_t v) {
  for (int i = 0; i < 4; ++i) s[at + i] = char(v >> (8 * i));
}

uint32_t Crc32Of(const std::string& data) {
  uint32_t crc = 0xFFFFFFFFu;
  for (unsigned char c : data) {
    crc ^= c;
    for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}

struct Stored {
  std::string name, data;
};

// A ZIP whose entries are all stored (method 0): what the reader takes for a "portable" package's
// plain files. `sabotage_crc` writes a wrong checksum into the directory.
std::string StoredZip(const std::vector<Stored>& files, bool sabotage_crc = false) {
  std::string out, dir;
  for (const Stored& f : files) {
    const uint32_t offset = uint32_t(out.size());
    const uint32_t crc = sabotage_crc ? 0u : Crc32Of(f.data);
    const size_t local = out.size();
    out.resize(local + 30, '\0');
    Put32(out, local + 0, 0x04034B50);
    Put16(out, local + 8, 0);  // stored
    Put32(out, local + 14, crc);
    Put32(out, local + 18, uint32_t(f.data.size()));
    Put32(out, local + 22, uint32_t(f.data.size()));
    Put16(out, local + 26, uint16_t(f.name.size()));
    out += f.name;
    out += f.data;

    const size_t d = dir.size();
    dir.resize(d + 46 + f.name.size(), '\0');
    Put32(dir, d + 0, 0x02014B50);
    Put16(dir, d + 10, 0);  // stored
    Put32(dir, d + 16, crc);
    Put32(dir, d + 20, uint32_t(f.data.size()));
    Put32(dir, d + 24, uint32_t(f.data.size()));
    Put16(dir, d + 28, uint16_t(f.name.size()));
    Put32(dir, d + 42, offset);
    dir.replace(d + 46, f.name.size(), f.name);
  }
  const uint32_t dir_at = uint32_t(out.size());
  out += dir;
  const size_t e = out.size();
  out.resize(e + 22, '\0');
  Put32(out, e + 0, 0x06054B50);
  Put16(out, e + 8, uint16_t(files.size()));
  Put16(out, e + 10, uint16_t(files.size()));
  Put32(out, e + 12, uint32_t(dir.size()));
  Put32(out, e + 16, dir_at);
  return out;
}

void Write(const fs::path& p, const std::string& data) {
  std::ofstream(p, std::ios::binary).write(data.data(), std::streamsize(data.size()));
}

std::string Text(const std::vector<char>& data) { return std::string(data.begin(), data.end()); }

std::string ReadBack(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), {});
}

// Files that only an update in progress leaves: a <name>.new after it is a half-done one.
bool AnyNew(const fs::path& dir) {
  for (const fs::directory_entry& e : fs::recursive_directory_iterator(dir)) {
    if (e.path().extension() == ".new") return true;
  }
  return false;
}

// An installed launcher with a file of the player's next to it.
fs::path OldLauncher(const fs::path& dir, const std::string& exe) {
  fs::create_directories(dir / "fonts");
  Write(dir / exe, "old exe");
  Write(dir / "fonts" / "NotoSans-Regular.ttf", "old font");
  Write(dir / "notes of mine.txt", "mine");
  return dir;
}

void CheckUpdated(const fs::path& dir, const std::string& exe, const std::string& new_exe) {
  CHECK(ReadBack(dir / exe) == new_exe);
  CHECK(ReadBack(dir / "fonts" / "NotoSans-Regular.ttf") == "font bytes");
  CHECK(ReadBack(dir / "notes of mine.txt") == "mine");
  CHECK(!AnyNew(dir));
#ifdef _WIN32
  CHECK(ReadBack(dir / (exe + ".old")) == "old exe");  // it may still run
  coreoflight::RemoveUpdateLeftovers(dir);
#endif
  CHECK(!fs::exists(dir / (exe + ".old")));
  CHECK(!fs::exists(dir / "fonts" / "NotoSans-Regular.ttf.old"));
  CHECK(fs::exists(dir / exe));
}

void CheckUntouched(const fs::path& dir, const std::string& exe) {
  CHECK(ReadBack(dir / exe) == "old exe");
  CHECK(ReadBack(dir / "fonts" / "NotoSans-Regular.ttf") == "old font");
  CHECK(!AnyNew(dir));
}

#ifndef _WIN32
// A .tar.gz as tools/package_linux.sh makes it: every member below one folder, the folders themselves in it too.
bool PackageTar(const fs::path& file, const std::vector<Stored>& files) {
  struct archive* a = archive_write_new();
  archive_write_add_filter_gzip(a);
  archive_write_set_format_pax_restricted(a);
  bool ok = archive_write_open_filename(a, file.c_str()) == ARCHIVE_OK;
  for (const Stored& f : files) {
    struct archive_entry* e = archive_entry_new();
    archive_entry_set_pathname(e, f.name.c_str());
    const bool folder = f.name.back() == '/';
    archive_entry_set_filetype(e, folder ? AE_IFDIR : AE_IFREG);
    archive_entry_set_perm(e, 0755);
    archive_entry_set_size(e, folder ? 0 : la_int64_t(f.data.size()));
    ok = ok && archive_write_header(a, e) == ARCHIVE_OK;
    if (ok && !folder) ok = archive_write_data(a, f.data.data(), f.data.size()) == la_ssize_t(f.data.size());
    archive_entry_free(e);
  }
  ok = archive_write_close(a) == ARCHIVE_OK && ok;
  archive_write_free(a);
  return ok;
}
#endif

}  // namespace

int main() {
  const fs::path base = fs::temp_directory_path() / "coreoflight_portable_zip_test";
  std::error_code ec;
  fs::remove_all(base, ec);
  fs::create_directories(base);

  // The portable launcher's package (tools/package_installer.ps1): the exe, portable.txt next to it
  // and the fonts; the folder entry is skipped, not an error.
  {
    const fs::path zip = base / "CoreOfLightPortable-0.5.0-beta.4.zip";
    Write(zip, StoredZip({{"portable.txt", ""},
                          {"coreoflight.exe", "exe bytes"},
                          {"fonts/", ""},
                          {"fonts/NotoSans-Regular.ttf", "font bytes"}}));
    std::vector<ZipFile> files;
    std::string error;
    CHECK(ReadZipFiles(zip, files, false, error));
    CHECK(files.size() == 3);
    CHECK(error.empty());
    bool exe = false, marker = false, font = false;
    for (const ZipFile& f : files) {
      exe |= f.path == fs::path("coreoflight.exe") && Text(f.data) == "exe bytes";
      marker |= f.path == fs::path("portable.txt") && f.data.empty();
      font |= f.path == fs::path("fonts") / "NotoSans-Regular.ttf" && Text(f.data) == "font bytes";
    }
    CHECK(exe && marker && font);
  }

  // A member above the target folder is refused, with nothing handed back.
  {
    const fs::path zip = base / "unsafe.zip";
    Write(zip, StoredZip({{"coreoflight.exe", "exe bytes"}, {"../escape.txt", "no"}}));
    std::vector<ZipFile> files;
    std::string error;
    CHECK(!ReadZipFiles(zip, files, false, error));
    CHECK(error.empty() == false);
    CHECK(files.empty());
  }

  // An absolute member is refused the same way.
  {
    const fs::path zip = base / "absolute.zip";
    Write(zip, StoredZip({{"/etc/passwd", "no"}}));
    std::vector<ZipFile> files;
    std::string error;
    CHECK(!ReadZipFiles(zip, files, false, error));
  }

  // A wrong checksum is a damaged package; the German text is the same failure.
  {
    const fs::path zip = base / "damaged.zip";
    Write(zip, StoredZip({{"coreoflight.exe", "exe bytes"}}, /*sabotage_crc=*/true));
    std::vector<ZipFile> files;
    std::string error;
    CHECK(!ReadZipFiles(zip, files, true, error));
    CHECK(error.empty() == false);
  }

  // Not a ZIP at all.
  {
    const fs::path zip = base / "text.zip";
    Write(zip, "this is not a zip archive, just some text");
    std::vector<ZipFile> files;
    std::string error;
    CHECK(!ReadZipFiles(zip, files, false, error));
  }

  // The whole update from the portable ZIP, and one whose second file is damaged.
  {
    const std::vector<Stored> package = {
        {"portable.txt", ""}, {"coreoflight.exe", "new exe"}, {"fonts/NotoSans-Regular.ttf", "font bytes"}};
    const fs::path zip = base / "update.zip", damaged = base / "update_damaged.zip";
    Write(zip, StoredZip(package));
    Write(damaged, StoredZip(package, /*sabotage_crc=*/true));
    const fs::path dir = OldLauncher(base / "zip_launcher", "coreoflight.exe");
    std::string error;
    CHECK(!ApplyPortableUpdate(damaged, dir, "coreoflight.exe", false, error));
    CHECK(!error.empty());
    CheckUntouched(dir, "coreoflight.exe");
    error.clear();
    CHECK(ApplyPortableUpdate(zip, dir, "coreoflight.exe", false, error));
    CHECK(error.empty());
    CheckUpdated(dir, "coreoflight.exe", "new exe");
  }

#ifdef _WIN32
  // An antivirus program takes the new exe away right after it is in place: everything from before is back (#225).
  {
    const fs::path zip = base / "taken.zip";
    Write(zip, StoredZip({{"portable.txt", ""}, {"coreoflight.exe", "new exe"}, {"fonts/NotoSans-Regular.ttf", "font bytes"}}));
    const fs::path dir = OldLauncher(base / "taken_launcher", "coreoflight.exe");
    std::thread antivirus([exe = dir / "coreoflight.exe"] {
      for (int i = 0; i < 500; ++i) {
        std::error_code ec;
        if (ReadBack(exe) == "new exe" && fs::remove(exe, ec)) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
    });
    std::string error;
    CHECK(!ApplyPortableUpdate(zip, dir, "coreoflight.exe", false, error));
    antivirus.join();
    CHECK(!error.empty());
    CheckUntouched(dir, "coreoflight.exe");
  }
#endif

#ifndef _WIN32
  // The same from the Linux tarball (#253: every one was refused as damaged). An exe larger than any read buffer, an
  // empty file, and the package cut off in the middle.
  {
    const std::string root = "coreoflight-linux-amd64-release/";
    std::string new_exe;
    for (int i = 0; i < 300000; ++i) new_exe += char(i * 7 + i / 251);
    const fs::path tar = base / "CoreOfLight-linux-amd64.tar.gz", cut = base / "cut.tar.gz", bare = base / "bare.tar.gz";
    CHECK(PackageTar(tar, {{root, ""},
                           {root + "LICENSE", ""},
                           {root + "coreoflight", new_exe},
                           {root + "fonts/", ""},
                           {root + "fonts/NotoSans-Regular.ttf", "font bytes"},
                           {root + "libSDL3.so.0", "library"},
                           {root + "coop/", ""},
                           {root + "coop/skylanders_coop", "the co-op add-on"}}));
    const std::string whole = ReadBack(tar);
    Write(cut, whole.substr(0, whole.size() / 2));
    CHECK(PackageTar(bare, {{root, ""}, {root + "LICENSE", "text"}}));
    const fs::path dir = OldLauncher(base / "tar_launcher", "coreoflight");
    std::string error;
    CHECK(!ApplyPortableUpdate(cut, dir, "coreoflight", false, error));
    CHECK(!error.empty());
    CheckUntouched(dir, "coreoflight");
    error.clear();
    CHECK(!ApplyPortableUpdate(bare, dir, "coreoflight", false, error));  // no launcher in it
    CHECK(!error.empty());
    CheckUntouched(dir, "coreoflight");
    error.clear();
    CHECK(ApplyPortableUpdate(tar, dir, "coreoflight", false, error));
    CHECK(error.empty());
    CHECK(fs::exists(dir / "LICENSE") && fs::file_size(dir / "LICENSE") == 0);
    CHECK(ReadBack(dir / "libSDL3.so.0") == "library");
    CHECK((fs::status(dir / "coreoflight").permissions() & fs::perms::owner_exec) != fs::perms::none);
    CHECK((fs::status(dir / "coop" / "skylanders_coop").permissions() & fs::perms::owner_exec) != fs::perms::none);
    CheckUpdated(dir, "coreoflight", new_exe);

    // The next package among files of the player's: a backup they made of the launcher, and a file the package has only
    // now. Both stay; what the first package brought goes.
    const fs::path next = base / "next.tar.gz";
    CHECK(PackageTar(next, {{root, ""},
                            {root + "coreoflight", "newer exe"},
                            {root + "fonts/", ""},
                            {root + "fonts/NotoSans-Regular.ttf", "newer font"},
                            {root + "README.md", "the launcher's"}}));
    Write(dir / "coreoflight.old", "my backup");
    Write(dir / "README.md", "my readme");
    CHECK(ApplyPortableUpdate(next, dir, "coreoflight", false, error));
    CHECK(ReadBack(dir / "coreoflight") == "newer exe");
    CHECK(ReadBack(dir / "coreoflight.old") == "my backup");
    CHECK(!fs::exists(dir / "coreoflight.old2"));
    CHECK(ReadBack(dir / "README.md") == "the launcher's");
    CHECK(ReadBack(dir / "README.md.old") == "my readme");
    CHECK(!fs::exists(dir / "fonts" / "NotoSans-Regular.ttf.old"));
    // And once more: the README is the launcher's now.
    CHECK(ApplyPortableUpdate(next, dir, "coreoflight", false, error));
    CHECK(ReadBack(dir / "README.md.old") == "my readme");
    CHECK(!fs::exists(dir / "README.md.old2"));
    CHECK(!AnyNew(dir));
  }
#endif

  fs::remove_all(base, ec);
  if (g_failures == 0) std::printf("portable_zip: all tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
