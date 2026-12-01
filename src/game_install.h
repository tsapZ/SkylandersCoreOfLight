#pragma once

// The POSIX shell program that installs or updates one recompiled game (games.cpp
// StartGameInstall), kept here so a test can run it on synthetic packages without the window.
//
// The install folder itself is never moved, and neither is its own data: the top-level rom and
// saves folders stay exactly where they are for every update and every recovery, so a sparse or
// large ROM and the saves keep their device and inode, a link stays a link, and a killed run can
// never hide or lose them. A symlinked install is resolved first, and an existing install's
// staging and rollback folders live inside the resolved folder, so every rename stays on the same
// filesystem and mount even when the install is a symlink to another drive or a bind mount.
//
// The package is extracted and checked in a private staging folder: it may not ship rom or saves,
// every entry it installs is a plain file or folder, and a folder it writes into is a real
// directory in the stage, never a link, so no write can leave the staged tree. A top-level folder
// the package updates is first copied from the install into the stage (cp -a --reflink=auto) so
// files the owner added inside it are kept.
//
// The commit swaps only the package's top-level entries, one at a time: the old entry moves to a
// rollback folder and the staged entry moves into the install. A manifest and a commit marker are
// written before the first move, so the next run can put back an interrupted commit whether it
// stopped mid-stage, mid-commit or mid-recovery; recovery is idempotent, and the rollback folder
// only ever holds program files, so deleting it after a finished commit is always safe. A fresh
// install stages next to the folder and renames the finished stage into place.
//
// The game's settings file is kept in the private work folder (not in the staged package tree)
// before the commit and put back afterwards, so a package entry with the same name cannot replace
// it; a settings link stays a link. Only a new install's own settings are edited, inside its
// existing Game table. An update is refused while the game is running. A failed copy or commit
// leaves the live folder as it was, and a failed run leaves an actionable "ROM: ..." line in the
// setup log, which the launcher's GameInstallError surfaces.

