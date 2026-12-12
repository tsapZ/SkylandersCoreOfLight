# Menu languages

The launcher's own menus come in English and German (in the code) and in every language that has
a file here. The files are built into the exe; nothing is read from disk at run time. The setting
"Menu language" lists them all, "Automatic" picks the system's language (else English).

## Files

One gettext file per language, `lang/<code>.po` (UTF-8), so the usual tools open them (Poedit,
Weblate, Crowdin, a text editor). `coreoflight.pot` is the template for a new language: copy it
to `<code>.po` and fill in the header.

```
msgid ""
msgstr ""
"Language: fr\n"
"Plural-Forms: nplurals=2; plural=(n > 1);\n"
"X-Menu-Setting: french\n"
"X-Menu-Name: Français\n"
"X-Menu-Locales: fr\n"
"X-Menu-Decimal: ,\n"
"X-Menu-Date: dd/mm/yyyy\n"

#. German: ERFOLGE
#: achievements_ui.cpp:132
msgid "ACHIEVEMENTS"
msgstr "SUCCÈS"

#. German: %d Spielstand / %d Spielstände
#: launcher_ui.cpp:2123
msgid "%d save"
msgid_plural "%d saves"
msgstr[0] "%d sauvegarde"
msgstr[1] "%d sauvegardes"
```

- Header: `Language` is the ISO 639-1 code, `Plural-Forms` the language's usual gettext line.
  `X-Menu-Setting` is the word saved in the launcher's settings file, `X-Menu-Name` the language's
  own name shown in the menu, `X-Menu-Locales` the system languages that pick it under "Automatic"
  (`pt` matches `pt-BR` and `pt-PT`), `X-Menu-Decimal` (`.` or `,`) and `X-Menu-Date` how numbers
  and dates are written.
- `msgid` is the English text exactly as in the code; the `#.` line shows the German one and `#:`
  where the code uses it. An empty `msgstr`, or an entry marked `#, fuzzy`, means "not done yet":
  the menu shows the English text.
- Counted texts have `msgid_plural` and one `msgstr[n]` per form of `Plural-Forms`.
- The launcher reads `msgctxt`, `msgid`, `msgid_plural`, `msgstr`, `msgstr[n]`, texts over several
  lines and the escapes `\n`, `\t`, `\r`, `\"`, `\\`; comments are ignored.
- `python tools/lang_check.py` lists what is translated, missing or wrong in every file;
  `python tools/lang_check.py update` adds new texts from the code, drops unused ones and writes
  the template.

A translation whose printf placeholders (`%d`, `%zu`, `%s`, ...) differ from the English text, in
number, kind or order, is not used. `%%` is a percent sign, and a translation keeps as many as the
English text has; any other `%` (a lone one, `%n`, `%S`, `%I64d`, `%1$s`) makes it unusable too.
Every plural form keeps the placeholder, also the one for 1: in some languages that form is used
for 21 or 0 too. A counted text's forms are used only while its `msgid_plural` is the code's
English plural: after the code changes it, `lang_check.py update` brings the file up to date.

## Style

- Keep the English text's tone: short, plain, friendly, "you" addressed informally where the
  language does (French "tu", German "du", Spanish "tú"), as the German menus do.
- Keep the length close to the English one: the menus have fixed widths.
- Keep leading and trailing spaces. Some texts are pieces of a longer line ("Profile " + a name);
  the `#:` line shows where they are put together.
- Upper case stays upper case ("ACHIEVEMENTS"); button hints keep their letters ("(A)", "Y", "X").
- Use the official names of the games' own localization: the words the games' menus use in that
  language (Portal of Power, Soul Gem, hero points, magic items, the elements, the figure kinds).
  When the games keep an English name in that language (Skylanders, Giants, SuperChargers,
  LightCore), keep it too. Game titles are never translated.
- The launcher's own menu names (Launcher settings, Report a problem, Export my data, ...) are
  translated once and then written the same way wherever another text points to them.
- Folder and file names (`Documents\Skylanders\Figures`, `default.xex`, `.wua`) stay as they are.
