// menu_language.h's tests: every lang/*.po built in parses, keeps every translation (no placeholder
// differs from the English one), and its language can be chosen; the gettext subset the parser
// reads; plural forms; numbers and dates in the chosen language.

#include <cstdio>
#include <set>
#include <string>
#include <string_view>

#include "lang_files.h"
#include "menu_language.h"

using namespace coreoflight;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

static bool Parses(std::string_view text, LanguageFile& file) {
  std::string error;
  return ParseLanguageFile(text, file, error);
}

// A header with the language's lines, then `body`.
static std::string Po(std::string_view body, std::string_view plural = "nplurals=2; plural=(n != 1);") {
  return std::string("# test\nmsgid \"\"\nmsgstr \"\"\n\"Language: xx\\n\"\n\"Plural-Forms: ") + std::string(plural) +
         "\\n\"\n\"X-Menu-Setting: test\\n\"\n\"X-Menu-Name: Test\\n\"\n\"X-Menu-Decimal: ,\\n\"\n"
         "\"X-Menu-Date: dd/mm/yyyy\\n\"\n\n" +
         std::string(body);
}

#define RUSSIAN_PLURAL \
  "(n % 10 == 1 && n % 100 != 11 ? 0 : n % 10 >= 2 && n % 10 <= 4 && (n % 100 < 10 || n % 100 >= 20) ? 1 : 2)"
static constexpr const char* kRussianExpression = RUSSIAN_PLURAL;
static constexpr const char* kRussian = "nplurals=3; plural=" RUSSIAN_PLURAL ";";

