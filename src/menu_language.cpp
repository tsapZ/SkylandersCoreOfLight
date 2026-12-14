#include "menu_language.h"

#include <atomic>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <unordered_map>

#include "lang_files.h"
#include "platform.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace coreoflight {
namespace {

// A file's translation of one English text: its msgid_plural (empty for an ordinary text) and forms.
struct Translation {
  std::string english_plural;
  std::vector<std::string> forms;
};

// Looks a table up by the caller's const char* without building a std::string each call.
struct TextHash {
  using is_transparent = void;
  size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
};
using Table = std::unordered_map<std::string, Translation, TextHash, std::equal_to<>>;

struct Loaded {
  std::vector<MenuLanguage> languages;  // [0] English, [1] German, then the files
  // One table per language (empty for English and German), English -> its translation; never
  // changed after the first use, so the strings Tr returns stay put.
  std::vector<Table> tables;
};

const Loaded& Languages() {
  static const Loaded loaded = [] {
    Loaded l;
    l.languages.push_back({"en", "english", "English", {"en"}, '.', "yyyy-mm-dd"});
    l.languages.push_back({"de", "german", "Deutsch", {"de"}, ',', "dd.mm.yyyy"});
    l.tables.resize(2);
    for (size_t i = 0; i < kLangFileCount; ++i) {
      LanguageFile file;
      std::string error;
      const std::string_view text(reinterpret_cast<const char*>(kLangFiles[i].data), kLangFiles[i].size);
      // A broken file is a build mistake (tests/menu_language_test.cpp reads every file); the
      // launcher still starts, without that language.
      if (!ParseLanguageFile(text, file, error)) {
        std::fprintf(stderr, "lang/%s: %s\n", kLangFiles[i].name, error.c_str());
        continue;
      }
      l.languages.push_back(file.language);
      auto& table = l.tables.emplace_back();
      for (LanguageEntry& e : file.entries) {
        table.emplace(std::move(e.english), Translation{std::move(e.english_plural), std::move(e.forms)});
      }
    }
    return l;
  }();
  return loaded;
}

std::atomic<size_t> g_current{0};

bool MatchesLocale(const MenuLanguage& language, const std::string& tag) {
  for (const std::string& locale : language.locales) {
    if (tag == locale || (tag.size() > locale.size() && tag.compare(0, locale.size(), locale) == 0 &&
                          (tag[locale.size()] == '-' || tag[locale.size()] == '_'))) {
      return true;
    }
  }
  return false;
}

size_t IndexFor(const std::string& setting) {
  const Loaded& l = Languages();
  for (size_t i = 0; i < l.languages.size(); ++i) {
    if (l.languages[i].setting == setting) return i;
  }
  // "auto" (or a language this build doesn't have): the system's, else English.
  const std::string tag = OsLanguageTag();
  for (size_t i = 0; i < l.languages.size(); ++i) {
    if (MatchesLocale(l.languages[i], tag)) return i;
  }
  return 0;
}

// The current file language's translation of an English text, or null.
const Translation* Lookup(const char* en) {
  const size_t index = g_current.load(std::memory_order_relaxed);
  if (index < 2) return nullptr;
  const Table& table = Languages().tables[index];
  const auto it = table.find(std::string_view(en));
  return it == table.end() ? nullptr : &it->second;
}

// gettext's plural expressions: C's operators on the number n, as Plural-Forms writes them.
class PluralParser {
 public:
  PluralParser(std::string_view s, unsigned long long n) : s_(s), n_(n) {}
  bool Run(unsigned long long& out) {
    out = Ternary();
    Space();
    return ok_ && pos_ == s_.size();
  }

