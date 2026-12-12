#!/usr/bin/env python3
"""The launcher's menu texts and their translations in lang/*.po (gettext; see lang/README.md).

  python tools/lang_check.py            every language file: translated, missing, unused, wrong
  python tools/lang_check.py update     brings lang/coreoflight.pot and every .po in step with the
                                        code: new texts are added untranslated, unused ones dropped
  python tools/lang_check.py update fr  only lang/fr.po (and the template)

The texts are found in src/ where both languages are plain string literals:
  - Tr("English", "German"), TrW(...) and TrF(...);
  - TrN(n, "one", "many", "eins", "viele") and TrNF(...): counted texts (msgid_plural);
  - x.en = "..." with x.de = "..." (and help_en / help_de, name_en / name_de);
  - the settings' options {value, "English", "German"} and pages GameSettingsPage p{"English", "German"};
  - the helpers in CALLS below;
  - the brace tables below a "// lang: fields 1, 2" comment (the places of English and German);
  - a switch below "// lang: German of the enum names" (case X::kMagic: return "Magie";).
Texts built at run time are not found; they stay English in other languages.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
LANG = ROOT / "lang"


def read_literal(text, i):
    """The C string literal at text[i] == '"': (bytes, index after it)."""
    out = bytearray()
    i += 1
    simple = {"n": 10, "t": 9, "r": 13, "0": 0, '"': 34, "'": 39, "\\": 92, "?": 63, "a": 7}
    while text[i] != '"':
        c = text[i]
        if c == "\\":
            e = text[i + 1]
            if e == "x":
                j = i + 2
                while j < len(text) and text[j] in "0123456789abcdefABCDEF":
                    j += 1
                out.append(int(text[i + 2:j], 16) & 0xFF)
                i = j
                continue
            out.append(simple[e])
            i += 2
            continue
        out += c.encode("utf-8")
        i += 1
    return bytes(out), i + 1


def skip_space(text, i):
    while i < len(text):
        if text[i].isspace():
            i += 1
        elif text.startswith("//", i):
            i = text.index("\n", i)
        elif text.startswith("/*", i):
            i = text.index("*/", i) + 2
        else:
            break
    return i


def read_string(text, i):
    """Adjacent literals ("a" "b") at i: (str, index after) or (None, i)."""
    i = skip_space(text, i)
    if i >= len(text) or text[i] != '"':
        return None, i
    data = b""
    while i < len(text) and text[i] == '"':
        part, i = read_literal(text, i)
        data += part
        i = skip_space(text, i)
    return data.decode("utf-8"), i


def read_pair(text, i, close):
    """ "en", "de" followed by `close`, from i: (en, de) or None."""
    en, i = read_string(text, i)
    if en is None or text[i] != ",":
        return None
    de, i = read_string(text, i + 1)
    if de is None or text[i] != close:
        return None
    return en, de


def blank_comments(text):
    """The text with its comments turned into spaces (same length, so positions stay)."""
    out, i = list(text), 0
    while i < len(text):
        c = text[i]
        if c == '"' or (c == "'" and not text[i - 1:i].isalnum()):
            j = i + 1
            while j < len(text) and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            i = j + 1
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = len(text) if j < 0 else j
            out[i:j] = " " * (j - i)
            i = j
        elif text.startswith("/*", i):
            j = text.index("*/", i) + 2
            out[i:j] = [ch if ch == "\n" else " " for ch in text[i:j]]
            i = j
        else:
            i += 1
    return "".join(out)


def split_args(text, i, close):
    """The comma-separated parts from i to the matching `close`: [(start, end)]."""
    parts, depth, start = [], 0, i
    pairs = {"(": ")", "{": "}", "[": "]"}
    while i < len(text):
        c = text[i]
        if c == '"':
            i += 1
            while text[i] != '"':
                i += 2 if text[i] == "\\" else 1
        elif c in pairs:
            depth += 1
        elif c in ")}]":
            if depth == 0:
                parts.append((start, i))
                return parts, i
            depth -= 1
        elif c == "," and depth == 0:
            parts.append((start, i))
            start = i + 1
        i += 1
    return parts, i


def literal_arg(text, part):
    """The argument's text if it is nothing but string literals, else None."""
    value, end = read_string(text, part[0])
    return value if value is not None and skip_space(text, end) >= part[1] else None


