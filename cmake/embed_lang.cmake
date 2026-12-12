# Writes OUT (a .cpp) with every lang/*.po (gettext) as a byte array for src/lang_files.h, so the menu
# languages are in the exe and need no packaging (installer, portable zip, Linux tarball, AppImage).
# Run as: cmake -DLANG_DIR=<dir> -DOUT=<file> -P embed_lang.cmake

file(GLOB files RELATIVE "${LANG_DIR}" "${LANG_DIR}/*.po")
list(SORT files)
set(body "// Written by cmake/embed_lang.cmake from lang/*.po; do not edit.\n#include \"lang_files.h\"\n\nnamespace coreoflight {\nnamespace {\n\n")
set(table "")
set(count 0)
foreach(name IN LISTS files)
  file(READ "${LANG_DIR}/${name}" hex HEX)
  string(LENGTH "${hex}" hex_length)
  math(EXPR size "${hex_length} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  # a line break every 24 bytes keeps the file readable for a compiler's error messages
  string(REGEX REPLACE "((0x[0-9a-f][0-9a-f],){24})" "\\1\n" bytes "${bytes}")
  string(APPEND body "const unsigned char k${count}[] = {\n${bytes}0x00};\n\n")
  string(APPEND table "    {\"${name}\", k${count}, ${size}},\n")
  math(EXPR count "${count} + 1")
endforeach()
if(count EQUAL 0)
  string(APPEND body "}  // namespace\n\nconst LangFileData kLangFiles[] = {{\"\", nullptr, 0}};\nconst size_t kLangFileCount = 0;\n\n}  // namespace coreoflight\n")
else()
  string(APPEND body "}  // namespace\n\nconst LangFileData kLangFiles[] = {\n${table}};\nconst size_t kLangFileCount = ${count};\n\n}  // namespace coreoflight\n")
endif()
# Only rewritten when it changes, so an unchanged language doesn't rebuild the launcher.
if(EXISTS "${OUT}")
  file(READ "${OUT}" old)
endif()
if(NOT old STREQUAL body)
  file(WRITE "${OUT}" "${body}")
endif()