 private:
  void Space() {
    while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) ++pos_;
  }
  bool Take(std::string_view token) {
    Space();
    if (s_.substr(pos_, token.size()) != token) return false;
    // "<" must not take the start of "<=", "!" not the start of "!=", "=" never stands alone
    if (token.size() == 1 && pos_ + 1 < s_.size() && s_[pos_ + 1] == '=' && std::strchr("<>!", token[0])) return false;
    pos_ += token.size();
    return true;
  }
  unsigned long long Ternary() {
    const unsigned long long c = Or();
    if (!Take("?")) return c;
    const unsigned long long a = Ternary();
    if (!Take(":")) ok_ = false;
    const unsigned long long b = Ternary();
    return c ? a : b;
  }
  unsigned long long Or() {
    unsigned long long v = And();
    while (Take("||")) v = (And() || v) ? 1 : 0;
    return v;
  }
  unsigned long long And() {
    unsigned long long v = Equal();
    while (Take("&&")) v = (Equal() && v) ? 1 : 0;
    return v;
  }
  unsigned long long Equal() {
    unsigned long long v = Compare();
    while (true) {
      if (Take("==")) v = v == Compare();
      else if (Take("!=")) v = v != Compare();
      else return v;
    }
  }
  unsigned long long Compare() {
    unsigned long long v = Add();
    while (true) {
      if (Take("<=")) v = v <= Add();
      else if (Take(">=")) v = v >= Add();
      else if (Take("<")) v = v < Add();
      else if (Take(">")) v = v > Add();
      else return v;
    }
  }
  unsigned long long Add() {
    unsigned long long v = Multiply();
    while (true) {
      if (Take("+")) v += Multiply();
      else if (Take("-")) v -= Multiply();
      else return v;
    }
  }
  unsigned long long Multiply() {
    unsigned long long v = Unary();
    while (true) {
      const bool mul = Take("*"), div = !mul && Take("/"), mod = !mul && !div && Take("%");
      if (!mul && !div && !mod) return v;
      const unsigned long long r = Unary();
      if (mul) v *= r;
      else if (r == 0) ok_ = false;
      else v = div ? v / r : v % r;
    }
  }
  unsigned long long Unary() {
    if (Take("!")) return Unary() ? 0 : 1;
    return Primary();
  }
  unsigned long long Primary() {
    Space();
    if (Take("(")) {
      const unsigned long long v = Ternary();
      if (!Take(")")) ok_ = false;
      return v;
    }
    if (pos_ < s_.size() && s_[pos_] == 'n') {
      ++pos_;
      return n_;
    }
    if (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) {
      unsigned long long v = 0;
      while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) v = v * 10 + unsigned(s_[pos_++] - '0');
      return v;
    }
    ok_ = false;
    return 0;
  }

  std::string_view s_;
  unsigned long long n_;
  size_t pos_ = 0;
  bool ok_ = true;
};

// A quoted PO string ("..." with \n, \t, \r, \", \\), appended to out; false when it isn't one.
bool AppendQuoted(std::string_view s, std::string& out) {
  if (s.size() < 2 || s.front() != '"' || s.back() != '"') return false;
  for (size_t i = 1; i + 1 < s.size(); ++i) {
    const char c = s[i];
    if (c == '"') return false;
    if (c != '\\') {
      out += c;
      continue;
    }
    if (++i + 1 >= s.size()) return false;
    switch (s[i]) {
      case 'n': out += '\n'; break;
      case 't': out += '\t'; break;
      case 'r': out += '\r'; break;
      case '"': out += '"'; break;
      case '\\': out += '\\'; break;
      default: return false;
    }
  }
  return true;
}

std::string_view Trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

// The header's "Plural-Forms: nplurals=3; plural=(...);" into the language.
bool ReadPluralForms(std::string_view value, MenuLanguage& language) {
  const size_t np = value.find("nplurals="), pl = value.find("plural=", np == std::string_view::npos ? 0 : np + 9);
  if (np == std::string_view::npos || pl == std::string_view::npos) return false;
  language.plurals = std::atoi(std::string(value.substr(np + 9)).c_str());
  std::string_view expression = value.substr(pl + 7);
  if (const size_t semi = expression.rfind(';'); semi != std::string_view::npos) expression = expression.substr(0, semi);
  language.plural = std::string(Trim(expression));
  return language.plurals >= 1 && language.plurals <= 6 && PluralIndex(language.plural, 1) >= 0;
}