# Helpers that take a menu text in two languages: the argument places of (English, German).
CALLS = {
    "Switch": [(1, 2), (3, 4)],        # hub_settings.cpp
    "SetActionLabel": [(1, 2)],        # settings_ui.cpp
    "stop": [(1, 2)],                  # data_transfer.cpp
    "say": [(1, 0)],                   # launcher_ui.cpp (German first)
}
# Brace lists of a struct with the English and German text side by side: the field places.
TABLE = re.compile(r"//\s*lang: fields (\d+), (\d+)")
OPTIONS = re.compile(r"\boptions(?:\s*=\s*\{|\.push_back\(|\.emplace_back\()")  # {value, English, German}
PAGE = re.compile(r"\bGameSettingsPage\s+\w+\s*\{")                               # {English, German, ...}
ASSIGN = re.compile(r"(?<![\w.>])((?:[A-Za-z_]\w*(?:\.|->))*)(\w*?)en\s*=\s*(?=\")")
ENUM_GERMAN = re.compile(r"//\s*lang: German of the enum names")


class Text:
    """One menu text: English (and its plural), German (and its plural), where the code has it."""

    def __init__(self, en, de, en_plural=None, de_plural=None):
        self.en, self.de, self.en_plural, self.de_plural = en, de, en_plural, de_plural
        self.where = []


def code_texts():
    """Every menu text in src/, in the order the code has them first: [Text]."""
    found = {}

    def add(en, de, path, text, at, en_plural=None, de_plural=None):
        if en is None or de is None or not en.strip():
            return
        if en_plural is not None and de_plural is None:
            return
        t = found.get(en)
        if t is None:
            t = found[en] = Text(en, de, en_plural, de_plural)
        elif en_plural and not t.en_plural:
            t.en_plural, t.de_plural = en_plural, de_plural
        t.where.append(f"{path.name}:{text.count(chr(10), 0, at) + 1}")

    def add_group(text, path, open_at, close, places):
        parts, _ = split_args(text, open_at, close)
        for e, d in places:
            if max(e, d) < len(parts):
                add(literal_arg(text, parts[e]), literal_arg(text, parts[d]), path, text, open_at)

    def add_counted(text, path, open_at):
        # TrN(n, "one", "many", "eins", "viele") and TrNF(...): a counted text
        parts, _ = split_args(text, open_at, ")")
        if len(parts) >= 5:
            one, many, one_de, many_de = (literal_arg(text, p) for p in parts[1:5])
            if None not in (one, many, one_de, many_de):
                add(one, one_de, path, text, open_at, many, many_de)

    for path in sorted(list(SRC.glob("*.cpp")) + list(SRC.glob("*.h"))):
        raw = path.read_text(encoding="utf-8")
        text = blank_comments(raw)
        hits = []  # (position, how) so the texts keep the file's order
        for m in re.finditer(r"\bTr[WF]?\(", text):
            hits.append((m.start(), lambda m=m: add_group(text, path, m.end(), ")", [(0, 1)])))
        for m in re.finditer(r"\bTrNF?\(", text):
            hits.append((m.start(), lambda m=m: add_counted(text, path, m.end())))
        for name, places in CALLS.items():
            for m in re.finditer(rf"(?<![\w.>]){name}\(", text):
                hits.append((m.start(), lambda m=m, p=places: add_group(text, path, m.end(), ")", p)))
        for m in OPTIONS.finditer(text):
            def options(m=m):
                at = m.end()
                if text[m.end() - 1] == "{":  # options = {{...}, {...}}
                    groups, _ = split_args(text, at, "}")
                    for s, _e in groups:
                        s = skip_space(text, s)
                        if text[s] == "{":
                            add_group(text, path, s + 1, "}", [(1, 2)])
                else:
                    s = skip_space(text, at)
                    if text[s] == "{":
                        add_group(text, path, s + 1, "}", [(1, 2)])
            hits.append((m.start(), options))
        for m in PAGE.finditer(text):
            hits.append((m.start(), lambda m=m: add_group(text, path, m.end(), "}", [(0, 1)])))
        for m in ASSIGN.finditer(text):
            def assign(m=m):
                target = re.escape(m.group(1) + m.group(2)) + r"de\s*=\s*(?=\")"
                d = re.compile(r"(?<![\w.>])" + target).search(text, m.end(), m.end() + 4000)
                if d:
                    add(read_string(text, m.end())[0], read_string(text, d.end())[0], path, text, m.start())
            hits.append((m.start(), assign))
        # The markers are comments: found in the raw text, the table after them in the blanked one.
        for m in TABLE.finditer(raw):
            def table(m=m):
                e, d = int(m.group(1)), int(m.group(2))
                start = text.index("{", m.end())
                groups, _ = split_args(text, start + 1, "}")
                for s, _e in groups:
                    s = skip_space(text, s)
                    if s < len(text) and text[s] == "{":
                        add_group(text, path, s + 1, "}", [(e, d)])
            hits.append((m.start(), table))
        for m in ENUM_GERMAN.finditer(raw):
            def enum_names(m=m):
                end = text.index("\n}", m.end())
                for c in re.finditer(r"case [\w:]*::k(\w+):\s*return\s*(?=\")", text[m.end():end]):
                    add(c.group(1), read_string(text, m.end() + c.end())[0], path, text, m.end() + c.start())
            hits.append((m.start(), enum_names))
        for _, how in sorted(hits, key=lambda h: h[0]):
            how()
    return list(found.values())


