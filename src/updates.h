#pragma once

// Updates from GitHub Releases (#17): the newest release of the launcher's and each game's
// repository (github.com/tsapZ/<repo>), each with its setup as an asset. Asked through the GitHub
// API without an account (60 requests an hour per address), at most every six hours by itself or when the player
// asks (hub settings > "Nach Updates suchen"); the answers are kept in
// %LOCALAPPDATA%\CoreOfLight\releases.txt, so the cards know them right at the start.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace coreoflight {

struct Release {
  std::string repo;     // "SwapForceRecomp"
  std::string version;  // "0.1.0-beta.7" (the tag without its "v")
  std::string asset;    // "SwapForceRecompSetup-0.1.0-beta.7.exe"
  std::string url;      // its browser_download_url
  uint64_t size = 0;    // bytes
  std::string sha256;   // the asset's SHA-256 as GitHub gives it ("digest"), lower-case hex; empty
                        // for a release from before GitHub gave one
};

// Whether a cached release asset belongs to this build's platform and architecture. releases.txt is
// shared, so a launcher on Linux can read a Windows setup and an arm64 machine an amd64 tarball from
// an earlier check; those must never be installed or offered (Core of Light #134).
inline bool AssetFitsThisPlatform(const std::string& asset) {
#ifdef _WIN32
  return asset.ends_with(".exe") || asset.ends_with(".zip");
#else
  return asset.ends_with("-linux-" COREOFLIGHT_LINUX_ARCH ".tar.gz");
#endif
}

// A round goes to the testers a day before everybody else (hub_settings.h test_versions). Its files are called
// <asset_prefix>-test-<version><extension>: a launcher without the switch, and every one from before it, passes them over.
// When the round goes out to all, the same files get their normal names beside them.
inline bool IsTestAsset(const std::string& asset) { return asset.find("-test-") != std::string::npos; }
inline bool AssetIsWanted(const std::string& asset, const std::string& prefix, const std::string& version,
                          const std::string& extension, bool test_versions) {
  if (asset == prefix + "-" + version + extension) return true;
  if (extension.ends_with(".tar.gz") && asset == prefix + extension) return true;
  return test_versions && asset == prefix + "-test-" + version + extension;
}
// The name a test file has here: the normal one, so all that reads a setup's version from its name finds it.
inline std::string WithoutTest(std::string asset) {
  if (const size_t at = asset.find("-test-"); at != std::string::npos) asset.erase(at, 5);
  return asset;
}

// The newest release of tsapZ/<repo> (pre-releases too, drafts not) with an asset named
// <asset_prefix>-<version><extension> (a setup's .exe, the portable launcher's .zip); nullopt
// without network, release or such an asset. The version is the tag without `tag_prefix` ("v";
// tsapZ/3dsrecomp's tags are skylanders-<version>). `answered`, when given, tells apart "GitHub
// answered but has no such asset" (true) from "no answer at all" (false), so an arm64 machine with
// no arm64 release yet doesn't report a network problem. Blocks (a few hundred milliseconds): call
// it from a background thread. `installed`: the version here, which decides whether betas count (version_order.h).
std::optional<Release> FetchLatestRelease(const std::string& repo, const std::string& asset_prefix,
                                          const std::string& extension = ".exe", const std::string& tag_prefix = "v",
                                          bool* answered = nullptr, const std::string& installed = {},
                                          bool test_versions = false);

// The releases kept from the last check, and when it was (Windows file time; 0: never).
std::vector<Release> LoadKnownReleases(uint64_t* checked = nullptr);
void SaveKnownReleases(const std::vector<Release>& releases);
// Whether the last check is older than six hours.
bool UpdateCheckDue();

// The release's page on GitHub: an AppImage can't swap its own files, so it points there.
std::string ReleasePageUrl(const Release& release);

// Downloads `url` into `file` (written as <file>.part, renamed when complete): progress 0..1 into
// `progress` while it runs, stops early when `cancel` becomes true. False on failure or cancel.
// SHA-256 of a file (Windows' CNG), lower-case hex; empty if it can't be read.
std::string FileSha256(const std::filesystem::path& file);

// With `sha256` given (a release's), a download whose bytes don't hash to it is deleted and counts as
// failed: a damaged or swapped file never gets run.
bool DownloadFile(const std::string& url, const std::filesystem::path& file, std::atomic<float>* progress,
                  const std::atomic<bool>* cancel, const std::string& sha256 = {});

// Where downloaded setups go: %TEMP%\CoreOfLight\downloads.
std::filesystem::path DownloadsDir();

// --offline: no releases at all, neither the ones kept nor a check, so nothing gets downloaded or
// installed from GitHub (scripted tests of the launcher: a test once installed two real games).
void SetOffline(bool offline);
bool Offline();

}  // namespace coreoflight
