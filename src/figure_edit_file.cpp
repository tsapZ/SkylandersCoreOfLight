#include "figure_edit_file.h"

#include <optional>
#include <span>

#include "platform.h"
#include "portal/edited_figures.h"
#include "portal/figures_folder_use.h"
#include "portal/shared_files.h"

namespace coreoflight {

namespace sp = skylanders::portal;

FigureEditFile::Refusal FigureEditFile::Open(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  *this = FigureEditFile{};
  file_ = file;
  figures_dir_ = figures_dir;
  if (IsRealToySubpath(file)) return Refusal::kRealToy;
  const std::optional<sp::FigureData> data = sp::LoadFigureFile(file);
  if (!data) return Refusal::kUnreadable;
  data_ = *data;
  layout_ = sp::UpgradeLayoutOf(sp::ReadFigureId(data_));
  kind_ = sp::WhyNotEditable(data_);
  if (kind_ != sp::EditRefusal::kNone) return Refusal::kKind;
  const std::optional<sp::FigureEdit> edit = sp::ReadFigureEdit(data_);
  if (!edit) return Refusal::kUnreadable;
  now_ = *edit;
  return Refusal::kNone;
}

bool FigureEditFile::Meanwhile() const {
  const std::optional<sp::FigureData> there = sp::LoadFigureFile(file_);
  return !there || *there != data_;
}

bool FigureEditFile::Mark(const sp::FigureEdit& edit) {
  if (!sp::EditsProgress(now_, edit)) return true;
  if (sp::ReadEditedFigures(figures_dir_).contains(sp::EditedFigureKey(data_))) return true;
  if (!sp::SetFigureEdited(figures_dir_, data_, true)) return false;
  marked_ = true;
  // What was edited stays its own: shared, it would give its level and gold to every version of the Skylander. The note is
  // there before the file changes, so a running game never shares it in between.
  if (!sp::IsLeftOutOfSharedProgress(file_, figures_dir_)) {
    if (!sp::LeaveOutOfSharedProgress(std::span(&file_, 1), figures_dir_, true)) {
      Unmark();
      return false;
    }
    left_out_ = true;
  }
  return true;
}

void FigureEditFile::Unmark() {
  if (marked_ && sp::SetFigureEdited(figures_dir_, data_, false)) marked_ = false;
  if (left_out_) {
    sp::FiguresFolderUse use(figures_dir_);
    if (sp::TakeBackIntoSharedProgress(file_, use, figures_dir_)) left_out_ = false;
  }
}

FigureEditFile::Result FigureEditFile::Save(const sp::FigureEdit& edit) {
  if (IsRealToySubpath(file_)) return Result::kNotAllowed;
  if (Meanwhile()) return Result::kMeanwhile;
  const std::optional<sp::FigureData> next = sp::WriteFigureEdit(data_, edit);
  if (!next) return Result::kNotAllowed;
  if (*next == data_) return Result::kDone;
  std::filesystem::path backup = backup_;
  if (backup.empty()) {
    backup = sp::BackUpFigureFile(file_, sp::FigureBackupDir(file_, figures_dir_));
    if (backup.empty()) return Result::kNoBackup;
  }
  // On the list before the file changes: an edited figure the games don't know of must not be there.
  const bool was_marked = marked_;
  if (!Mark(edit)) return Result::kNotWritten;
  if (!sp::SaveFigureFileAtomic(file_, *next)) {
    if (!was_marked) Unmark();
    return Result::kNotWritten;
  }
  if (backup_.empty()) {
    backup_ = backup;
    before_ = data_;
  }
  data_ = *next;
  now_ = edit;
  return Result::kDone;
}

FigureEditFile::Result FigureEditFile::Undo() {
  if (backup_.empty()) return Result::kDone;
  if (Meanwhile()) return Result::kMeanwhile;
  // Only what the page itself put there: a backup somebody changed or took away isn't it.
  const std::optional<sp::FigureData> kept = sp::LoadFigureFile(backup_);
  if (!kept || *kept != before_) return Result::kNoBackup;
  if (!sp::RestoreFigureBackup(backup_, file_, sp::FigureBackupDir(file_, figures_dir_))) return Result::kNotWritten;
  data_ = before_;
  Unmark();
  now_ = sp::ReadFigureEdit(data_).value_or(sp::FigureEdit{});
  backup_.clear();
  return Result::kDone;
}

}  // namespace coreoflight
