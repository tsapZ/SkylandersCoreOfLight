cmake_minimum_required(VERSION 3.25)
if(WIN32)
  project(coreoflight LANGUAGES CXX RC)
else()
  project(coreoflight LANGUAGES CXX)
endif()

# Skylanders: Core of Light, the launcher for the recompiled games (docs/roadmap.md, phase 1).
# A desktop launcher with Dear ImGui (Direct3D 11 on Windows, SDL3 + OpenGL on Linux); it starts
# each game's own executable, so no game depends on it.

# The launcher's version: the problem report names it, tools/package_installer.ps1 builds the
# installer with it, and updates from GitHub Releases (#17) will compare against it.
set(COREOFLIGHT_VERSION "0.9.0-beta.4")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "Unsupported platform: expected Windows or Linux.")
endif()

# The Linux packages are named after the machine's architecture, and so are the release assets the
# launcher looks for. Set here once so the app and the packaging scripts agree.
if(NOT WIN32)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    set(COREOFLIGHT_LINUX_ARCH "amd64")
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    set(COREOFLIGHT_LINUX_ARCH "arm64")
  else()
    message(FATAL_ERROR "Unsupported Linux architecture: ${CMAKE_SYSTEM_PROCESSOR} (expected x86_64 or aarch64)")
  endif()
  message(STATUS "Linux architecture: ${COREOFLIGHT_LINUX_ARCH}")
else()
  # Windows builds are x64; code shared with Linux (SetupVersion's tarball names) keeps amd64 as before.
  set(COREOFLIGHT_LINUX_ARCH "amd64")
endif()

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/imgui)
if(NOT EXISTS ${IMGUI_DIR}/imgui.cpp)
  message(FATAL_ERROR "thirdparty/imgui is missing: git submodule update --init")
endif()

# The figure files (names, elements, stats) from skylanders-portal, without the games' SDK: its
# skylanders_portal_figures target (CNG on Windows, OpenSSL on Linux).
set(PORTAL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/skylanders-portal)
if(NOT EXISTS ${PORTAL_DIR}/CMakeLists.txt)
  message(FATAL_ERROR "thirdparty/skylanders-portal is missing: git submodule update --init")
endif()
# Its skylanders_alchemy (the games' archive readers, here the LZMA decoder for Imaginators'
# archives) takes stb_image's zlib decoder from thirdparty/stb.
set(SKYLANDERS_STB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/stb)
add_subdirectory(${PORTAL_DIR} skylanders-portal EXCLUDE_FROM_ALL)

# Cemu's .wua archives for the Wii U figures (#166, wua_unpack.h): Exzap's ZArchive (MIT-0) on zstd (BSD), pinned
# submodules built here from their sources: the launcher gets the reader and zstd's decoder; the writer, zstd's encoder
# and ZArchive's SHA-256 only go into the test, which writes its own archives. No assembly (ZSTD_DISABLE_ASM): the
# same C on every platform. On Linux zstd's functions are hidden (no ZSTDLIB_VISIBLE, -fvisibility=hidden): the
# launcher's copy must not stand in for the system libzstd that libarchive loads.
enable_language(C)
set(ZSTD_LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/zstd/lib)
set(ZARCHIVE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/zarchive)
if(NOT EXISTS ${ZARCHIVE_DIR}/src/zarchivereader.cpp OR NOT EXISTS ${ZSTD_LIB_DIR}/zstd.h)
  message(FATAL_ERROR "thirdparty/zarchive or thirdparty/zstd is missing: git submodule update --init")
endif()
function(coreoflight_zstd_flags target)
  target_include_directories(${target} PRIVATE ${ZSTD_LIB_DIR})
  # ZSTD_TRACE=0: no weak trace hooks (ZSTD_trace_decompress_begin) left open for another library to fill.
  target_compile_definitions(${target} PRIVATE ZSTD_DISABLE_ASM ZSTD_TRACE=0 ZSTDLIB_VISIBLE= ZSTDERRORLIB_VISIBLE=
                                               ZDICTLIB_VISIBLE=)
  if(NOT WIN32)
    set_target_properties(${target} PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)
  endif()
