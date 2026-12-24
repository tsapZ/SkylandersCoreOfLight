#pragma once

// The POSIX shell program that installs or updates one recompiled game (games.cpp
// StartGameInstall), kept here so a test can run it on synthetic packages without the window.
//
// The install folder itself is never moved, and neither is its own data: the top-level rom and
// saves folders stay exactly where they are for every update and every recovery, so a sparse or
// large ROM and the saves keep their device and inode, a link stays a link, and a killed run can
// never hide or lose them. A symlinked install is resolved first, and the lock, staging and
// rollback folders live inside the resolved folder, so a symlinked path and its real path share
// one lock and every rename stays on the same filesystem and mount even when the install is a
// bind mount. A fresh install locks beside the folder, then re-checks for a folder that appeared
// while it waited.
//
// The package is extracted and checked in a private staging folder: it may not ship rom or saves,
// every entry it installs is a plain file or folder, and a folder it writes into is a real
// directory in the stage, never a link, so no write can leave the staged tree. A top-level folder
// the package updates is first copied from the install into the stage (cp -a --reflink=auto) so
// files the owner added inside it are kept.
//
// The commit swaps only the package's top-level entries, one at a time: a regular file is kept as
// a hardlink in the rollback folder (or copied to a private temporary, synced, and renamed into
// rollback when hardlinks are unavailable, and symlinks follow the same staged copy path) and
// replaced atomically with mv -f -T, so the exe is never missing and a rollback entry is never
// partial; a folder is moved aside first. A manifest and a commit marker are written and synced
// before the first move, and the install filesystem is flushed before dropping the commit marker,
// so the next run can put back an interrupted commit whether it stopped mid-stage, mid-commit or
// mid-recovery; recovery is idempotent, it recognises the untouched original hardlink and restores
// a replaced file atomically, and the rollback folder only ever holds program files, so deleting
// it after a finished commit is always safe. A fresh install stages next to the folder, flushes
// the stage, and renames it into place.
//
// TERM, INT and HUP are ignored while committing and while recovering so a signal cannot start a
// racing EXIT-trap recovery under bash; a hard SIGKILL (such as the launcher's 200 ms escalation
// after SIGTERM) stops the shell without running the trap, leaving the lock on any child and the
// marker on disk for idempotent recovery on the next run. Those signals stay catchable while a
// package is unpacked.
//
// The game's settings file is kept in the private work folder (not in the staged package tree)
// before the commit and put back afterwards, so a package entry with the same name cannot replace
// it; a settings link stays a link. Only a new install's own settings are edited, inside its
// existing Game table. An update is refused while the game is running, except for the launcher's
// own hidden helper runs (settings schema, picture and title music export, figure checks); old
// .extract.?????? folders a former release left behind are cleared best-effort when they hold no
// game data or *.keep settings backup. A failed copy or commit leaves the live folder as it was,
// and a failed run leaves an actionable "ROM: ..." line in the setup log, which the launcher's
// GameInstallError surfaces.