bool ReadHeader(const std::string& text, MenuLanguage& language, std::string& error) {
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string_view line(text.data() + start, end - start);
    start = end + 1;
    const size_t colon = line.find(':');
    if (colon == std::string_view::npos) continue;
    const std::string_view key = Trim(line.substr(0, colon)), value = Trim(line.substr(colon + 1));
    if (key == "Language") {
      language.code = std::string(value);
    } else if (key == "Plural-Forms") {
      if (!ReadPluralForms(value, language)) {
        error = "Plural-Forms is broken (nplurals=2; plural=(n != 1);)";
        return false;
      }
    } else if (key == "X-Menu-Setting") {
      language.setting = std::string(value);
    } else if (key == "X-Menu-Name") {
      language.name = std::string(value);
    } else if (key == "X-Menu-Locales") {
      std::string_view r = value;
      while (!r.empty()) {
        const size_t sp = r.find(' ');
        if (sp != 0) language.locales.emplace_back(r.substr(0, sp));
        r = sp == std::string_view::npos ? std::string_view() : r.substr(sp + 1);
      }
    } else if (key == "X-Menu-Decimal") {
      if (value != "." && value != ",") {
        error = "X-Menu-Decimal is . or ,";
        return false;
      }
      language.decimal = value[0];
    } else if (key == "X-Menu-Date") {
      if (value.size() != 10 || value.find("dd") == std::string_view::npos ||
          value.find("mm") == std::string_view::npos || value.find("yyyy") == std::string_view::npos) {
        error = "X-Menu-Date is like dd/mm/yyyy";
        return false;
      }
      language.date = std::string(value);
    }
  }
  return true;
}

// What printf takes from a text: its conversions in order and how many "%%" it prints.
struct FormatShape {
  std::vector<std::string> conversions;
  int percent_signs = 0;
  bool valid = false;

  explicit FormatShape(std::string_view text) { valid = FormatPlaceholders(text, conversions, &percent_signs); }
  // A translation may move a "%%" ("50 %" / "%50"): it takes no argument. Everything else stays.
  bool Fits(const FormatShape& english) const {
    return valid && english.valid && conversions == english.conversions && percent_signs == english.percent_signs;
  }
};

}  // namespace

bool FormatPlaceholders(std::string_view text, std::vector<std::string>& conversions, int* percent_signs) {
  conversions.clear();
  if (percent_signs) *percent_signs = 0;
  // The character at k, or '\0' past the end (which no set below contains).
  const auto at = [&](size_t k) { return k < text.size() ? text[k] : '\0'; };
  const auto in = [](char c, const char* set) { return c != '\0' && std::strchr(set, c) != nullptr; };
  // A width or a precision: '*' or digits.
  const auto skip_count = [&](size_t& k) {
    if (at(k) == '*') {
      ++k;
      return;
    }
    while (std::isdigit(static_cast<unsigned char>(at(k)))) ++k;
  };
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '%') continue;
    size_t j = i + 1;
    if (at(j) == '%') {
      if (percent_signs) ++*percent_signs;
      i = j;
      continue;
    }
    // printf's grammar: %[flags][width][.precision][length]conversion
    while (in(at(j), "-+ #0")) ++j;
    skip_count(j);
    if (at(j) == '$') return false;  // positional (%1$s): MSVC's printf doesn't take it
    if (at(j) == '.') skip_count(++j);
    // length: hh, h, ll, l, L, z, j, t (not MSVC's I, I32, I64 or w)
    if ((at(j) == 'h' || at(j) == 'l') && at(j + 1) == at(j)) {
      j += 2;
    } else if (in(at(j), "hlLzjt")) {
      ++j;
    }
    // no %n (it writes to memory), no %S / %C (wide on Windows), nothing unknown, no '%' at the end
    if (!in(at(j), "diouxXeEfFgGaAcsp")) return false;
    conversions.emplace_back(text.substr(i, j - i + 1));
    i = j;
  }
  return true;
}

int PluralIndex(std::string_view expression, unsigned long long n) {
  unsigned long long v = 0;
  if (!PluralParser(expression, n).Run(v) || v > 100) return -1;
  return int(v);
}