endfunction()
file(GLOB COREOFLIGHT_ZSTD_DECODER ${ZSTD_LIB_DIR}/common/*.c ${ZSTD_LIB_DIR}/decompress/*.c)
add_library(coreoflight_zarchive STATIC ${ZARCHIVE_DIR}/src/zarchivereader.cpp ${COREOFLIGHT_ZSTD_DECODER})
target_include_directories(coreoflight_zarchive PUBLIC ${ZARCHIVE_DIR}/include)
target_compile_features(coreoflight_zarchive PUBLIC cxx_std_20)
coreoflight_zstd_flags(coreoflight_zarchive)

# platform.cpp with the games' own reading of the Linux locale (LC_ALL, LC_MESSAGES, LANG): its
# IsGermanOsLocale uses it, so the launcher's "auto" shows the language a game's "auto" picks (#239).
set(COREOFLIGHT_PLATFORM_SOURCES src/platform.cpp src/sha256.cpp ${PORTAL_DIR}/src/portal/system_locale.cpp)
# lang/<language>.txt, the launcher's texts in further languages, as bytes (src/launcher_texts.cpp); written again only when a
# file changes. The library builds its own the same way.
set(lang_bytes "")
set(lang_rows "")
file(GLOB lang_files CONFIGURE_DEPENDS lang/*.txt)
list(FILTER lang_files EXCLUDE REGEX "known_gaps")
foreach(file IN LISTS lang_files)
  get_filename_component(name "${file}" NAME_WE)
  file(READ "${file}" hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  string(APPEND lang_bytes "const unsigned char k_${name}[] = {${bytes}};\n")
  string(APPEND lang_rows "    {\"${name}\", k_${name}, sizeof(k_${name})},\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
endforeach()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/launcher_texts_files.cpp.new "// Made by CMakeLists.txt from lang/.
#include <cstddef>
namespace coreoflight {
struct LauncherTextFile {
  const char* language;
  const unsigned char* bytes;
  size_t size;
};
namespace {
${lang_bytes}}  // namespace
extern const LauncherTextFile kLauncherTextFiles[];
const LauncherTextFile kLauncherTextFiles[] = {
${lang_rows}    {nullptr, nullptr, 0},
};
}  // namespace coreoflight
")
configure_file(${CMAKE_CURRENT_BINARY_DIR}/launcher_texts_files.cpp.new ${CMAKE_CURRENT_BINARY_DIR}/launcher_texts_files.cpp COPYONLY)

set(COREOFLIGHT_SOURCES
  src/main.cpp
  src/launcher_texts.cpp
  ${CMAKE_CURRENT_BINARY_DIR}/launcher_texts_files.cpp
  ${COREOFLIGHT_PLATFORM_SOURCES}
  src/games.cpp
  src/disc_id.cpp
  src/disc_report.cpp
  src/game_settings.cpp
  src/settings_file.cpp
  src/hub_settings.cpp
  src/shared_graphics.cpp
  src/disc_import.cpp
  src/disc_search.cpp
  src/file_browser.cpp
  src/music.cpp
  src/figure_import.cpp
  src/figures_ui.cpp
  src/figure_edit_ui.cpp
  src/figure_edit_file.cpp
  src/textures.cpp
  src/xiso.cpp
  src/settings_ui.cpp
  src/key_names.cpp
  src/setup_ui.cpp
  src/launcher_ui.cpp
  src/heading.cpp
  src/game_font.cpp
  src/game_font_files.cpp
  src/game_font_later.cpp
  src/launcher_style.cpp
  src/hints.cpp
  src/hub_log.cpp
  src/updates.cpp
  src/version_order.cpp
  src/nxe_art.cpp
  src/stfs.cpp
  src/title_update_import.cpp
  src/profiles.cpp
  src/profiles_ui.cpp
  src/name_entry.cpp
  src/name_font.cpp
  src/achievements.cpp
  src/achievements_ui.cpp
  src/soul_gems.cpp
  src/ds3_banner.cpp
  src/ds3_games.cpp
  src/ds3_settings.cpp
  src/ds3_ui.cpp
  src/game_modes_ui.cpp
  src/first_skylander_ui.cpp
  src/pe_imports.cpp
  src/problem_report.cpp
  src/saves.cpp
  src/saves_ui.cpp
  src/coop_seats.cpp
  src/coop_ui.cpp
  src/data_move.cpp
  src/data_transfer.cpp
  src/game_files.cpp
  src/disc_contents.cpp
  src/disc_lists.cpp
  src/archive_check.cpp
  src/import_records.cpp
  src/handheld.cpp
  src/gpu_tier.cpp
  src/gpu_names.cpp
  src/plain_errors.cpp
  src/portable.cpp
  src/language_import.cpp
  src/package_list.cpp
  src/zip_extract.cpp
  src/wua_unpack.cpp
  src/wiiu_figures.cpp
  src/wiiu_manifest.cpp
  # The stone portal of the games' portal menu: Dear ImGui is all it needs.
  ${PORTAL_DIR}/src/portal_rex/element_shape.cpp
  ${PORTAL_DIR}/src/portal_rex/stone_portal.cpp
  # The games' own report writes the same summary (problem_report.cpp).
  ${PORTAL_DIR}/src/portal/mod_words.cpp
  ${PORTAL_DIR}/src/portal/problem_report_text.cpp
  # The rules of the runs (game_modes_ui.cpp): the same files and words as the games.
  ${PORTAL_DIR}/src/portal/run_logic.cpp
  ${PORTAL_DIR}/src/portal/run_way_text.cpp
  ${PORTAL_DIR}/src/portal/run_code.cpp
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
)

if(WIN32)
  # The name and version in the file's properties. Windows wants four numbers there: 0.9.0-beta.1 is 0,9,0,1.
  if(NOT COREOFLIGHT_VERSION MATCHES "^([0-9]+)[.]([0-9]+)[.]([0-9]+)(-beta[.]([0-9]+))?$")
    message(FATAL_ERROR "COREOFLIGHT_VERSION ${COREOFLIGHT_VERSION}: expected x.y.z or x.y.z-beta.N")
  endif()
  set(COREOFLIGHT_VERSION_LAST 0)
  if(CMAKE_MATCH_5)
    set(COREOFLIGHT_VERSION_LAST ${CMAKE_MATCH_5})
  endif()
  set(COREOFLIGHT_VERSION_NUMBERS "${CMAKE_MATCH_1},${CMAKE_MATCH_2},${CMAKE_MATCH_3},${COREOFLIGHT_VERSION_LAST}")
  configure_file(src/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/version.rc @ONLY)
  add_executable(coreoflight WIN32
    ${COREOFLIGHT_SOURCES}
    src/coreoflight.rc
    ${CMAKE_CURRENT_BINARY_DIR}/version.rc
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
  )
  # The pictures inside the exe: ninja doesn't see them through the .rc by itself.
  file(GLOB_RECURSE COREOFLIGHT_UI_PICTURES CONFIGURE_DEPENDS assets/ui/*.png assets/ui/*.jpg assets/discs/*.txt)
  set_source_files_properties(src/coreoflight.rc PROPERTIES OBJECT_DEPENDS "${COREOFLIGHT_UI_PICTURES}")
else()
  # The same pictures inside the Linux program: every RCDATA line of the .rc as an .incbin with an entry in a table.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/coreoflight.rc)
  file(STRINGS src/coreoflight.rc COREOFLIGHT_RC_PICTURES REGEX "^[0-9]+ RCDATA ")
  set(ui_data "")
  set(ui_names "")
  set(ui_table "")
  set(ui_files "")
  foreach(line IN LISTS COREOFLIGHT_RC_PICTURES)
    string(REGEX REPLACE "^([0-9]+) RCDATA .*$" "\\1" id "${line}")
    string(REGEX REPLACE "^.*assets(.*)\"$" "assets\\1" file "${line}")
    string(REGEX REPLACE "[\\]+" "/" file "${file}")
    set(file "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
    list(APPEND ui_files "${file}")
    string(APPEND ui_data "__asm__(\".section .rodata\\n.balign 16\\n.globl ui_picture_${id}\\n.hidden ui_picture_${id}\\nui_picture_${id}:\\n\"\n  \".incbin \\\"${file}\\\"\\n.globl ui_picture_${id}_end\\n.hidden ui_picture_${id}_end\\nui_picture_${id}_end:\\n.byte 0\\n.previous\\n\");\n")
    string(APPEND ui_names "extern const unsigned char ui_picture_${id}[], ui_picture_${id}_end[];\n")
    string(APPEND ui_table "    {${id}, ui_picture_${id}, ui_picture_${id}_end},\n")
  endforeach()
  file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/ui_pictures.cpp CONTENT "// Made by CMakeLists.txt from src/coreoflight.rc.
#include \"ui_pictures.h\"
@ui_data@
extern \"C\" {
@ui_names@}
namespace coreoflight {
const UiPicture kUiPictures[] = {
@ui_table@    {0, nullptr, nullptr}};
}
" @ONLY)
  set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/ui_pictures.cpp PROPERTIES OBJECT_DEPENDS "${ui_files}")
  add_executable(coreoflight
    ${COREOFLIGHT_SOURCES}
    ${CMAKE_CURRENT_BINARY_DIR}/ui_pictures.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
  )
endif()

# thirdparty/stb: stb_image's zlib decoder for Imaginators' archives (language_import.cpp) and PNG textures.
target_include_directories(coreoflight PRIVATE src ${IMGUI_DIR} ${IMGUI_DIR}/backends thirdparty/stb)
# The suffix in every Linux release asset's name (portable launcher, game setups and updates).
target_compile_definitions(coreoflight PRIVATE COREOFLIGHT_LINUX_ARCH="${COREOFLIGHT_LINUX_ARCH}")
target_compile_definitions(coreoflight PRIVATE COREOFLIGHT_VERSION="${COREOFLIGHT_VERSION}")

if(WIN32)
  # IMGUI_IMPL_WIN32_DISABLE_GAMEPAD: the launcher reads every XInput pad itself (pad_state.h).
  target_compile_definitions(coreoflight PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
                                                 IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)
  target_link_libraries(coreoflight PRIVATE skylanders_portal_figures skylanders_alchemy d3d11 dxgi d3dcompiler bcrypt shell32 ole32 windowscodecs winmm winhttp)
else()
  find_package(OpenGL REQUIRED)
  find_package(SDL3 REQUIRED CONFIG)
  find_package(CURL REQUIRED)
  find_package(OpenSSL REQUIRED)
  find_package(LibArchive REQUIRED)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
  find_package(Threads REQUIRED)
  target_link_libraries(coreoflight PRIVATE
    skylanders_portal_figures
    skylanders_alchemy
    OpenGL::GL
    SDL3::SDL3
    CURL::libcurl
    OpenSSL::Crypto
    LibArchive::LibArchive
    PkgConfig::LIBUSB
    Threads::Threads
    ${CMAKE_DL_LIBS}
  )
  set_target_properties(coreoflight PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
endif()

target_link_libraries(coreoflight PRIVATE coreoflight_zarchive)

# The fallback font next to the exe (main.cpp LoadFont: where system UI fonts aren't there).
add_custom_command(TARGET coreoflight POST_BUILD
                   COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/fonts $<TARGET_FILE_DIR:coreoflight>/fonts)
if(MSVC)
  target_compile_options(coreoflight PRIVATE /W3 /utf-8)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(coreoflight PRIVATE -Wall -Wextra -Wno-unused-parameter -ffile-prefix-map=${CMAKE_SOURCE_DIR}/=)
endif()

# The disc check's own tests (disc_id.cpp, xiso.cpp; no window and no game data): a synthetic XEX2
# header and a synthetic XDVDFS image. The game lists stay in games.cpp, which needs the launcher's
# window; CheckDiscReport covers them against real discs (tests/README.md).
include(CTest)
if(BUILD_TESTING)
  add_executable(coreoflight_disc_id_test tests/disc_id_test.cpp src/disc_id.cpp src/xiso.cpp)
  target_include_directories(coreoflight_disc_id_test PRIVATE src ${PORTAL_DIR}/src)
  target_compile_features(coreoflight_disc_id_test PRIVATE cxx_std_20)
  if(WIN32)
    target_link_libraries(coreoflight_disc_id_test PRIVATE bcrypt)
  else()
    target_link_libraries(coreoflight_disc_id_test PRIVATE OpenSSL::Crypto Threads::Threads)
  endif()
  add_test(NAME disc_id COMMAND coreoflight_disc_id_test)
  # Which DLLs a game's exe needs and which are gone (Core of Light #146): synthetic PE images.
  add_executable(coreoflight_wiiu_manifest_test tests/wiiu_manifest_test.cpp src/wiiu_manifest.cpp)
  target_include_directories(coreoflight_wiiu_manifest_test PRIVATE src)
  target_compile_features(coreoflight_wiiu_manifest_test PRIVATE cxx_std_20)
  add_test(NAME wiiu_manifest COMMAND coreoflight_wiiu_manifest_test)

  add_executable(coreoflight_pe_imports_test tests/pe_imports_test.cpp src/pe_imports.cpp)
  target_include_directories(coreoflight_pe_imports_test PRIVATE src)
  target_compile_features(coreoflight_pe_imports_test PRIVATE cxx_std_20)
  add_test(NAME pe_imports COMMAND coreoflight_pe_imports_test)
  # The problem report's private words (private_words.h): a name only where it stands alone.
  add_executable(coreoflight_private_words_test tests/private_words_test.cpp)
  target_include_directories(coreoflight_private_words_test PRIVATE src)
  target_compile_features(coreoflight_private_words_test PRIVATE cxx_std_20)
  add_test(NAME private_words COMMAND coreoflight_private_words_test)
  # What a game's exit code means: a Linux signal's name (#135: 0x87, a bus error).
  # What of the co-op add-on's lines goes into a report (coop_report.h): numbers, nothing about who played.
  add_executable(coreoflight_coop_report_test tests/coop_report_test.cpp)
  target_include_directories(coreoflight_coop_report_test PRIVATE src)
  target_compile_features(coreoflight_coop_report_test PRIVATE cxx_std_20)
  add_test(NAME coop_report COMMAND coreoflight_coop_report_test)
  # Why two players' PCs don't find each other (coop_reason.h), from the add-on's NET lines.
  add_executable(coreoflight_coop_reason_test tests/coop_reason_test.cpp)
  target_include_directories(coreoflight_coop_reason_test PRIVATE src)
  target_compile_features(coreoflight_coop_reason_test PRIVATE cxx_std_20)
  add_test(NAME coop_reason COMMAND coreoflight_coop_reason_test)

  add_executable(coreoflight_exit_code_text_test tests/exit_code_text_test.cpp)
  target_include_directories(coreoflight_exit_code_text_test PRIVATE src)
  target_compile_features(coreoflight_exit_code_text_test PRIVATE cxx_std_20)
  add_test(NAME exit_code_text COMMAND coreoflight_exit_code_text_test)
  # The games' package list (package_list.h, ImaginatorsRecomp #19): a hand-made list read, written back, grown;
  # real lists can be given as arguments.
  add_executable(coreoflight_version_order_test tests/version_order_test.cpp src/version_order.cpp)
  target_include_directories(coreoflight_version_order_test PRIVATE src)
  target_compile_features(coreoflight_version_order_test PRIVATE cxx_std_20)
  add_test(NAME version_order COMMAND coreoflight_version_order_test)
  # The disc files' contents (disc_contents.h, SuperChargers #28): made-up lists, archives and a folder of the test's own.
  # A real disc folder can be given as an argument: every archive in it has to unpack.
  add_executable(coreoflight_disc_contents_test tests/disc_contents_test.cpp src/disc_contents.cpp src/archive_check.cpp
                 src/import_records.cpp src/sha256.cpp)
  target_include_directories(coreoflight_disc_contents_test PRIVATE src)
  target_compile_features(coreoflight_disc_contents_test PRIVATE cxx_std_20)
  if(WIN32)
    target_link_libraries(coreoflight_disc_contents_test PRIVATE skylanders_portal_figures skylanders_alchemy bcrypt)
  else()
    target_link_libraries(coreoflight_disc_contents_test PRIVATE skylanders_portal_figures skylanders_alchemy OpenSSL::Crypto Threads::Threads)
  endif()
  add_test(NAME disc_contents COMMAND coreoflight_disc_contents_test)
  # The groups the figure library marks in one go (mark_groups.h, #297), over the portal library's whole catalog.
  add_executable(coreoflight_mark_groups_test tests/mark_groups_test.cpp)
  target_include_directories(coreoflight_mark_groups_test PRIVATE src)
  target_link_libraries(coreoflight_mark_groups_test PRIVATE skylanders_portal_figures)
  target_compile_features(coreoflight_mark_groups_test PRIVATE cxx_std_20)
  add_test(NAME mark_groups COMMAND coreoflight_mark_groups_test)

  # A figure file changed on the library's Edit page (figure_edit_file.h): its backup, the way back, what is refused.
  # Made-up figures in a folder of the test's own.
  add_executable(coreoflight_figure_edit_test tests/figure_edit_file_test.cpp src/figure_edit_file.cpp
                 ${COREOFLIGHT_PLATFORM_SOURCES})
  target_include_directories(coreoflight_figure_edit_test PRIVATE src)
  target_compile_features(coreoflight_figure_edit_test PRIVATE cxx_std_20)
  if(WIN32)
    target_link_libraries(coreoflight_figure_edit_test PRIVATE skylanders_portal_figures bcrypt)
  else()
    target_link_libraries(coreoflight_figure_edit_test PRIVATE skylanders_portal_figures LibArchive::LibArchive OpenSSL::Crypto
                          Threads::Threads)
  endif()
  add_test(NAME figure_edit COMMAND coreoflight_figure_edit_test)

  # Which game's font a page of the launcher has (game_font.h): Dear ImGui without a window and made-up fonts; pairs of a
  # game key and a disc folder can be given as more arguments.
  add_executable(coreoflight_game_font_test tests/game_font_test.cpp src/game_font.cpp src/game_font_files.cpp
                 src/game_font_later.cpp ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp
                 ${IMGUI_DIR}/imgui_widgets.cpp)
  target_include_directories(coreoflight_game_font_test PRIVATE src ${IMGUI_DIR})
  target_link_libraries(coreoflight_game_font_test PRIVATE skylanders_alchemy)
  target_compile_features(coreoflight_game_font_test PRIVATE cxx_std_20)
  add_test(NAME game_font COMMAND coreoflight_game_font_test ${CMAKE_CURRENT_SOURCE_DIR}/fonts)

  # The system's fonts behind the launcher's (name_font.h): Dear ImGui without a window; damaged and missing fonts.
  add_executable(coreoflight_name_font_test tests/name_font_test.cpp src/name_font.cpp ${IMGUI_DIR}/imgui.cpp
                 ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp)
  target_include_directories(coreoflight_name_font_test PRIVATE src ${IMGUI_DIR})
  target_compile_features(coreoflight_name_font_test PRIVATE cxx_std_20)
  add_test(NAME name_font COMMAND coreoflight_name_font_test ${CMAKE_CURRENT_SOURCE_DIR}/fonts)

  add_executable(coreoflight_ds3_setup_error_test tests/ds3_setup_error_test.cpp)
  target_include_directories(coreoflight_ds3_setup_error_test PRIVATE src)
  target_compile_features(coreoflight_ds3_setup_error_test PRIVATE cxx_std_20)
  add_test(NAME ds3_setup_error COMMAND coreoflight_ds3_setup_error_test)
  add_executable(coreoflight_package_list_test tests/package_list_test.cpp src/package_list.cpp)
  target_include_directories(coreoflight_package_list_test PRIVATE src)
  target_compile_features(coreoflight_package_list_test PRIVATE cxx_std_20)
  add_test(NAME package_list COMMAND coreoflight_package_list_test)
  # Which Linux graphics card is the games' one: an NVIDIA card over a Ryzen's graphics (#163).
  add_executable(coreoflight_gpu_card_pick_test tests/gpu_card_pick_test.cpp)
  target_include_directories(coreoflight_gpu_card_pick_test PRIVATE src)
  target_compile_features(coreoflight_gpu_card_pick_test PRIVATE cxx_std_20)
  add_test(NAME gpu_card_pick COMMAND coreoflight_gpu_card_pick_test)
  # Which graphics cards get 1x in a new game, and which the smaller picture as well: names from players' logs.
  add_executable(coreoflight_gpu_names_test tests/gpu_names_test.cpp src/gpu_names.cpp)
  target_include_directories(coreoflight_gpu_names_test PRIVATE src)
  target_compile_features(coreoflight_gpu_names_test PRIVATE cxx_std_20)
  add_test(NAME gpu_names COMMAND coreoflight_gpu_names_test)
  # The preset a game's settings are now (game_settings.h PresetNow).
  add_executable(coreoflight_preset_now_test tests/preset_now_test.cpp)
  target_include_directories(coreoflight_preset_now_test PRIVATE src)
  target_compile_features(coreoflight_preset_now_test PRIVATE cxx_std_20)
  add_test(NAME preset_now COMMAND coreoflight_preset_now_test)
  # Which cached release assets belong to this build's platform and architecture (#134).
  add_executable(coreoflight_asset_platform_test tests/asset_platform_test.cpp)
  target_include_directories(coreoflight_asset_platform_test PRIVATE src)
  target_compile_definitions(coreoflight_asset_platform_test PRIVATE COREOFLIGHT_LINUX_ARCH="${COREOFLIGHT_LINUX_ARCH}")
  target_compile_features(coreoflight_asset_platform_test PRIVATE cxx_std_20)
  add_test(NAME asset_platform COMMAND coreoflight_asset_platform_test)
  # The update extractor's containment (platform.cpp ExtractArchive): synthetic tarballs only.
  if(NOT WIN32)
    add_executable(coreoflight_archive_extract_test tests/archive_extract_test.cpp ${COREOFLIGHT_PLATFORM_SOURCES})
    target_include_directories(coreoflight_archive_extract_test PRIVATE src ${PORTAL_DIR}/src)
    target_compile_features(coreoflight_archive_extract_test PRIVATE cxx_std_20)
    target_link_libraries(coreoflight_archive_extract_test PRIVATE LibArchive::LibArchive OpenSSL::Crypto Threads::Threads)
    add_test(NAME archive_extract COMMAND coreoflight_archive_extract_test)
  endif()
  # Saves and their copies (saves.cpp) after a crash in the middle of saving (#255): folders the test makes itself.
  add_executable(coreoflight_saves_test tests/saves_test.cpp src/saves.cpp ${COREOFLIGHT_PLATFORM_SOURCES})
  target_include_directories(coreoflight_saves_test PRIVATE src ${PORTAL_DIR}/src)
  target_compile_features(coreoflight_saves_test PRIVATE cxx_std_20)
  if(WIN32)
    target_link_libraries(coreoflight_saves_test PRIVATE bcrypt)
  else()
    target_link_libraries(coreoflight_saves_test PRIVATE LibArchive::LibArchive OpenSSL::Crypto Threads::Threads)
  endif()
  add_test(NAME saves COMMAND coreoflight_saves_test)
  # One game's saves out and in (data_transfer.cpp #161), Imaginators' photos with them: folders the test makes itself.
  add_executable(coreoflight_data_transfer_test tests/data_transfer_test.cpp src/data_transfer.cpp src/saves.cpp
                 ${COREOFLIGHT_PLATFORM_SOURCES})
  target_include_directories(coreoflight_data_transfer_test PRIVATE src ${PORTAL_DIR}/src)
  target_link_libraries(coreoflight_data_transfer_test PRIVATE skylanders_portal_figures)
  target_compile_features(coreoflight_data_transfer_test PRIVATE cxx_std_20)
  if(WIN32)
    target_link_libraries(coreoflight_data_transfer_test PRIVATE bcrypt)
  else()
    target_link_libraries(coreoflight_data_transfer_test PRIVATE LibArchive::LibArchive OpenSSL::Crypto Threads::Threads)
  endif()
  add_test(NAME data_transfer COMMAND coreoflight_data_transfer_test)
  # The portable update's ZIP reader (portable.cpp ReadZipFiles): synthetic ZIPs only.
  add_executable(coreoflight_portable_zip_test tests/portable_package_test.cpp src/portable.cpp
                 ${COREOFLIGHT_PLATFORM_SOURCES} src/hub_log.cpp)
  target_include_directories(coreoflight_portable_zip_test PRIVATE src ${PORTAL_DIR}/src)
  target_compile_features(coreoflight_portable_zip_test PRIVATE cxx_std_20)
  target_compile_definitions(coreoflight_portable_zip_test PRIVATE COREOFLIGHT_LINUX_ARCH="${COREOFLIGHT_LINUX_ARCH}")
  if(WIN32)
    target_link_libraries(coreoflight_portable_zip_test PRIVATE bcrypt)
  else()
    target_link_libraries(coreoflight_portable_zip_test PRIVATE LibArchive::LibArchive OpenSSL::Crypto Threads::Threads)
  endif()
  add_test(NAME portable_zip COMMAND coreoflight_portable_zip_test)
  # The .wua unpacking for the Wii U figures (wua_unpack.cpp, #166): archives the test writes itself with ZArchive's
  # writer on zstd's encoder (only here).
  file(GLOB COREOFLIGHT_ZSTD_ENCODER ${ZSTD_LIB_DIR}/compress/*.c)
  add_library(coreoflight_zarchive_writer STATIC ${ZARCHIVE_DIR}/src/zarchivewriter.cpp ${ZARCHIVE_DIR}/src/sha_256.c
              ${COREOFLIGHT_ZSTD_ENCODER})
  target_link_libraries(coreoflight_zarchive_writer PUBLIC coreoflight_zarchive)
  coreoflight_zstd_flags(coreoflight_zarchive_writer)
  add_executable(coreoflight_wua_unpack_test tests/wua_unpack_test.cpp src/wua_unpack.cpp
                 ${COREOFLIGHT_PLATFORM_SOURCES} src/hub_log.cpp)
  target_include_directories(coreoflight_wua_unpack_test PRIVATE src ${PORTAL_DIR}/src)
  target_compile_definitions(coreoflight_wua_unpack_test PRIVATE COREOFLIGHT_LINUX_ARCH="${COREOFLIGHT_LINUX_ARCH}")
  target_link_libraries(coreoflight_wua_unpack_test PRIVATE coreoflight_zarchive_writer)
  if(WIN32)
    target_link_libraries(coreoflight_wua_unpack_test PRIVATE bcrypt)
  else()
    target_link_libraries(coreoflight_wua_unpack_test PRIVATE LibArchive::LibArchive OpenSSL::Crypto Threads::Threads)
  endif()
  add_test(NAME wua_unpack COMMAND coreoflight_wua_unpack_test)
  # The English messages from outside the launcher in plain words, both languages (plain_errors.cpp, error_text.h), with
  # the library's own mod reader and folder copy making them: folders the test makes itself.
  add_executable(coreoflight_plain_errors_test tests/plain_errors_test.cpp src/plain_errors.cpp
                 ${PORTAL_DIR}/src/portal/mod_list.cpp ${PORTAL_DIR}/src/portal/mod_words.cpp)
  target_include_directories(coreoflight_plain_errors_test PRIVATE src ${PORTAL_DIR}/src)
  target_link_libraries(coreoflight_plain_errors_test PRIVATE skylanders_portal_figures)
  target_compile_features(coreoflight_plain_errors_test PRIVATE cxx_std_20)
  add_test(NAME plain_errors COMMAND coreoflight_plain_errors_test)
  # The packed title updates (stfs.cpp, title_update_import.cpp): packages the test makes itself.
  add_executable(coreoflight_title_update_test tests/title_update_import_test.cpp src/title_update_import.cpp src/stfs.cpp
                 src/xiso.cpp ${COREOFLIGHT_PLATFORM_SOURCES} src/hub_log.cpp)
  target_include_directories(coreoflight_title_update_test PRIVATE src ${PORTAL_DIR}/src)
  target_compile_features(coreoflight_title_update_test PRIVATE cxx_std_20)
  target_compile_definitions(coreoflight_title_update_test PRIVATE COREOFLIGHT_LINUX_ARCH="${COREOFLIGHT_LINUX_ARCH}")
  if(WIN32)
    target_link_libraries(coreoflight_title_update_test PRIVATE bcrypt)
  else()
    target_link_libraries(coreoflight_title_update_test PRIVATE LibArchive::LibArchive OpenSSL::Crypto Threads::Threads)
  endif()
  add_test(NAME title_update COMMAND coreoflight_title_update_test)
  # The game language a new game setup gets from the launcher (setup_language.h, #239).
  add_executable(coreoflight_setup_language_test tests/setup_language_test.cpp)
  target_include_directories(coreoflight_setup_language_test PRIVATE src)
  add_test(NAME setup_language COMMAND coreoflight_setup_language_test)
  # The graphics settings of all games at once (shared_graphics.h): which games take a value, no files and no window.
  add_executable(coreoflight_shared_graphics_test tests/shared_graphics_test.cpp src/shared_graphics.cpp)
  target_include_directories(coreoflight_shared_graphics_test PRIVATE src)
  target_compile_features(coreoflight_shared_graphics_test PRIVATE cxx_std_20)
  add_test(NAME shared_graphics COMMAND coreoflight_shared_graphics_test)
  # One setting into a settings file, the rest of it as it was (settings_file.h): files the test makes itself.
  # Texts go through skylanders-portal's portal/texts.h (src/launcher_texts.h); without a language set they are English.
  foreach(test disc_id coop_reason ds3_setup_error saves wua_unpack title_update shared_graphics portable_zip)
    target_link_libraries(coreoflight_${test}_test PRIVATE skylanders_portal_figures)
  endforeach()
  # Every text in the code has a line in every language file, or stands in lang/known_gaps.txt.
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME language_files COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/lang/check.py" --lib "${PORTAL_DIR}")
  endif()
  add_executable(coreoflight_settings_file_test tests/settings_file_test.cpp src/settings_file.cpp)
  target_include_directories(coreoflight_settings_file_test PRIVATE src)
  target_compile_features(coreoflight_settings_file_test PRIVATE cxx_std_20)
  add_test(NAME settings_file COMMAND coreoflight_settings_file_test)
  # Small rules about profiles (profile_rules.h, header only), no window.
  add_executable(coreoflight_profile_rules_test tests/profile_rules_test.cpp)
  target_include_directories(coreoflight_profile_rules_test PRIVATE src)
  target_compile_features(coreoflight_profile_rules_test PRIVATE cxx_std_20)
  add_test(NAME profile_rules COMMAND coreoflight_profile_rules_test)
  add_executable(coreoflight_card_lift_test tests/card_lift_test.cpp)
  target_include_directories(coreoflight_card_lift_test PRIVATE src)
  add_test(NAME card_lift COMMAND coreoflight_card_lift_test)
  # The Linux game install/update transaction (games.cpp, game_install.h): synthetic packages in a
  # scratch folder, no game or user data.
  if(NOT WIN32)
    add_executable(coreoflight_game_install_test tests/game_install_test.cpp)
    target_include_directories(coreoflight_game_install_test PRIVATE src)
    target_compile_features(coreoflight_game_install_test PRIVATE cxx_std_20)
    add_test(NAME game_install COMMAND coreoflight_game_install_test)
  endif()
endif()