# --- gettext files ---------------------------------------------------------------------------------

def quote(s):
    s = s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t").replace("\r", "\\r")
    return '"' + s + '"'


def unquote(s):
    if len(s) < 2 or s[0] != '"' or s[-1] != '"':
        return None
    out, i, body = [], 0, s[1:-1]
    while i < len(body):
        c = body[i]
        if c == '"':
            return None
        if c == "\\":
            e = body[i + 1:i + 2]
            if e not in ("n", "t", "r", '"', "\\"):
                return None
            out.append({"n": "\n", "t": "\t", "r": "\r"}.get(e, e))
            i += 2
            continue
        out.append(c)
        i += 1
    return "".join(out)


# printf's grammar, as src/menu_language.cpp's FormatPlaceholders reads it: every '%' starts one of
# these tokens, or the text is broken (a lone or trailing '%', %n, %S, %I64d, positional %1$s, ...).
FORMAT_TOKEN = re.compile(r"%(?:%|[-+ #0]*(?:\*|[0-9]*)(?:\.(?:\*|[0-9]*))?(?:hh|ll|[hlLzjt])?[diouxXeEfFgGaAcsp])")


def format_shape(s):
    """(conversions in order, number of "%%"), or None when a '%' starts anything else."""
    conversions, percent_signs, i = [], 0, s.find("%")
    while i >= 0:
        m = FORMAT_TOKEN.match(s, i)
        if not m:
            return None
        if m.group() == "%%":
            percent_signs += 1
        else:
            conversions.append(m.group())
        i = s.find("%", m.end())
    return conversions, percent_signs


def shape_text(shape):
    """A format_shape for a problem line: '%d %s, 1 %%'."""
    conversions, percent_signs = shape
    return " ".join(conversions or ["none"]) + (f", {percent_signs} %%" if percent_signs else "")


class Entry:
    def __init__(self):
        self.context = None
        self.id = None
        self.plural = None
        self.str = {}
        self.fuzzy = False
        self.line = 0


def read_po(path):
    """(top comment lines, header text, {msgid: Entry}, nplurals, [problems])."""
    comments, header, entries, problems = [], None, {}, []
    entry, field, flags_fuzzy = Entry(), None, False

    def finish():
        nonlocal entry, header
        e, entry = entry, Entry()
        if e.id is None:
            return
        if e.id == "" and e.context is None:
            header = e.str.get(0, "")
            return
        key = e.id if e.context is None else e.context + "\x04" + e.id
        if key in entries:
            problems.append(f"line {e.line}: {quote(e.id)} is there twice")
        entries[key] = e

    lines = path.read_text(encoding="utf-8-sig").splitlines()
    for n, raw in enumerate(lines, 1):
        line = raw.strip()
        if not line:
            field = None
            continue
        if line.startswith("#"):
            if header is None and entry.id is None and not entries and not line.startswith(("#,", "#:", "#.")):
                comments.append(raw.rstrip())
            if line.startswith("#,") and "fuzzy" in line:
                flags_fuzzy = True
            continue
        if line.startswith('"'):
            value = unquote(line)
            if field is None or value is None:
                problems.append(f"line {n}: a text line that belongs nowhere, or not in double quotes")
                continue
            obj, key = field
            if isinstance(obj, dict):
                obj[key] += value
            else:
                setattr(obj, key, getattr(obj, key) + value)
            continue
        keyword, _, rest = line.partition(" ")
        value = unquote(rest.strip())
        if value is None:
            problems.append(f"line {n}: not one text in double quotes")
            continue
        if keyword == "msgctxt" or (keyword == "msgid" and not (entry.context is not None and entry.id is None)):
            finish()
            entry.line, entry.fuzzy, flags_fuzzy = n, flags_fuzzy, False
        if keyword == "msgctxt":
            entry.context, field = value, (entry, "context")
        elif keyword == "msgid":
            entry.id, field = value, (entry, "id")
        elif keyword == "msgid_plural":
            entry.plural, field = value, (entry, "plural")
        elif keyword == "msgstr":
            entry.str[0], field = value, (entry.str, 0)
        elif keyword.startswith("msgstr[") and keyword.endswith("]") and keyword[7:-1].isdigit():
            i = int(keyword[7:-1])
            entry.str[i], field = value, (entry.str, i)
        else:
            problems.append(f"line {n}: unknown keyword {keyword}")
    finish()
    m = re.search(r"nplurals\s*=\s*(\d+)", header or "")
    nplurals = int(m.group(1)) if m else 2
    if header is None:
        problems.append("no header (msgid \"\")")
    for e in entries.values():
        forms = [e.str.get(i, "") for i in range(nplurals if e.plural is not None else 1)]
        if e.plural is not None and len(e.str) != nplurals:
            problems.append(f"line {e.line}: {len(e.str)} msgstr forms, Plural-Forms says {nplurals}: {quote(e.id)}")
        one, many = format_shape(e.id), format_shape(e.plural if e.plural is not None else e.id)
        if one is None or many is None:
            problems.append(f"line {e.line}: the English text has a '%' printf can't read: {quote(e.id)}")
            continue
        for f in forms:
            shape = format_shape(f) if f else None
            if f and shape is None:
                problems.append(f"line {e.line}: a '%' printf can't read (write %% for a percent sign): {quote(f)}")
            elif f and shape not in (one, many):
                problems.append(f"line {e.line}: placeholders {shape_text(shape)} instead of {shape_text(many)}: "
                                f"{quote(e.id)}")
    return comments, header, entries, nplurals, problems


