#include "package_list.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <unordered_map>

namespace coreoflight {
namespace {

constexpr size_t kHead = 0x800;
constexpr uint32_t kStringPool = 1;      // section 1, as a pointer's top 5 bits
constexpr uint32_t kOffsetMask = 0x07FFFFFF;
constexpr size_t kListAt = 0x1C;         // the igStringRefList
constexpr size_t kArrayAt = 0x34;        // its string pointers
constexpr size_t kNameListSize = 0x20;   // the igNameList: 0x18 bytes, its name pointer and hash

uint32_t Be32(const std::vector<uint8_t>& d, size_t at) {
  if (at + 4 > d.size()) return 0;
  return uint32_t(d[at]) << 24 | uint32_t(d[at + 1]) << 16 | uint32_t(d[at + 2]) << 8 | uint32_t(d[at + 3]);
}

void Put32(std::vector<uint8_t>& d, size_t at, uint32_t v) {
  d[at] = uint8_t(v >> 24);
  d[at + 1] = uint8_t(v >> 16);
  d[at + 2] = uint8_t(v >> 8);
  d[at + 3] = uint8_t(v);
}

void Append32(std::vector<uint8_t>& d, uint32_t v) {
  d.resize(d.size() + 4);
  Put32(d, d.size() - 4, v);
}

struct Record {
  std::string tag;
  uint32_t count = 0;
  std::vector<uint8_t> data;  // with the padding to the record's end
};

struct Section {
  uint32_t name = 0, align = 0;
  std::vector<uint8_t> data;
};

struct Doc {
  std::vector<uint8_t> head;
  uint32_t fix_name = 0, fix_align = 0;
  std::vector<Record> records;
  std::vector<Section> sections;

