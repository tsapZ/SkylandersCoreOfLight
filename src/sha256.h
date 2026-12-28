#pragma once

// SHA-256 of data that comes piece by piece (Windows' CNG, OpenSSL on Linux): the disc import hashes what it writes,
// "Check game files" what is there.

#include <cstddef>
#include <string>

namespace coreoflight {

class Sha256 {
 public:
  Sha256();
  ~Sha256();
  Sha256(const Sha256&) = delete;
  Sha256& operator=(const Sha256&) = delete;

  void Add(const void* data, size_t size);
  // Lower-case hex, once, at the end; empty when the system's hashing failed.
  std::string Hex();

 private:
  void* algorithm_ = nullptr;
  void* hash_ = nullptr;
  bool ok_ = false;
};

}  // namespace coreoflight