namespace coreoflight {

// Split into adjacent raw literals so every compiler (including MSVC's 16,380-byte cap per
// string literal) compiles it cleanly.
inline constexpr char kGameInstallScript[] =
    R"COLINSTALL(set -e
archive="$1"; dest="$2"; toml="$3"; ver="$4"; scale="$5"; lang="$6"; res="$7"; log="$8"; exe="$9"
fastest_scene="${10}"
parent=$(dirname "$dest")
base=$(basename "$dest")

step=starting
reported=0
preserve=0
fail() {
  printf "ROM: %s\n" "$1" >>"$log"
  reported=1
  exit 1
}

# The Linux launcher depends on util-linux's flock(1). The per-target lock keeps two updates of the
# same folder from sharing its staging and rollback folders; the kernel releases it when the run
# exits, so a killed update never leaves the folder locked.
if ! command -v flock >/dev/null 2>&1; then
  fail "flock (util-linux) is needed to install a game"
fi

# Never replace the install folder: resolve a symlinked one first, so the lock, the staging and
# rollback folders and every rename are inside the real folder, on its filesystem and mount, and a
# symlinked path and its real path take the same lock.
dest_exists=0
if [ -d "$dest" ]; then
  dest_exists=1
  real_dest=$(cd -P "$dest" && pwd -P) || fail "the install folder $dest could not be resolved"
  lock="$real_dest/.coreoflight-lock"
  work="$real_dest/.coreoflight-extract"
  rollback="$real_dest/.coreoflight-rollback"
elif [ -e "$dest" ] || [ -L "$dest" ]; then
  fail "$dest exists but is not a folder"
else
  # No folder yet: lock and stage beside it on the same filesystem, then rename the finished stage
  # into place. The folder's own name is the base name for these private siblings.
  mkdir -p "$parent"
  real_parent=$(cd -P "$parent" && pwd -P) || fail "the folder $parent could not be resolved"
  real_dest="$real_parent/$base"
  lock="$real_parent/.$base.lock"
  work="$real_parent/.$base.extract"
  rollback=""
fi
exec 9>>"$lock"
if ! flock -n 9; then
  fail "another install or update of $base is already running"
fi
# A fresh install may have been created while this run waited for its lock; switch to the folder's
# own lock so it shares one with every later update of that folder.
if [ "$dest_exists" -eq 0 ] && [ -d "$dest" ]; then
  dest_exists=1
  real_dest=$(cd -P "$dest" && pwd -P) || fail "the install folder $dest could not be resolved"
  lock="$real_dest/.coreoflight-lock"
  exec 9>>"$lock"
  if ! flock -n 9; then
    fail "another install or update of $base is already running"
  fi
  work="$real_dest/.coreoflight-extract"
  rollback="$real_dest/.coreoflight-rollback"
fi
stage="$work/stage"

# Refuse while the game is running: its files must not be replaced under it. The launcher also runs
# the exe in hidden helper modes while it is open (settings schema, picture and title music export,
# figure checks); those runs do not hold the game's data and must not block an update.
step=checking_the_game
if [ "$dest_exists" -eq 1 ] && [ -d /proc ]; then
  game_path=$(readlink -f "$real_dest/$exe" 2>/dev/null || true)
  if [ -n "$game_path" ]; then
    for running in /proc/[0-9]*/exe; do
      [ -e "$running" ] || continue
      running_path=$(readlink "$running" 2>/dev/null) || continue
      running_path=${running_path%" (deleted)"}
      if [ "$running_path" = "$game_path" ]; then
        pid_dir=${running%/exe}
        if [ -r "$pid_dir/cmdline" ] &&
           tr '\0' '\n' <"$pid_dir/cmdline" 2>/dev/null |
             grep -qE '^--(settings_schema|export_pictures|export_title_music|check_figures)='; then
          continue
        fi
        [ -e "$running" ] || continue
        fail "$base is running; close the game before installing"
      fi
    done
  fi
fi

# The commit's manifest lists every top-level entry it installs, and 'added' the ones the install
# did not have before. Recovery restores an old entry from the rollback folder, removes a new
# entry only when the stage no longer has it (so it was moved into the install), and never touches
# rom or saves. It is idempotent: a run killed during recovery leaves a state the next run finishes.
)COLINSTALL"
    R"COLINSTALL(in_list() {
  [ -f "$2" ] && grep -Fqx -- "$1" "$2" 2>/dev/null
}