namespace coreoflight {

inline constexpr char kGameInstallScript[] = R"COLINSTALL(set -e
archive="$1"; dest="$2"; toml="$3"; ver="$4"; scale="$5"; lang="$6"; res="$7"; log="$8"; exe="$9"
parent=$(dirname "$dest")
base=$(basename "$dest")
mkdir -p "$parent"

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
lock="$parent/.$base.lock"
exec 9>>"$lock"
if ! flock -n 9; then
  fail "another install or update of $base is already running"
fi

# Never replace the install folder: resolve a symlinked one so the staging and rollback folders
# and every rename are inside the real folder, on its filesystem and mount.
dest_exists=0
if [ -d "$dest" ]; then
  dest_exists=1
  real_dest=$(cd -P "$dest" && pwd -P) || fail "the install folder $dest could not be resolved"
elif [ -e "$dest" ] || [ -L "$dest" ]; then
  fail "$dest exists but is not a folder"
else
  real_dest=$dest
fi
if [ "$dest_exists" -eq 1 ]; then
  work="$real_dest/.coreoflight-extract"
  rollback="$real_dest/.coreoflight-rollback"
else
  # No folder yet: stage beside it on the same filesystem and rename the finished stage into place.
  work="$parent/.$base.extract"
  rollback=""
fi
stage="$work/stage"

# Refuse while the game is running: its files must not be replaced under it.
step=checking_the_game
if [ "$dest_exists" -eq 1 ] && [ -d /proc ]; then
  game_path=$(readlink -f "$real_dest/$exe" 2>/dev/null || true)
  if [ -n "$game_path" ]; then
    for running in /proc/[0-9]*/exe; do
      [ -e "$running" ] || continue
      running_path=$(readlink "$running" 2>/dev/null) || continue
      running_path=${running_path%" (deleted)"}
      if [ "$running_path" = "$game_path" ]; then
        fail "$base is running; close the game before installing"
      fi
    done
  fi
fi

# The commit's manifest lists every top-level entry it installs, and 'added' the ones the install
# did not have before. Recovery restores an old entry from the rollback folder, removes a new
# entry only when the stage no longer has it (so it was moved into the install), and never touches
# rom or saves. It is idempotent: a run killed during recovery leaves a state the next run finishes.
in_list() {
  [ -f "$2" ] && grep -Fqx -- "$1" "$2" 2>/dev/null
}

recover_install() {
  if [ -d "$work" ] && [ -f "$work/committing" ] && [ -f "$work/manifest" ]; then
    while IFS= read -r name; do
      [ -n "$name" ] || continue
      case "$name" in
        rom|saves|.|..) continue ;;
      esac
      if [ -n "$rollback" ] && { [ -e "$rollback/$name" ] || [ -L "$rollback/$name" ]; }; then
        if [ -e "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; then
          rm -rf -- "$real_dest/$name" || return 1
        fi
        mv -T -- "$rollback/$name" "$real_dest/$name" || return 1
      elif in_list "$name" "$work/added" && [ ! -e "$stage/$name" ] && [ ! -L "$stage/$name" ]; then
        if [ -e "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; then
          rm -rf -- "$real_dest/$name" || return 1
        fi
      fi
    done <"$work/manifest"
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

# Finish or undo a run this folder's last update left behind before changing anything.
step=recovering
if ! recover_install; then
  preserve=1
  fail "the interrupted update in $real_dest could not be rolled back"
fi
# A fresh install stages beside the folder; a kill after it renamed the stage into place can leave
# that copy behind. It holds package files only, never rom or saves.
if [ "$dest_exists" -eq 1 ]; then
  stale="$parent/.$base.extract"
  if [ -d "$stale" ] && [ ! -e "$stale/stage/rom" ] && [ ! -L "$stale/stage/rom" ] &&
     [ ! -e "$stale/stage/saves" ] && [ ! -L "$stale/stage/saves" ]; then
    rm -rf "$stale" || fail "the previous staging folder $stale could not be removed"
  fi
fi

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
for reserved in .coreoflight-extract .coreoflight-rollback; do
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
if [ "$had_toml" -eq 1 ] && { [ -e "$stage/$toml" ] || [ -L "$stage/$toml" ]; }; then
  # Replace whatever the package put at the settings path, including a folder, before putting the
  # kept file or link back.
  rm -rf "$stage/$toml" || fail "the settings file could not be put back"
  mv -f "$keep" "$stage/$toml" || fail "the settings file could not be put back"
elif [ -f "$stage/$toml" ]; then
  sed -i -E "s|^portal_mode[[:space:]]*=.*|portal_mode = \"hybrid\"|" "$stage/$toml"
  sed -i -E "s|^resolution[[:space:]]*=.*|resolution = \"$res\"|" "$stage/$toml"
  sed -i -E "s|^resolution_scale[[:space:]]*=.*|resolution_scale = $scale|" "$stage/$toml"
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
# commit marker are written first, so a run killed at any point can be rolled back or finished.
# A fresh install has no old entries: its finished stage is renamed into place.
step=committing_the_install
if [ "$dest_exists" -eq 0 ]; then
  if [ -e "$dest" ] || [ -L "$dest" ]; then
    fail "the install folder $dest appeared during the update"
  fi
  mv -T "$stage" "$dest" || fail "the new install could not be put in place"
else
  : >"$work/manifest"
  find "$stage" -mindepth 1 -maxdepth 1 -printf "%P\n" >"$work/all"
  while IFS= read -r name; do
    [ -n "$name" ] || continue
    case "$name" in
      rom|saves) continue ;;
    esac
    printf "%s\n" "$name" >>"$work/manifest"
  done <"$work/all"
  : >"$work/added"
  while IFS= read -r name; do
    if [ ! -e "$real_dest/$name" ] && [ ! -L "$real_dest/$name" ]; then
      printf "%s\n" "$name" >>"$work/added"
    fi
  done <"$work/manifest"
  : >"$work/committing"
  mkdir -p "$rollback"
  while IFS= read -r name; do
    [ -n "$name" ] || continue
    case "$name" in
      rom|saves) fail "the package tried to replace the game's $name" ;;
    esac
    if [ -e "$real_dest/$name" ] || [ -L "$real_dest/$name" ]; then
      mv -T "$real_dest/$name" "$rollback/$name" || fail "the old '$name' could not be moved aside"
    fi
    mv -T "$stage/$name" "$real_dest/$name" || fail "'$name' could not be put in place"
  done <"$work/manifest"
  rm -f "$work/committing" || fail "the update could not be finished"
  rm -rf "$rollback" || fail "the old files could not be removed"
  rm -rf "$work" || fail "the staging folder could not be removed"
fi
)COLINSTALL";

}  // namespace coreoflight