def translated(e):
    return e is not None and not e.fuzzy and e.str and all(e.str.values())


def header_lines(header):
    out = ['msgid ""', 'msgstr ""']
    for part in header.split("\n"):
        if part:
            out.append(quote(part + "\n"))
    return out


def entry_lines(t, e, nplurals):
    out = []
    german = t.de if t.en_plural is None else f"{t.de} / {t.de_plural}"
    out.append("#. German: " + german.replace("\n", "\\n"))
    out.append("#: " + " ".join(t.where[:6]))
    keep = e is not None and (e.plural is None) == (t.en_plural is None)
    # forms written for another English plural need a look before the launcher uses them again
    if keep and (e.fuzzy or e.plural != t.en_plural):
        out.append("#, fuzzy")
    out.append("msgid " + quote(t.en))
    if t.en_plural is None:
        out.append("msgstr " + quote(e.str.get(0, "") if keep else ""))
    else:
        out.append("msgid_plural " + quote(t.en_plural))
        for i in range(nplurals):
            out.append(f"msgstr[{i}] " + quote(e.str.get(i, "") if keep else ""))
    return out


def write_po(path, comments, header, entries, nplurals, texts):
    lines = list(comments) + header_lines(header)
    for t in texts:
        lines += [""] + entry_lines(t, entries.get(t.en), nplurals)
    path.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))


POT_HEADER = (
    "Project-Id-Version: Core of Light\nLanguage: \nMIME-Version: 1.0\n"
    "Content-Type: text/plain; charset=UTF-8\nContent-Transfer-Encoding: 8bit\n"
    "Plural-Forms: nplurals=INTEGER; plural=EXPRESSION;\n"
    "X-Menu-Setting: \nX-Menu-Name: \nX-Menu-Locales: \nX-Menu-Decimal: \nX-Menu-Date: \n"
)


def main(argv):
    texts = code_texts()
    files = sorted(LANG.glob("*.po"))
    command = argv[1] if len(argv) > 1 else "check"
    if command == "update":
        only = argv[2:]
        pot = ["# The launcher's menu texts: the template for a new language (lang/README.md).",
               "# Written by tools/lang_check.py update; do not edit."]
        write_po(LANG / "coreoflight.pot", pot, POT_HEADER, {}, 2, texts)
        for path in files:
            if only and path.stem not in only:
                continue
            comments, header, entries, nplurals, problems = read_po(path)
            if problems:
                print(f"{path.name}: fix these first:\n  " + "\n  ".join(problems))
                return 1
            known = {t.en for t in texts}
            dropped = [k for k, e in entries.items() if k not in known and translated(e)]
            write_po(path, comments, header, entries, nplurals, texts)
            print(f"{path.name}: {len(texts)} texts, {len(dropped)} unused translations dropped")
        return 0
    if command != "check":
        print(__doc__)
        return 2
    print(f"{len(texts)} menu texts in src/ ({sum(1 for t in texts if t.en_plural)} counted)")
    bad = 0
    known = {t.en for t in texts}
    for path in files:
        _, _, entries, _, problems = read_po(path)
        for t in texts:
            e = entries.get(t.en)
            if translated(e) and t.en_plural is not None and e.plural != t.en_plural:
                problems.append(f"line {e.line}: msgid_plural {quote(e.plural or '')} is not the code's "
                                f"{quote(t.en_plural)} (run update): {quote(t.en)}")
        done = sum(1 for t in texts if translated(entries.get(t.en)))
        unused = [k for k, e in entries.items() if k not in known and translated(e)]
        print(f"{path.name}: {done} of {len(texts)} translated, {len(unused)} unused, {len(problems)} problems")
        for p in problems:
            print(f"  {p}")
        bad += len(problems)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