  Record* Find(const char* tag) {
    for (Record& r : records) {
      if (r.tag == tag) return &r;
    }
    return nullptr;
  }
};

std::optional<Doc> Parse(const std::vector<uint8_t>& b) {
  if (b.size() < kHead || std::memcmp(b.data(), "IGZ\x01", 4) != 0) return std::nullopt;
  struct Desc {
    uint32_t name, off, len, align;
  };
  std::vector<Desc> descs;
  for (size_t at = 0x14; at + 16 <= kHead; at += 16) {
    const Desc d{Be32(b, at), Be32(b, at + 4), Be32(b, at + 8), Be32(b, at + 12)};
    if (!d.off) break;
    if (uint64_t(d.off) + d.len > b.size()) return std::nullopt;
    descs.push_back(d);
  }
  if (descs.size() < 2 || descs[0].off != kHead) return std::nullopt;
  Doc doc;
  doc.head.assign(b.begin(), b.begin() + kHead);
  doc.fix_name = descs[0].name;
  doc.fix_align = descs[0].align;
  size_t p = kHead;
  const size_t fix_end = kHead + descs[0].len;
  for (uint32_t n = Be32(b, 0x10); n--;) {
    if (p + 16 > fix_end) return std::nullopt;
    Record r;
    r.tag.assign(reinterpret_cast<const char*>(b.data() + p), 4);
    std::reverse(r.tag.begin(), r.tag.end());
    r.count = Be32(b, p + 4);
    const uint32_t length = Be32(b, p + 8), start = Be32(b, p + 12);
    if (length < 16 || start < 16 || start > length || p + length > fix_end) return std::nullopt;
    r.data.assign(b.begin() + ptrdiff_t(p + start), b.begin() + ptrdiff_t(p + length));
    doc.records.push_back(std::move(r));
    p += length;
  }
  for (size_t k = 1; k < descs.size(); ++k) {
    doc.sections.push_back({descs[k].name, descs[k].align,
                            std::vector<uint8_t>(b.begin() + descs[k].off, b.begin() + descs[k].off + descs[k].len)});
  }
  return doc;
}

std::vector<uint8_t> Serialize(const Doc& doc) {
  std::vector<uint8_t> out(doc.head);
  std::vector<uint8_t> fix;
  for (const Record& r : doc.records) {
    size_t start = 16;
    // These three start at an 8-byte boundary of the file.
    if ((r.tag == "EXNM" || r.tag == "EXID" || r.tag == "TMHN") && (kHead + fix.size() + start) % 8) start += 4;
    const size_t at = fix.size(), length = (start + r.data.size() + 3) & ~size_t(3);
    fix.resize(at + length, 0);
    std::string tag = r.tag;
    std::reverse(tag.begin(), tag.end());
    std::memcpy(fix.data() + at, tag.data(), 4);
    Put32(fix, at + 4, r.count);
    Put32(fix, at + 8, uint32_t(length));
    Put32(fix, at + 12, uint32_t(start));
    std::copy(r.data.begin(), r.data.end(), fix.begin() + ptrdiff_t(at + start));
  }
  out.insert(out.end(), fix.begin(), fix.end());
  size_t desc = 0x14;
  const auto describe = [&](uint32_t name, size_t off, size_t len, uint32_t align) {
    Put32(out, desc, name);
    Put32(out, desc + 4, uint32_t(off));
    Put32(out, desc + 8, uint32_t(len));
    Put32(out, desc + 12, align);
    desc += 16;
  };
  describe(doc.fix_name, kHead, fix.size(), doc.fix_align);
  for (const Section& s : doc.sections) {
    describe(s.name, out.size(), s.data.size(), s.align);
    out.insert(out.end(), s.data.begin(), s.data.end());
  }
  Put32(out, 0x10, uint32_t(doc.records.size()));
  return out;
}

std::vector<uint32_t> Unpack(const std::vector<uint8_t>& data, uint32_t count) {
  std::vector<uint32_t> out;
  uint32_t position = 0;
  size_t nibble = 0;
  const auto next = [&]() -> int {
    if (nibble / 2 >= data.size()) return -1;
    const uint8_t byte = data[nibble / 2];
    return (nibble++ % 2) ? byte >> 4 : byte & 0xF;
  };
  while (out.size() < count) {
    uint32_t value = 0;
    int shift = 0, n = 0;
    do {
      n = next();
      if (n < 0 || shift > 27) return out;
      value |= uint32_t(n & 7) << shift;
      shift += 3;
    } while (n & 8);
    position += value * 4;
    out.push_back(position);
  }
  return out;
}

// Increasing positions, each a multiple of 4; padded to 4 bytes.
std::vector<uint8_t> Pack(const std::vector<uint32_t>& positions) {
  std::vector<uint8_t> nibbles;
  uint32_t last = 0;
  for (uint32_t p : positions) {
    uint32_t d = (p - last) / 4;
    last = p;
    for (;;) {
      const uint8_t n = d & 7;
      d >>= 3;
      nibbles.push_back(d ? uint8_t(n | 8) : n);
      if (!d) break;
    }
  }
  if (nibbles.size() % 2) nibbles.push_back(0);
  std::vector<uint8_t> out;
  for (size_t i = 0; i < nibbles.size(); i += 2) out.push_back(uint8_t(nibbles[i] | nibbles[i + 1] << 4));
  while (out.size() % 4) out.push_back(0);
  return out;
}

std::vector<std::string> Strings(const std::vector<uint8_t>& data) {
  std::vector<std::string> out;
  size_t at = 0;
  while (at < data.size()) {
    size_t end = at;
    while (end < data.size() && data[end]) ++end;
    if (end > at) out.emplace_back(reinterpret_cast<const char*>(data.data() + at), end - at);
    at = end + 1;
  }
  return out;
}

// The position lists a package list of `count` strings has (see the header): the objects, the string pointers, the
// object pointers.
std::vector<uint32_t> ObjectsAt(uint32_t names_at) { return {0, uint32_t(kListAt), names_at}; }
std::vector<uint32_t> StringsAt(uint32_t count, uint32_t names_at) {
  std::vector<uint32_t> out;
  for (uint32_t i = 0; i < count; ++i) out.push_back(uint32_t(kArrayAt) + 4 * i);
  out.push_back(names_at + 0x18);
  return out;
}
std::vector<uint32_t> PointersAt(uint32_t names_at) { return {0x14, 0x18, 0x30, names_at + 0x14}; }

// The layout checked: the three types, the two sections, the objects where the header says, and records matching.
struct Layout {
  Doc doc;
  uint32_t count = 0, names_at = 0;
};

std::optional<Layout> Check(const std::vector<uint8_t>& igz) {
  auto doc = Parse(igz);
  if (!doc || doc->sections.size() != 2) return std::nullopt;
  Record* tmet = doc->Find("TMET");
  Record *rvtb = doc->Find("RVTB"), *rstr = doc->Find("RSTR"), *rofs = doc->Find("ROFS"), *onam = doc->Find("ONAM");
  if (!tmet || !rvtb || !rstr || !rofs || !onam) return std::nullopt;
  const std::vector<std::string> types = Strings(tmet->data);
  if (tmet->count != 3 || types.size() < 3 || types[0] != "igObjectList" || types[1] != "igStringRefList" ||
      types[2] != "igNameList") {
    return std::nullopt;
  }
  const std::vector<uint8_t>& s0 = doc->sections[0].data;
  const uint32_t count = Be32(s0, kListAt + 8);
  const uint32_t names_at = uint32_t(kArrayAt) + 4 * count;
  if (count % 2 || count > 0x100000 || s0.size() != size_t(names_at) + kNameListSize) return std::nullopt;
  if (Be32(s0, 0) != 0 || Be32(s0, 0x18) != kListAt || Be32(s0, kListAt) != 1 || Be32(s0, kListAt + 0xC) != count ||
      (Be32(s0, kListAt + 0x10) & 0x00FFFFFF) != 4 * count || Be32(s0, kListAt + 0x14) != kArrayAt ||
      Be32(s0, names_at) != 2 || Be32(s0, names_at + 0x14) != names_at + 0x18 || Be32(onam->data, 0) != names_at) {
    return std::nullopt;
  }
  if (rvtb->count != 3 || Unpack(rvtb->data, 3) != ObjectsAt(names_at) || rstr->count != count + 1 ||
      Unpack(rstr->data, count + 1) != StringsAt(count, names_at) || rofs->count != 4 ||
      Unpack(rofs->data, 4) != PointersAt(names_at)) {
    return std::nullopt;
  }
  return Layout{std::move(*doc), count, names_at};
}

std::optional<std::string> StringAt(const Doc& doc, uint32_t pointer) {
  if (pointer >> 27 != kStringPool) return std::nullopt;
  const std::vector<uint8_t>& s1 = doc.sections[1].data;
  const size_t at = pointer & kOffsetMask;
  if (at >= s1.size()) return std::nullopt;
  size_t end = at;
  while (end < s1.size() && s1[end]) ++end;
  if (end == s1.size()) return std::nullopt;
  return std::string(reinterpret_cast<const char*>(s1.data() + at), end - at);
}

std::string Lower(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  }
  return s;
}

std::string Key(const std::pair<std::string, std::string>& p) { return Lower(p.first) + '\n' + Lower(p.second); }

}  // namespace