bool ParseLanguageFile(std::string_view text, LanguageFile& out, std::string& error,
                       std::vector<std::string>* skipped) {
  out = {};
  if (text.size() >= 3 && text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
  // The entry being read; `field` is where a continuation line's text goes.
  struct Entry {
    std::string context, id, id_plural;
    std::map<int, std::string> str;
    bool has_context = false, has_id = false, has_plural = false, fuzzy = false;
    size_t line = 0;
  } entry;
  std::string* field = nullptr;
  bool header_seen = false, flags_fuzzy = false;
  size_t line_no = 0;
  auto fail = [&](size_t line, const std::string& what) {
    error = "line " + std::to_string(line) + ": " + what;
    return false;
  };
  // Ends the entry read so far: the header, a translation, or nothing (untranslated, fuzzy).
  auto finish = [&]() -> bool {
    if (!entry.has_id) return true;
    Entry e = std::move(entry);
    entry = {};
    field = nullptr;
    if (e.str.empty()) return fail(e.line, "msgid without msgstr");
    if (e.id.empty() && !e.has_context) {
      if (header_seen || !out.entries.empty()) return fail(e.line, "the header (msgid \"\") must come first, once");
      header_seen = true;
      std::string header_error;
      if (!ReadHeader(e.str.begin()->second, out.language, header_error)) return fail(e.line, header_error);
      return true;
    }
    if (!header_seen) return fail(e.line, "the header (msgid \"\") must come first");
    const size_t forms = e.has_plural ? size_t(out.language.plurals) : 1;
    LanguageEntry result;
    result.english = e.has_context ? e.context + '\x04' + e.id : e.id;
    result.english_plural = e.id_plural;
    for (size_t i = 0; i < forms; ++i) {
      const auto it = e.str.find(int(i));
      if (it == e.str.end()) {
        return fail(e.line, e.has_plural ? "msgstr[" + std::to_string(i) + "] is missing (Plural-Forms has " +
                                               std::to_string(forms) + ")"
                                         : "msgstr is missing");
      }
      result.forms.push_back(it->second);
    }
    if (e.str.size() > forms || e.str.rbegin()->first >= int(forms)) return fail(e.line, "more msgstr forms than Plural-Forms has");
    for (const LanguageEntry& other : out.entries) {
      if (other.english == result.english) return fail(e.line, "\"" + e.id + "\" is there twice");
    }
    // Not translated yet, or marked fuzzy (the English changed since): the English text stays.
    if (e.fuzzy) return true;
    for (const std::string& f : result.forms) {
      if (f.empty()) return true;
    }
    // Every form reads as printf reads the English text it replaces (a counted text: the singular or
    // the plural); anything else would reach snprintf with arguments it doesn't expect.
    const FormatShape one(e.id), many(e.has_plural ? e.id_plural : e.id);
    for (const std::string& f : result.forms) {
      const FormatShape form(f);
      if (!form.Fits(one) && !form.Fits(many)) {
        if (skipped) skipped->push_back("line " + std::to_string(e.line) + ": placeholders differ from \"" + e.id + "\"");
        return true;
      }
    }
    out.entries.push_back(std::move(result));
    return true;
  };
  while (!text.empty()) {
    const size_t eol = text.find('\n');
    const std::string_view raw = text.substr(0, eol);
    text = eol == std::string_view::npos ? std::string_view() : text.substr(eol + 1);
    ++line_no;
    const std::string_view line = Trim(raw);
    if (line.empty()) {
      field = nullptr;
      continue;
    }
    if (line.front() == '#') {
      // "#, fuzzy, c-format": the flags of the next entry; "#~" an old entry, "#:" "#." notes
      if (line.size() > 1 && line[1] == ',') flags_fuzzy = flags_fuzzy || line.find("fuzzy") != std::string_view::npos;
      continue;
    }
    if (line.front() == '"') {
      if (!field) return fail(line_no, "a text line outside msgid / msgstr");
      if (!AppendQuoted(line, *field)) return fail(line_no, "not one text in double quotes (\\n, \\t, \\\", \\\\)");
      continue;
    }
    const size_t space = line.find_first_of(" \t");
    if (space == std::string_view::npos) return fail(line_no, "a keyword without its text");
    const std::string_view key = line.substr(0, space), rest = Trim(line.substr(space));
    // A new entry starts at msgctxt, or at msgid when no msgctxt came first.
    if (key == "msgctxt" || (key == "msgid" && !(entry.has_context && !entry.has_id))) {
      if (!finish()) return false;
      entry.line = line_no;
      entry.fuzzy = flags_fuzzy;
      flags_fuzzy = false;
    }
    std::string* target = nullptr;
    if (key == "msgctxt") {
      entry.has_context = true;
      target = &entry.context;
    } else if (key == "msgid") {
      entry.has_id = true;
      target = &entry.id;
    } else if (key == "msgid_plural") {
      if (!entry.has_id) return fail(line_no, "msgid_plural before msgid");
      entry.has_plural = true;
      target = &entry.id_plural;
    } else if (key == "msgstr") {
      if (!entry.has_id || entry.has_plural) return fail(line_no, entry.has_plural ? "a counted text needs msgstr[0], msgstr[1], ..." : "msgstr before msgid");
      target = &entry.str[0];
    } else if (key.substr(0, 7) == "msgstr[" && key.back() == ']') {
      if (!entry.has_plural) return fail(line_no, "msgstr[n] without msgid_plural");
      const int index = std::atoi(std::string(key.substr(7)).c_str());
      if (index < 0 || index > 9) return fail(line_no, "msgstr[n] out of range");
      target = &entry.str[index];
    } else {
      return fail(line_no, "unknown keyword (msgctxt, msgid, msgid_plural, msgstr, msgstr[n])");
    }
    if (!AppendQuoted(rest, *target)) return fail(line_no, "not one text in double quotes (\\n, \\t, \\\", \\\\)");
    field = target;
  }
  if (!finish()) return false;
  if (!header_seen) {
    error = "no header (msgid \"\" with Language, Plural-Forms, X-Menu-Setting, X-Menu-Name)";
    return false;
  }
  if (out.language.code.empty() || out.language.setting.empty() || out.language.name.empty()) {
    error = "the header needs Language, X-Menu-Setting and X-Menu-Name";
    return false;
  }
  if (out.language.locales.empty()) out.language.locales.push_back(out.language.code);
  return true;
}

const std::vector<MenuLanguage>& MenuLanguages() { return Languages().languages; }

const MenuLanguage& MenuLanguageFor(const std::string& setting) { return Languages().languages[IndexFor(setting)]; }

void SetMenuLanguage(const std::string& setting) { g_current.store(IndexFor(setting), std::memory_order_relaxed); }

const MenuLanguage& CurrentMenuLanguage() { return Languages().languages[g_current.load(std::memory_order_relaxed)]; }

bool MenuGerman() { return g_current.load(std::memory_order_relaxed) == 1; }

const char* Tr(const char* en, const char* de) {
  if (MenuGerman()) return de;
  const Translation* t = Lookup(en);
  return t && t->english_plural.empty() ? t->forms.front().c_str() : en;
}

std::string Tr(const std::string& en, const std::string& de) { return MenuGerman() ? de : std::string(Tr(en.c_str(), "")); }

const char* TrN(unsigned long long n, const char* one_en, const char* many_en, const char* one_de, const char* many_de) {
  if (MenuGerman()) return n == 1 ? one_de : many_de;
  // The forms were checked against the file's msgid_plural: use them only when that is this call's
  // plural, so a file older than the code can't hand snprintf a form made for other placeholders.
  const Translation* t = Lookup(one_en);
  if (t && t->english_plural == many_en) {
    const int index = PluralIndex(CurrentMenuLanguage().plural, n);
    if (index >= 0 && size_t(index) < t->forms.size()) return t->forms[size_t(index)].c_str();
  }
  return n == 1 ? one_en : many_en;
}

#ifdef _WIN32
std::wstring TrW(const char* en, const char* de) {
  const std::string utf8 = Tr(en, de);
  std::wstring out(utf8.size(), L'\0');
  const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), out.data(), int(out.size()));
  out.resize(n > 0 ? size_t(n) : 0);
  return out;
}
#endif

namespace menu_language_detail {
std::string Format(const char* format, ...) {
  va_list args;
  va_start(args, format);
  va_list again;
  va_copy(again, args);
  const int n = std::vsnprintf(nullptr, 0, format, args);
  va_end(args);
  std::string out(n > 0 ? size_t(n) : 0, '\0');
  if (n > 0) std::vsnprintf(out.data(), out.size() + 1, format, again);
  va_end(again);
  return out;
}
}  // namespace menu_language_detail

std::string MenuDecimal(std::string number) {
  const char point = CurrentMenuLanguage().decimal;
  if (point != '.') {
    for (char& c : number) {
      if (c == '.') c = point;
    }
  }
  return number;
}

std::string MenuDate(int year, int month, int day) {
  std::string out = CurrentMenuLanguage().date;
  char part[8];
  std::snprintf(part, sizeof(part), "%04d", year);
  out.replace(out.find("yyyy"), 4, part);
  std::snprintf(part, sizeof(part), "%02d", month);
  out.replace(out.find("mm"), 2, part);
  std::snprintf(part, sizeof(part), "%02d", day);
  out.replace(out.find("dd"), 2, part);
  return out;
}

}  // namespace coreoflight
