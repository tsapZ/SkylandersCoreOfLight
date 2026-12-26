#pragma once

// One figure file while the library's Edit page has it open: read, backed up before the first change, written, and put
// back from that backup. Only files in the figure folder; copies of real toys (Figures\real) are never changed.

#include <filesystem>
#include <string>

#include "portal/figure_edit.h"
#include "portal/figure_file.h"

namespace coreoflight {

class FigureEditFile {
 public:
  enum class Refusal { kNone, kUnreadable, kRealToy, kKind };  // kKind: skylanders-portal says no (WhyNotEditable)
  Refusal Open(const std::filesystem::path& file, const std::filesystem::path& figures_dir);
  skylanders::portal::EditRefusal kind() const { return kind_; }

  // What is on the figure as the file has it, and what of it this kind of toy has.
  const skylanders::portal::FigureEdit& now() const { return now_; }
  const skylanders::portal::UpgradeLayout& layout() const { return layout_; }

  enum class Result {
    kDone,
    kMeanwhile,   // something else wrote the file since: nothing written, Open it again
    kNoBackup,    // it couldn't be backed up: nothing written
    kNotAllowed,  // outside the games' rules: nothing written
    kNotWritten,
  };
  Result Save(const skylanders::portal::FigureEdit& edit);
  // The figure as it was before this page's first save, from the backup of it. The edited one is backed up too.
  bool can_undo() const { return !backup_.empty(); }
  Result Undo();

 private:
  bool Meanwhile() const;

  // Puts it on the list of edited figures (portal/edited_figures.h), where the games see that it counts as a cheat, or takes
  // off what this page put there. With that it keeps its own progress when versions of a Skylander share theirs.
  bool Mark(const skylanders::portal::FigureEdit& edit);
  void Unmark(bool list, bool shared);

  std::filesystem::path file_, figures_dir_, backup_;
  bool marked_ = false;    // this page put it on the list
  bool left_out_ = false;  // this page took it out of the shared progress (portal/shared_files.h)
  skylanders::portal::FigureData data_{};
  skylanders::portal::FigureData before_{};  // what the backup holds
  skylanders::portal::FigureEdit now_;
  skylanders::portal::UpgradeLayout layout_;
  skylanders::portal::EditRefusal kind_ = skylanders::portal::EditRefusal::kNone;
};

}  // namespace coreoflight