std::optional<PackagePairs> ReadPackageList(const std::vector<uint8_t>& igz) {
  auto layout = Check(igz);
  if (!layout) return std::nullopt;
  const std::vector<uint8_t>& s0 = layout->doc.sections[0].data;
  PackagePairs out;
  for (uint32_t i = 0; i < layout->count; i += 2) {
    auto kind = StringAt(layout->doc, Be32(s0, kArrayAt + 4 * i));
    auto path = StringAt(layout->doc, Be32(s0, kArrayAt + 4 * (i + 1)));
    if (!kind || !path) return std::nullopt;
    out.push_back({std::move(*kind), std::move(*path)});
  }
  return out;
}

std::optional<std::vector<uint8_t>> WritePackageList(const std::vector<uint8_t>& base, const PackagePairs& pairs) {
  auto layout = Check(base);
  if (!layout) return std::nullopt;
  Doc& doc = layout->doc;
  const std::vector<uint8_t> old = doc.sections[0].data;
  const uint32_t old_names = layout->names_at;
  auto name = StringAt(doc, Be32(old, old_names + 0x18));
  if (!name) return std::nullopt;
  // The strings in the order they are first used, each from an even offset; the list's name last.
  std::vector<uint8_t> strings;
  std::unordered_map<std::string, uint32_t> where;
  const auto add = [&](const std::string& s) {
    auto it = where.find(s);
    if (it != where.end()) return it->second;
    if (strings.size() % 2) strings.push_back(0);
    const uint32_t pointer = kStringPool << 27 | uint32_t(strings.size());
    where.emplace(s, pointer);
    strings.insert(strings.end(), s.begin(), s.end());
    strings.push_back(0);
    return pointer;
  };
  const uint32_t count = uint32_t(pairs.size() * 2);
  const uint32_t names_at = uint32_t(kArrayAt) + 4 * count;
  std::vector<uint8_t> s0(old.begin(), old.begin() + kArrayAt);
  Put32(s0, kListAt + 8, count);
  Put32(s0, kListAt + 0xC, count);
  Put32(s0, kListAt + 0x10, (Be32(old, kListAt + 0x10) & 0xFF000000) | 4 * count);
  for (const auto& [kind, path] : pairs) {
    Append32(s0, add(kind));
    Append32(s0, add(path));
  }
  s0.insert(s0.end(), old.begin() + old_names, old.begin() + old_names + 0x18);
  Put32(s0, names_at + 0x14, names_at + 0x18);
  Append32(s0, add(*name));
  Append32(s0, Be32(old, old_names + 0x1C));
  doc.sections[0].data = std::move(s0);
  doc.sections[1].data = std::move(strings);
  Record *rvtb = doc.Find("RVTB"), *rstr = doc.Find("RSTR"), *rofs = doc.Find("ROFS"), *onam = doc.Find("ONAM");
  rvtb->data = Pack(ObjectsAt(names_at));
  rstr->count = count + 1;
  rstr->data = Pack(StringsAt(count, names_at));
  rofs->data = Pack(PointersAt(names_at));
  Put32(onam->data, 0, names_at);
  return Serialize(doc);
}