int main() {
  // The files built into the launcher.
  std::set<std::string> codes = {"en", "de"}, settings = {"english", "german", "auto"};
  for (size_t i = 0; i < kLangFileCount; ++i) {
    const std::string_view text(reinterpret_cast<const char*>(kLangFiles[i].data), kLangFiles[i].size);
    LanguageFile file;
    std::string error;
    std::vector<std::string> skipped;
    if (!ParseLanguageFile(text, file, error, &skipped)) {
      std::fprintf(stderr, "FAIL lang/%s: %s\n", kLangFiles[i].name, error.c_str());
      ++g_failures;
      continue;
    }
    for (const std::string& s : skipped) {
      std::fprintf(stderr, "FAIL lang/%s: %s\n", kLangFiles[i].name, s.c_str());
      ++g_failures;
    }
    CHECK(codes.insert(file.language.code).second);
    CHECK(settings.insert(file.language.setting).second);
    CHECK(!file.entries.empty());
    CHECK(PluralIndex(file.language.plural, 1) == 0);
    for (unsigned long long n = 0; n < 200; ++n) {
      const int index = PluralIndex(file.language.plural, n);
      CHECK(index >= 0 && index < file.language.plurals);
    }
    // Chosen by its setting, the menus use its texts.
    SetMenuLanguage(file.language.setting);
    CHECK(CurrentMenuLanguage().code == file.language.code);
    const LanguageEntry& first = file.entries.front();
    CHECK(std::string(Tr(first.english.c_str(), "-")) == first.forms.front());
    CHECK(std::string(Tr("A text no file has", "-")) == "A text no file has");
    // A counted text: its forms for the plural it was written for, the English for any other plural.
    for (const LanguageEntry& e : file.entries) {
      if (e.english_plural.empty()) continue;
      const size_t index = size_t(PluralIndex(file.language.plural, 1));
      CHECK(std::string(TrN(1, e.english.c_str(), e.english_plural.c_str(), "-", "-")) == e.forms[index]);
      CHECK(std::string(TrN(1, e.english.c_str(), "%d stale plural", "-", "-")) == e.english);
      break;
    }
  }
  CHECK(MenuLanguages().size() == kLangFileCount + 2);

  // German keeps the code's own texts; English the English ones.
  SetMenuLanguage("german");
  CHECK(MenuGerman() && std::string(Tr("Back", "Zur\xC3\xBC" "ck")) == "Zur\xC3\xBC" "ck");
  CHECK(MenuDecimal("1.5 GB") == "1,5 GB" && MenuDate(2026, 3, 9) == "09.03.2026");
  CHECK(std::string(TrN(1, "%d save", "%d saves", "%d Spielstand", "%d Spielst\xC3\xA4nde")) == "%d Spielstand");
  CHECK(TrNF(3, "%d save", "%d saves", "%d Spielstand", "%d Spielst\xC3\xA4nde", 3) == "3 Spielst\xC3\xA4nde");
  SetMenuLanguage("english");
  CHECK(!MenuGerman() && std::string(Tr("Back", "Zur\xC3\xBC" "ck")) == "Back");
  CHECK(MenuDecimal("1.5 GB") == "1.5 GB" && MenuDate(2026, 3, 9) == "2026-03-09");
  CHECK(TrNF(0, "%d save", "%d saves", "-", "-", 0) == "0 saves" && TrF("%s and %d", "-", std::string("a"), 2) == "a and 2");

  // Plural expressions.
  CHECK(PluralIndex("n != 1", 0) == 1 && PluralIndex("n != 1", 1) == 0 && PluralIndex("(n > 1)", 0) == 0);
  CHECK(PluralIndex(kRussianExpression, 1) == 0 && PluralIndex(kRussianExpression, 21) == 0 && PluralIndex(kRussianExpression, 11) == 2);
  CHECK(PluralIndex(kRussianExpression, 3) == 1 && PluralIndex(kRussianExpression, 14) == 2 && PluralIndex(kRussianExpression, 104) == 1);
  CHECK(PluralIndex("n % 0", 3) < 0 && PluralIndex("(n", 3) < 0 && PluralIndex("n = 1", 3) < 0 && PluralIndex("x", 1) < 0);

  // The format.
  LanguageFile f;
  CHECK(Parses(Po("msgid \"A\"\nmsgstr \"B\"\n"), f));
  CHECK(f.entries.size() == 1 && f.entries[0].forms[0] == "B" && f.language.code == "xx");
  CHECK(f.language.decimal == ',' && f.language.date == "dd/mm/yyyy" && f.language.name == "Test");
  CHECK(f.language.locales.size() == 1 && f.language.locales[0] == "xx");
  // BOM, CRLF, notes, escapes, text over several lines.
  std::string crlf = "\xEF\xBB\xBF" + Po("#. note\n#: a.cpp:1\nmsgid \"A\\n\\\"q\\\"\"\nmsgstr \"\"\n\"B\"\n\"C\"\n");
  for (size_t at = crlf.find('\n'); at != std::string::npos; at = crlf.find('\n', at + 2)) crlf.insert(at, "\r");
  CHECK(Parses(crlf, f));
  CHECK(f.entries.size() == 1 && f.entries[0].english == "A\n\"q\"" && f.entries[0].forms[0] == "BC");
  // Context: the same English text, two meanings.
  CHECK(Parses(Po("msgctxt \"menu\"\nmsgid \"A\"\nmsgstr \"B\"\n\nmsgid \"A\"\nmsgstr \"C\"\n"), f));
  CHECK(f.entries.size() == 2 && f.entries[0].english == std::string("menu\x04" "A"));
  // Counted texts: one form per Plural-Forms entry.
  CHECK(Parses(Po("msgid \"%d file\"\nmsgid_plural \"%d files\"\nmsgstr[0] \"%d f\"\nmsgstr[1] \"%d ff\"\n"
                  "msgstr[2] \"%d fff\"\n",
                  kRussian),
               f));
  CHECK(f.entries.size() == 1 && f.entries[0].forms.size() == 3 && f.language.plurals == 3);
  CHECK(!Parses(Po("msgid \"%d file\"\nmsgid_plural \"%d files\"\nmsgstr[0] \"a\"\nmsgstr[1] \"b\"\n", kRussian), f));
  CHECK(!Parses(Po("msgid \"%d file\"\nmsgid_plural \"%d files\"\nmsgstr \"a\"\n"), f));
  CHECK(!Parses(Po("msgid \"A\"\nmsgstr[0] \"a\"\n"), f));
  // Not translated yet, or fuzzy: left out, English stays.
  CHECK(Parses(Po("msgid \"A\"\nmsgstr \"\"\n\n#, fuzzy\nmsgid \"C\"\nmsgstr \"D\"\n"), f) && f.entries.empty());
  // Placeholders that differ: left out and reported.
  std::string error;
  std::vector<std::string> skipped;
  CHECK(ParseLanguageFile(Po("msgid \"%d of %s\"\nmsgstr \"%s : %d\"\n\nmsgid \"100%% %d\"\nmsgstr \"%d 100%%\"\n"), f,
                          error, &skipped));
  CHECK(f.entries.size() == 1 && skipped.size() == 1);
  // Read as printf reads them: a '%' that starts no known conversion, or a "%%" that went missing,
  // is never handed to snprintf.
  for (const char* bad : {"50 % n %d", "%d %n", "%d 100%", "%S", "%C", "%I64d", "%1$d", "%d %y"}) {
    skipped.clear();
    CHECK(ParseLanguageFile(Po(std::string("msgid \"%d\"\nmsgstr \"") + bad + "\"\n"), f, error, &skipped));
    CHECK(f.entries.empty() && skipped.size() == 1);
  }
  skipped.clear();
  CHECK(ParseLanguageFile(Po("msgid \"%d%%\"\nmsgstr \"%d\"\n\nmsgid \"%d%%\"\nmsgstr \"%d %%\"\n"), f, error, &skipped));
  CHECK(f.entries.size() == 1 && skipped.size() == 1);  // the first one lost its "%%"
  std::vector<std::string> conversions;
  int percent_signs = 0;
  CHECK(FormatPlaceholders("%-5.2f %% %lld %hhu %*d %.*s", conversions, &percent_signs) && percent_signs == 1);
  CHECK((conversions == std::vector<std::string>{"%-5.2f", "%lld", "%hhu", "%*d", "%.*s"}));
  CHECK(!FormatPlaceholders("%", conversions) && !FormatPlaceholders("%lllf", conversions));

  // A counted text's forms are used only for the plural they were checked against.
  CHECK(Parses(Po("msgid \"%d file\"\nmsgid_plural \"%d files\"\nmsgstr[0] \"%d f\"\nmsgstr[1] \"%d ff\"\n"), f));
  CHECK(f.entries.size() == 1 && f.entries[0].english_plural == "%d files");
  // Mistakes.
  CHECK(!Parses(Po("msgid \"A\"\n"), f));                                          // msgstr missing
  CHECK(!Parses(Po("msgid \"A\"\nmsgstr \"B\"\n\nmsgid \"A\"\nmsgstr \"C\"\n"), f));  // twice
  CHECK(!Parses(Po("msgid \"A\"\nmsgstr \"B\"\ncolour \"red\"\n"), f));            // unknown keyword
  CHECK(!Parses(Po("msgid \"A\\q\"\nmsgstr \"B\"\n"), f));                         // unknown escape
  CHECK(!Parses(Po("msgid \"A\"\nmsgstr B\n"), f));                                // not quoted
  CHECK(!Parses(Po("", "nplurals=2; plural=(n !! 1);"), f));                       // broken Plural-Forms
  CHECK(!Parses("msgid \"A\"\nmsgstr \"B\"\n", f));                               // no header
  CHECK(!Parses("msgid \"\"\nmsgstr \"Language: xx\\n\"\n", f));                  // header without a name

  if (g_failures) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("menu_language: all checks passed\n");
  return 0;
}
