#include "sha256.h"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#endif

#include <algorithm>
#include <array>
#include <cstdint>

namespace coreoflight {

#ifdef _WIN32
Sha256::Sha256() {
  ok_ = BCryptOpenAlgorithmProvider(&algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptCreateHash(algorithm_, &hash_, nullptr, 0, nullptr, 0, 0) == 0;
}

Sha256::~Sha256() {
  if (hash_) BCryptDestroyHash(hash_);
  if (algorithm_) BCryptCloseAlgorithmProvider(algorithm_, 0);
}

void Sha256::Add(const void* data, size_t size) {
  auto* at = static_cast<PUCHAR>(const_cast<void*>(data));
  while (ok_ && size) {
    const ULONG part = ULONG((std::min)(size, size_t(1) << 30));
    ok_ = BCryptHashData(hash_, at, part, 0) == 0;
    at += part;
    size -= part;
  }
}
#else
Sha256::Sha256() : hash_(EVP_MD_CTX_new()) {
  ok_ = hash_ && EVP_DigestInit_ex(static_cast<EVP_MD_CTX*>(hash_), EVP_sha256(), nullptr) == 1;
}

Sha256::~Sha256() { EVP_MD_CTX_free(static_cast<EVP_MD_CTX*>(hash_)); }

void Sha256::Add(const void* data, size_t size) {
  if (ok_ && size) ok_ = EVP_DigestUpdate(static_cast<EVP_MD_CTX*>(hash_), data, size) == 1;
}
#endif

std::string Sha256::Hex() {
  std::array<uint8_t, 32> digest{};
#ifdef _WIN32
  if (ok_) ok_ = BCryptFinishHash(hash_, digest.data(), ULONG(digest.size()), 0) == 0;
#else
  unsigned int length = 0;
  if (ok_) ok_ = EVP_DigestFinal_ex(static_cast<EVP_MD_CTX*>(hash_), digest.data(), &length) == 1 && length == digest.size();
#endif
  if (!ok_) return {};
  ok_ = false;
  static constexpr char kHex[] = "0123456789abcdef";
  std::string hex;
  hex.reserve(64);
  for (const uint8_t b : digest) {
    hex.push_back(kHex[b >> 4]);
    hex.push_back(kHex[b & 0xF]);
  }
  return hex;
}

}  // namespace coreoflight
