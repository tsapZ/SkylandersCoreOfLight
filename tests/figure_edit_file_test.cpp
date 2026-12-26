// figure_edit_file.h: a figure file saved, backed up once, put back, and the files that are left alone.

#include <cstdio>
#include <filesystem>
#include <system_error>

#include "figure_edit_file.h"
#include "portal/edited_figures.h"
#include "portal/figure_file.h"
#include "portal/shared_files.h"

namespace fs = std::filesystem;
namespace sp = skylanders::portal;
using coreoflight::FigureEditFile;

namespace {
int g_failures = 0;
#define CHECK(cond)                                              \
  do {                                                           \
    if (!(cond)) {                                               \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++g_failures;                                              \
    }                                                            \
  } while (0)
}  // namespace

int main() {
  std::error_code ec;
  const fs::path root = fs::temp_directory_path() / "coreoflight_figure_edit_test";
  fs::remove_all(root, ec);
  const fs::path figures = root / "Figures", file = figures / "Test" / "Somebody.dump";
  fs::create_directories(file.parent_path());
  fs::create_directories(figures / "real");
  const sp::FigureData fresh = sp::CreateBlankFigure(16, 0, {1, 2, 3, 4});
  CHECK(sp::SaveFigureFileAtomic(file, fresh));
  const fs::path backups = sp::FigureBackupDir(file, figures);

  // Two saves, one backup: the figure as it was before the first.
  FigureEditFile page;
  CHECK(page.Open(file, figures) == FigureEditFile::Refusal::kNone);
  CHECK(page.now() == sp::FigureEdit{} && !page.can_undo());
  sp::FigureEdit edit = page.now();
  CHECK(page.Save(edit) == FigureEditFile::Result::kDone);  // nothing changed: nothing written, no backup
  CHECK(sp::ListFigureBackups(backups).empty());
  const auto listed = [&] { return sp::ReadEditedFigures(figures).contains(sp::EditedFigureKey(fresh)); };
  CHECK(!listed());
  edit.gold = 500;
  CHECK(page.Save(edit) == FigureEditFile::Result::kDone);
  CHECK(page.now() == edit && page.can_undo() && listed());
  CHECK(sp::IsLeftOutOfSharedProgress(file, figures));  // its other versions do not get what was edited
  sp::SetLevel(edit, 12);
  CHECK(page.Save(edit) == FigureEditFile::Result::kDone);
  CHECK(sp::ListFigureBackups(backups).size() == 1);
  CHECK(sp::LoadFigureFile(sp::ListFigureBackups(backups).front()) == fresh);
  const auto saved = sp::LoadFigureFile(file);
  CHECK(saved && sp::ReadFigureEdit(*saved) == edit);

  // Outside the rules: the file stays.
  sp::FigureEdit wrong = edit;
  wrong.gold = 65001;
  CHECK(page.Save(wrong) == FigureEditFile::Result::kNotAllowed);
  CHECK(sp::LoadFigureFile(file) == saved);

  // Undo: the first state again, and a second undo does nothing.
  CHECK(page.Undo() == FigureEditFile::Result::kDone);
  CHECK(sp::LoadFigureFile(file) == fresh && page.now() == sp::FigureEdit{} && !page.can_undo());
  CHECK(page.Undo() == FigureEditFile::Result::kDone && sp::LoadFigureFile(file) == fresh);
  CHECK(!listed() && !sp::IsLeftOutOfSharedProgress(file, figures));
  // A nickname is only looks: not on the list. A figure that was on it before stays there after an undo.
  edit = page.now();
  edit.nickname = "Blub";
  CHECK(page.Save(edit) == FigureEditFile::Result::kDone && !listed());
  CHECK(sp::SetFigureEdited(figures, fresh, true));
  edit.gold = 3;
  CHECK(page.Save(edit) == FigureEditFile::Result::kDone && sp::IsLeftOutOfSharedProgress(file, figures));  // also when it was on the list
  CHECK(page.Undo() == FigureEditFile::Result::kDone && listed() && !sp::IsLeftOutOfSharedProgress(file, figures));
  CHECK(sp::SetFigureEdited(figures, fresh, false));

  // Something else wrote the file meanwhile: neither a save nor an undo goes over it.
  edit = page.now();
  edit.gold = 1;
  CHECK(page.Save(edit) == FigureEditFile::Result::kDone && page.can_undo());
  CHECK(sp::SaveFigureFileAtomic(file, *saved));
  edit.gold = 2;
  CHECK(page.Save(edit) == FigureEditFile::Result::kMeanwhile);
  CHECK(page.Undo() == FigureEditFile::Result::kMeanwhile);
  CHECK(sp::LoadFigureFile(file) == saved);

  // No backup possible (a file where its folder would be): nothing is written.
  fs::remove_all(root / "Backups", ec);
  { std::FILE* f = std::fopen((root / "Backups").string().c_str(), "wb"); if (f) std::fclose(f); }
  CHECK(page.Open(file, figures) == FigureEditFile::Refusal::kNone);
  edit = page.now();
  edit.gold = 7;
  CHECK(page.Save(edit) == FigureEditFile::Result::kNoBackup);
  CHECK(sp::LoadFigureFile(file) == saved);

  // Left alone: a real toy's copy, other kinds, what is no figure.
  const fs::path real = figures / "real" / "Somebody 04030201.dump";
  CHECK(sp::SaveFigureFileAtomic(real, fresh));
  CHECK(page.Open(real, figures) == FigureEditFile::Refusal::kRealToy);
  CHECK(page.Save(edit) == FigureEditFile::Result::kNotAllowed && sp::LoadFigureFile(real) == fresh);
  const fs::path sensei = figures / "Sensei.dump";
  CHECK(sp::SaveFigureFileAtomic(sensei, sp::CreateBlankFigure(601, 0, {1, 2, 3, 4})));
  CHECK(page.Open(sensei, figures) == FigureEditFile::Refusal::kKind && page.kind() == sp::EditRefusal::kImaginators);
  CHECK(page.Open(figures / "Nobody.dump", figures) == FigureEditFile::Refusal::kUnreadable);

  fs::remove_all(root, ec);
  if (!g_failures) std::printf("all figure_edit tests passed\n");
  return g_failures ? 1 : 0;
}
