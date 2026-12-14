#pragma once

// The menus' language (#233). English and German stay in the code as they always were; every other
// language is a gettext file in lang/ (lang/README.md), built into the exe (cmake/embed_lang.cmake),
// that gives the translation of each English text. Tr("en", "de") is the text in the menu language:
// the German one for German, the file's msgstr for another language, the English one when the file
// has none for it (or one whose %-placeholders differ from the English text's).

#include <string>
#include <string_view>
#include <vector>

// Tr's result is a format string made from its English argument: clang and GCC check a literal
// passed to Tr against the arguments of the printf-style call it ends up in (ImGui::Text, snprintf).
#if defined(__clang__) || defined(__GNUC__)
#define COL_FORMAT_ARG(index) __attribute__((format_arg(index)))
#else
#define COL_FORMAT_ARG(index)
#endif

namespace coreoflight {

struct MenuLanguage {
  std::string code;     // "en", "de", "fr", ...
  std::string setting;  // the value of coreoflight.toml's `language`: "english", "german", "french", ...
  std::string name;     // the language's own name: "English", "Deutsch", "Fran\xC3\xA7" "ais", ...
  std::vector<std::string> locales;  // the system languages that pick it under "auto": "fr", "nb", ...
  char decimal = '.';                // "1.5 GB" or "1,5 GB"
  std::string date = "yyyy-mm-dd";   // "dd.mm.yyyy", "dd/mm/yyyy", ...
  int plurals = 2;                   // gettext's Plural-Forms: how many forms a counted text has
  std::string plural = "n != 1";     // and which one a number takes (a C expression of n)
};

// English, German, then the built-in files' languages in their file names' order.
const std::vector<MenuLanguage>& MenuLanguages();
// The language for a setting ("auto" or an unknown value: the system's language, else English).
const MenuLanguage& MenuLanguageFor(const std::string& setting);
// Sets the menus' language (a MenuLanguage::setting or "auto"); from the UI thread only.
void SetMenuLanguage(const std::string& setting);
const MenuLanguage& CurrentMenuLanguage();
// Whether the menus are German (the code's own German texts).
bool MenuGerman();

// The text in the menu language. The const char* overload returns the argument itself or a
// translation that lives as long as the program.
const char* Tr(const char* en, const char* de) COL_FORMAT_ARG(1);
std::string Tr(const std::string& en, const std::string& de);
#ifdef _WIN32
// The same for Windows' own dialogs (UTF-16).
std::wstring TrW(const char* en, const char* de);
#endif
// A counted text's form for n in the menu language, still with its placeholders:
// TrN(n, "%d figure", "%d figures", "%d Figur", "%d Figuren"). English and German: one or many.
// A file's forms are used only when its msgid and msgid_plural are this call's two English texts.
const char* TrN(unsigned long long n, const char* one_en, const char* many_en, const char* one_de,
                const char* many_de) COL_FORMAT_ARG(2);

namespace menu_language_detail {
inline const char* Arg(const std::string& s) { return s.c_str(); }
template <typename T>
T Arg(T value) {
  return value;
}
std::string Format(const char* format, ...);
}  // namespace menu_language_detail

// A sentence with a name or a number in it, in the menu language: the placeholders are filled in
// after the translation, so each language puts them where its word order wants them.
// TrF("%s is starting ...", "%s startet ...", name). std::string arguments go in as %s.
template <typename... Args>
std::string TrF(const char* en, const char* de, const Args&... args) {
  return menu_language_detail::Format(Tr(en, de), menu_language_detail::Arg(args)...);
}
// TrN, filled in: TrNF(n, "%d figure", "%d figures", "%d Figur", "%d Figuren", int(n)).
template <typename... Args>
std::string TrNF(unsigned long long n, const char* one_en, const char* many_en, const char* one_de,
                 const char* many_de, const Args&... args) {
  return menu_language_detail::Format(TrN(n, one_en, many_en, one_de, many_de), menu_language_detail::Arg(args)...);
}

// A number's decimal point in the menu language: "1.5" -> "1,5" where the language writes a comma.
std::string MenuDecimal(std::string number);
// A date in the menu language's order ("2026-10-23", "23.10.2026", "23/10/2026").
std::string MenuDate(int year, int month, int day);

// The parser behind the built-in files (tests/menu_language_test.cpp). `text`: a gettext file as
// lang/README.md describes it. False with `error` ("line 12: ...") when it is broken; a single
// entry whose placeholders differ from the English text's is skipped and named in `skipped`.
struct LanguageEntry {
  std::string english;             // msgid (with "context\x04" in front when it has a msgctxt)
  std::string english_plural;      // msgid_plural, empty for an ordinary text
  std::vector<std::string> forms;  // msgstr, or msgstr[0], msgstr[1], ...
};
struct LanguageFile {
  MenuLanguage language;
  std::vector<LanguageEntry> entries;
};
bool ParseLanguageFile(std::string_view text, LanguageFile& out, std::string& error,
                       std::vector<std::string>* skipped = nullptr);
// A text read as printf reads it: every '%' starts a token. `conversions` gets the conversions in
// order ("%s", "%d", "%.1f", "%llu" ...), `percent_signs` counts the "%%". False when a '%' starts
// anything else: a lone or trailing '%' ("50 % n" reads as "% n"), %n, %S, %C, %I64d, positional
// %1$s, or a conversion this list doesn't know. Such a translation is never used.
bool FormatPlaceholders(std::string_view text, std::vector<std::string>& conversions,
                        int* percent_signs = nullptr);
// gettext's plural expression (Plural-Forms' "plural=") for n: the form's index, or -1 when the
// expression is broken.
int PluralIndex(std::string_view expression, unsigned long long n);

}  // namespace coreoflight