recover_install() {
  if [ -d "$work" ] && [ -f "$work/committing" ] && [ -f "$work/manifest" ]; then
    while IFS= read -r name; do
      [ -n "$name" ] || continue
      case "$name" in
        rom|saves|.coreoflight-lock|.|..) continue ;;
      esac
      if [ -n "$rollback" ] && { [ -e "$rollback/$name" ] || [ -L "$rollback/$name" ]; }; then
        if [ ! -L "$rollback/$name" ] && [ ! -L "$real_dest/$name" ] &&
           [ "$rollback/$name" -ef "$real_dest/$name" ]; then
          # Killed between the hardlink and the atomic swap: the install still holds the original
          # file, so only the rollback link is left to drop (GNU mv refuses a same-inode rename).
          rm -f -- "$rollback/$name" || return 1
        elif { [ ! -d "$rollback/$name" ] || [ -L "$rollback/$name" ]; } &&
             { [ ! -d "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; } &&
             { [ -e "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; }; then
          # Killed after the swap: restore the old file in one atomic rename, so it is never gone.
          mv -f -T -- "$rollback/$name" "$real_dest/$name" || return 1
        else
          if [ -e "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; then
            rm -rf -- "$real_dest/$name" || return 1
          fi
          mv -T -- "$rollback/$name" "$real_dest/$name" || return 1
        fi
      elif in_list "$name" "$work/added" && [ ! -e "$stage/$name" ] && [ ! -L "$stage/$name" ]; then
        if [ -e "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; then
          rm -rf -- "$real_dest/$name" || return 1
        fi
      fi
    done <"$work/manifest"
    sync -f "$real_dest" 2>/dev/null || sync
    rm -f -- "$work/committing" || return 1
    sync "$work" 2>/dev/null || sync
  fi
  if [ -n "$rollback" ] && [ -d "$rollback" ]; then
    rm -rf -- "$rollback" || return 1
  fi
  if [ -d "$work" ]; then
    rm -rf -- "$work" || return 1
  fi
  return 0
}

cleanup() {
  status=$?
  trap '' TERM INT HUP
  if [ "$preserve" -eq 0 ] && ! recover_install; then
    preserve=1
    printf "ROM: the interrupted update in %s could not be rolled back\n" "$real_dest" >>"$log"
  fi
  if [ "$status" -ne 0 ] && [ "$reported" -eq 0 ]; then
    printf "ROM: installation stopped while %s\n" "$step" >>"$log"
  fi
  exit "$status"
}
trap cleanup EXIT

# Finish or undo a run this folder's last update left behind before changing anything. Ignoring
# TERM/INT/HUP prevents a racing EXIT-trap recovery under bash; a later SIGKILL leaves the marker
# for the next run.
trap '' TERM INT HUP
step=recovering
if ! recover_install; then
  preserve=1
  fail "the interrupted update in $real_dest could not be rolled back"
fi
# An earlier release staged in mktemp .extract.?????? folders inside the install and kept the
# player's settings in *.keep during its copy. Clear those folders best-effort only when they hold
# no rom, saves, or *.keep backup.
if [ "$dest_exists" -eq 1 ]; then
  for legacy in "$real_dest"/.extract.??????; do
    [ -d "$legacy" ] && [ ! -L "$legacy" ] || continue
    if { [ -e "$legacy/rom" ] || [ -L "$legacy/rom" ]; } ||
       { [ -e "$legacy/saves" ] || [ -L "$legacy/saves" ]; } ||
       { [ -e "$legacy/files/rom" ] || [ -L "$legacy/files/rom" ]; } ||
       { [ -e "$legacy/files/saves" ] || [ -L "$legacy/files/saves" ]; }; then
      continue
    fi
    has_keep=0
    for kept in "$legacy"/*.keep; do
      if [ -e "$kept" ] || [ -L "$kept" ]; then
        has_keep=1
        break
      fi
    done
    [ "$has_keep" -eq 0 ] || continue
    rm -rf -- "$legacy" 2>/dev/null || true
  done
  # A fresh install stages beside the folder; a kill after it renamed the stage into place can leave
  # that copy behind. It holds package files only, never rom or saves.
  stale="$parent/.$base.extract"
  if [ -d "$stale" ] && [ ! -L "$stale" ] &&
     [ ! -e "$stale/stage/rom" ] && [ ! -L "$stale/stage/rom" ] &&
     [ ! -e "$stale/stage/saves" ] && [ ! -L "$stale/stage/saves" ]; then
    rm -rf "$stale" || fail "the previous staging folder $stale could not be removed"
  fi
fi
trap - TERM INT HUP

step=preparing
mkdir -m 700 "$work"
mkdir "$stage" "$work/pkg"
pkg="$work/pkg"
keep="$work/settings.keep"

# Reject package paths that would leave the extraction folder before handing them to tar.
step=reading_the_package
if ! tar -tzf "$archive" >"$work/list" 2>>"$log"; then
  fail "the package could not be read"
fi
while IFS= read -r entry; do
  case "$entry" in
    /*) fail "the package contains an absolute path: $entry" ;;
  esac
  case "/$entry/" in
    */../*) fail "the package contains a path outside it: $entry" ;;
  esac
done <"$work/list"

step=unpacking_the_package
if ! tar -xzf "$archive" -C "$pkg" >>"$log" 2>&1; then
  fail "the package could not be unpacked; see the log"
fi
src="$pkg"
entries=$(find "$pkg" -mindepth 1 -maxdepth 1 | wc -l)
if [ "$entries" -eq 1 ]; then
  only=$(find "$pkg" -mindepth 1 -maxdepth 1)
  if [ -d "$only" ] && [ ! -L "$only" ]; then
    src="$only"
  fi
fi

# The package's entries are checked in the private extraction folder: only plain files and folders
# are installed, so a link or device entry cannot make a later path point elsewhere. The game's
# own data is not the package's to replace. An existing rom may be a symlink to the owner's disc
# folder; it stays exactly as it is.
step=checking_the_package
if [ -n "$(find "$src" ! -type d ! -type f -print -quit)" ]; then
  fail "the package contains an entry that is not a plain file or folder"
fi
for protected in rom saves; do
  if [ -e "$src/$protected" ] || [ -L "$src/$protected" ]; then
    fail "the package changes '$protected', which holds the game's own data"
  fi
done
# These names are the update's own workspace inside an existing install.
for reserved in .coreoflight-extract .coreoflight-rollback .coreoflight-lock; do
  if [ -e "$src/$reserved" ] || [ -L "$src/$reserved" ]; then
    fail "the package contains the update's reserved entry '$reserved'"
  fi
done
# An archive link is not an executable to run: require a regular file in the package.
if [ -L "$src/$exe" ] || [ ! -f "$src/$exe" ]; then
  fail "the package's $exe is not a regular file in it"
fi

step=copying_the_install
had_toml=0
if [ "$dest_exists" -eq 1 ]; then
  # Kept outside the stage: the package is applied into the stage, so a package entry with the
  # copy's name must not be able to replace the owner's settings. A link is copied as a link and
  # put back as one, so the owner's settings link stays a link and nothing writes through it.
  if [ -L "$real_dest/$toml" ]; then
    had_toml=1
    cp -P -p "$real_dest/$toml" "$keep" || fail "the settings file could not be kept"
  elif [ -f "$real_dest/$toml" ]; then
    had_toml=1
    cp -p "$real_dest/$toml" "$keep" || fail "the settings file could not be kept"
  fi
  # Copy only the top-level folders and links the package updates, as independent staged data
  # (a reflink clone or a real copy, never a hardlink a staged write would carry into the install),
  # so files the owner added inside a folder the package also ships are kept.
  find "$src" -mindepth 1 -maxdepth 1 -printf "%P\n" >"$work/touched"
  while IFS= read -r name; do
    [ -n "$name" ] || continue
    case "$name" in
      rom|saves) continue ;;
    esac
    if [ -L "$real_dest/$name" ] || [ -d "$real_dest/$name" ]; then
      if ! cp -a --reflink=auto -- "$real_dest/$name" "$stage/" 2>>"$log"; then
        if ! cp -a -- "$real_dest/$name" "$stage/" 2>>"$log"; then
          fail "the installed '$name' could not be copied into the update"
        fi
      fi
    fi
  done <"$work/touched"
fi

# 0: every existing part is a real directory; 1: a link is in the way; 2: a folder is missing
# (the package may create it, since nothing above it is a link); 3: a plain file is in the way.
parents_real() {
  p=$1
  [ "$p" = "." ] && return 0
  if [ -L "$stage/$p" ]; then return 1; fi
  if [ -d "$stage/$p" ]; then
    parents_real "$(dirname "$p")" || return $?
    return 0
  fi
  if [ -e "$stage/$p" ]; then return 3; fi
  parents_real "$(dirname "$p")" || return $?
  return 2
}

# Directories come before their contents (find's default order). Every folder the package writes
# into becomes a real directory in the stage, so no later write goes through a pre-existing link.
step=applying_the_package
find "$src" -mindepth 1 -printf "%y %P\n" >"$work/entries"
while IFS= read -r line; do
  kind=${line%% *}
  entry=${line#* }
  if [ -z "$entry" ]; then continue; fi
  parent_rel=$(dirname "$entry")
  parents_real "$parent_rel" && parent_state=0 || parent_state=$?
  if [ "$parent_state" -eq 1 ]; then
    fail "the package would write through the linked folder '$parent_rel'"
  fi
  if [ "$parent_state" -eq 3 ]; then
    fail "the package would write below '$parent_rel', which is a file"
  fi
  if [ "$kind" = "d" ]; then
    if [ -L "$stage/$entry" ]; then
      fail "the package would write into the linked folder '$entry'"
    fi
    if [ -e "$stage/$entry" ] && [ ! -d "$stage/$entry" ]; then
      rm -f "$stage/$entry" || fail "could not replace '$entry'"
    fi
    mkdir -p "$stage/$entry" || fail "could not create '$entry'"
  else
    if [ "$parent_state" -eq 2 ]; then
      mkdir -p "$stage/$parent_rel" || fail "could not create '$parent_rel'"
    fi
    # Remove a staged entry first: copying a file onto a link would write through it.
    rm -rf "$stage/$entry" || fail "could not replace '$entry'"
  fi
done <"$work/entries"
if ! cp -a "$src"/. "$stage"/ 2>>"$log"; then
  fail "the package could not be copied into the install"
fi
if [ -L "$stage/$exe" ] || [ ! -f "$stage/$exe" ]; then
  fail "the installed $exe is not a usable regular file"
fi

step=writing_the_settings
)COLINSTALL"
    R"COLINSTALL(if [ "$had_toml" -eq 1 ] && { [ -e "$stage/$toml" ] || [ -L "$stage/$toml" ]; }; then
  # Replace whatever the package put at the settings path, including a folder, before putting the
  # kept file or link back.
  rm -rf "$stage/$toml" || fail "the settings file could not be put back"
  mv -f "$keep" "$stage/$toml" || fail "the settings file could not be put back"
elif [ -f "$stage/$toml" ]; then
  sed -i -E "s|^portal_mode[[:space:]]*=.*|portal_mode = \"hybrid\"|" "$stage/$toml"
  sed -i -E "s|^resolution[[:space:]]*=.*|resolution = \"$res\"|" "$stage/$toml"
  sed -i -E "s|^resolution_scale[[:space:]]*=.*|resolution_scale = $scale|" "$stage/$toml"
  # A whole preset as the menu sets it, whatever the package's file has: older packages come at 2x
  # with the sharpening commented out, others at 1x with a scene_size line. Without that line the
  # games ask for 1280x720, which is "Quality" at 2x. At 1x "Performance" has the 3D scene as large
  # as on the console, "Fastest" a smaller one and plain scaling.
  sed -i -E "/^scene_size[[:space:]]*=/d" "$stage/$toml"
  effect=fsr
  if [ "$scale" = "1" ]; then
    sed -i -E "s|^resolution_scale[[:space:]]*=|scene_size = \"$fastest_scene\"\n&|" "$stage/$toml"
    if [ -n "$fastest_scene" ]; then effect=bilinear; fi
  fi
  if grep -qE "^present_effect[[:space:]]*=" "$stage/$toml"; then
    sed -i -E "s|^present_effect[[:space:]]*=.*|present_effect = \"$effect\"|" "$stage/$toml"
  else
    sed -i -E "s|^#[[:space:]]*present_effect[[:space:]]*=.*|present_effect = \"$effect\"|" "$stage/$toml"
  fi
  if grep -qE "^#?[[:space:]]*language[[:space:]]*=" "$stage/$toml"; then
    sed -i -E "s|^#?[[:space:]]*language[[:space:]]*=.*|language = \"$lang\"|" "$stage/$toml"
  else
    # Add the key inside the settings' existing Game table; a second table of that name is invalid.
    tmp="$stage/$toml.language"
    awk -v lang="$lang" '
      !done && /^[[:space:]]*\[[[:space:]]*"?Game"?[[:space:]]*\]/ {
        print
        print "language = \"" lang "\""
        done = 1
        next
      }
      { print }
      END {
        if (!done) {
          print ""
          print "[\"Game\"]"
          print "language = \"" lang "\""
        }
      }
    ' "$stage/$toml" >"$tmp"
    mv -f "$tmp" "$stage/$toml"
  fi
fi
step=writing_the_version
if [ -n "$ver" ]; then
  rm -f "$stage/.coreoflight-version"
  printf "%s\n" "$ver" >"$stage/.coreoflight-version"
fi

# Commit: the existing install and its rom and saves never move. The package's top-level entries
# are swapped one at a time, with the old entry kept in the rollback folder; a manifest and a
# commit marker are written and synced first, so a run killed at any point can be rolled back or
# finished. Ignoring TERM/INT/HUP prevents a racing EXIT-trap recovery under bash; a SIGKILL (such
# as the launcher's 200 ms timeout escalation) skips the trap and leaves the marker for the next
# run. A fresh install has no old entries: its finished stage is flushed and renamed into place.
step=committing_the_install
trap '' TERM INT HUP
if [ "$dest_exists" -eq 0 ]; then
  if [ -e "$dest" ] || [ -L "$dest" ]; then
    fail "the install folder $dest appeared during the update"
  fi
  sync -f "$stage" 2>/dev/null || sync
  mv -T "$stage" "$dest" || fail "the new install could not be put in place"
else
  : >"$work/manifest"
  find "$stage" -mindepth 1 -maxdepth 1 -printf "%P\n" >"$work/all"
  while IFS= read -r name; do
    [ -n "$name" ] || continue
    case "$name" in
      rom|saves|.coreoflight-lock) continue ;;
    esac
    printf "%s\n" "$name" >>"$work/manifest"
  done <"$work/all"
  : >"$work/added"
  while IFS= read -r name; do
    if [ ! -e "$real_dest/$name" ] && [ ! -L "$real_dest/$name" ]; then
      printf "%s\n" "$name" >>"$work/added"
    fi
  done <"$work/manifest"
  mkdir -p "$rollback" || fail "the rollback folder could not be created"
  sync "$work/manifest" "$work/added" "$work" "$rollback" 2>/dev/null || sync
  : >"$work/committing"
  sync "$work/committing" "$work" 2>/dev/null || sync
  while IFS= read -r name; do
    [ -n "$name" ] || continue
    case "$name" in
      rom|saves|.coreoflight-lock) fail "the package tried to replace the game's $name" ;;
    esac
    if [ -e "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; then
      if { [ ! -d "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; } &&
         { [ ! -d "$stage/$name" ] || [ -L "$stage/$name" ]; }; then
        # Keep the old file without removing it, then replace it with one atomic rename: the
        # install never lacks its exe, even if the run is killed right here. A regular file is
        # hardlinked into rollback; if hardlinks fail (exFAT/vfat, protected_hardlinks, EMLINK) or
        # the entry is a link, stage the copy in $work/copy, sync it, and rename it into rollback
        # so a partial copy can never land in rollback and overwrite the intact original.
        if [ -L "$real_dest/$name" ]; then
          rm -rf -- "$work/copy"
          cp -P -p -- "$real_dest/$name" "$work/copy" || fail "the old '$name' could not be kept"
          sync "$work/copy" "$work" 2>/dev/null || sync
          mv -T -- "$work/copy" "$rollback/$name" || fail "the old '$name' could not be kept"
        elif ! ln -- "$real_dest/$name" "$rollback/$name" 2>/dev/null; then
          rm -rf -- "$work/copy"
          cp -p -- "$real_dest/$name" "$work/copy" || fail "the old '$name' could not be kept"
          sync "$work/copy" "$work" 2>/dev/null || sync
          mv -T -- "$work/copy" "$rollback/$name" || fail "the old '$name' could not be kept"
        fi
        mv -f -T -- "$stage/$name" "$real_dest/$name" || fail "'$name' could not be put in place"
      else
        mv -T "$real_dest/$name" "$rollback/$name" || fail "the old '$name' could not be moved aside"
        mv -T "$stage/$name" "$real_dest/$name" || fail "'$name' could not be put in place"
      fi
    else
      mv -T "$stage/$name" "$real_dest/$name" || fail "'$name' could not be put in place"
    fi
  done <"$work/manifest"
  # Flush the new files and directory entries before clearing the commit marker so a power cut
  # cannot leave zero-length files after rollback is gone.
  sync -f "$real_dest" 2>/dev/null || sync
  rm -f -- "$work/committing" || fail "the update could not be finished"
  sync "$work" 2>/dev/null || sync
  rm -rf "$rollback" || fail "the old files could not be removed"
  rm -rf "$work" || fail "the staging folder could not be removed"
fi
)COLINSTALL";

}  // namespace coreoflight