PackagePairs MergePackageLists(const PackagePairs& backbone, const PackagePairs& other) {
  std::unordered_map<std::string, size_t> at;
  for (size_t i = 0; i < backbone.size(); ++i) at.emplace(Key(backbone[i]), i);
  // What `other` adds, by the backbone pair it follows (index + 1; 0 = the start).
  std::vector<PackagePairs> after(backbone.size() + 1);
  size_t anchor = 0;
  std::set<std::string> added;
  for (const auto& p : other) {
    const std::string key = Key(p);
    auto it = at.find(key);
    if (it != at.end()) {
      anchor = it->second + 1;
    } else if (added.insert(key).second) {
      after[anchor].push_back(p);
    }
  }
  PackagePairs out(after[0]);
  for (size_t i = 0; i < backbone.size(); ++i) {
    out.push_back(backbone[i]);
    out.insert(out.end(), after[i + 1].begin(), after[i + 1].end());
  }
  return out;
}

bool PackageListHasAll(const PackagePairs& list, const PackagePairs& wanted) {
  std::set<std::string> have;
  for (const auto& p : list) have.insert(Key(p));
  return std::all_of(wanted.begin(), wanted.end(), [&](const auto& p) { return have.count(Key(p)) > 0; });
}

}  // namespace coreoflight
