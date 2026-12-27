#!/usr/bin/env bash
# Gets a Claude Code cloud session (claude.ai/code) ready for this repo's
# Linux checks: clang-format, ShellCheck, the CMake build, ctest and the
# launch smoke test. brain/cloud-sessions.md has the environment settings
# and what a cloud session still can't do.
#
#   scripts/cloud-setup.sh             the environment's setup script
#   scripts/cloud-setup.sh --session   the SessionStart hook (.claude/settings.json)
#   scripts/cloud-setup.sh --plan      print what it would install; change nothing
#
# Every step skips what is already done, so it is safe to run again. What
# to install is read from the repo's own files (the apt packages and the
# clang-format pin from .github/workflows/build.yml). It may start in the
# folder above the clone, or with no clone at all: then it uses the copy of
# those lists below, which Tests/scripts/cloud_setup_tests.sh keeps equal
# to build.yml.
#
# With no argument a failed step makes it exit 1. With --session it names
# each failed step and still exits 0, so a session always starts. Without
# CLAUDE_CODE_REMOTE=true, as on your own machine, --session only runs
# project-setup.sh, which checks out missing submodules. It needs no secret.
#
# Runs under macOS's bash 3.2 too: there only that --session path, and
# the tests, do anything.

set -uo pipefail

STANDARDS_URL="https://raw.githubusercontent.com/flowtoys-inc/dev-standards/main/CLAUDE.md"
# Used only when no clone is found. Kept equal to build.yml by the tests.
FALLBACK_APT="build-essential ca-certificates ccache cmake git libasound2-dev libcurl4-openssl-dev libfontconfig1-dev libfreetype-dev libudev-dev libusb-1.0-0-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev ninja-build pkg-config sudo xauth xvfb zip"
FALLBACK_CLANG_FORMAT="23.1.3"

# Where installed tools are linked, so a later non-login shell finds them.
BIN_DIR="${CLOUD_SETUP_BIN_DIR:-/usr/local/bin}"
TOOLS_DIR="${CLOUD_SETUP_TOOLS_DIR:-/opt/flowtoys-cloud}"

MODE=setup
case "${1:-}" in
  "") ;;
  --session) MODE=session ;;
  --plan) MODE=plan ;;
  -h | --help)
    sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
    ;;
  *)
    echo "cloud-setup: unknown option $1" >&2
    exit 2
    ;;
esac

if [ "$MODE" = session ] && [ "${CLAUDE_CODE_REMOTE:-}" != "true" ]; then
  exec "$BASH" "$(dirname "${BASH_SOURCE[0]}")/project-setup.sh" --hook
fi

say() { echo "cloud-setup: $*"; }

# --- what to install ---------------------------------------------------------

is_repo() { [ -f "$1/CMakeLists.txt" ] && grep -q '^project(FlowtoysUpdater ' "$1/CMakeLists.txt"; }

# The clone: the hook's project dir, this script's own repo, the current
# folder, or a folder directly below it. Prints nothing when there is none.
find_repo() {
  local self="" d
  if [ -n "${BASH_SOURCE[0]:-}" ] && [ -f "${BASH_SOURCE[0]}" ]; then
    self="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." 2>/dev/null && pwd)"
  fi
  for d in "${CLAUDE_PROJECT_DIR:-}" "$self" "$PWD" "$PWD"/*/; do
    [ -n "$d" ] || continue
    d="${d%/}"
    if is_repo "$d"; then
      echo "$d"
      return 0
    fi
  done
}

# Every package an `apt-get install` in the workflow names, sorted, on one line.
ci_apt_packages() {
  awk '
    /apt-get install/ { on = 1; sub(/.*apt-get install/, "") }
    on {
      more = ($0 ~ /\\[[:space:]]*$/)
      gsub(/\\/, "")
      for (i = 1; i <= NF; i++) if ($i !~ /^-/ && $i !~ /[=$"]/) print $i
      on = more
    }' "$1" | sort -u | tr '\n' ' ' | sed 's/ $//'
}

ci_clang_format() { sed -nE 's/.*clang-format==([0-9]+(\.[0-9]+)*).*/\1/p' "$1" | head -n1; }

REPO="$(find_repo)"
APT_PACKAGES=""
CLANG_FORMAT_VERSION=""
if [ -n "$REPO" ] && [ -f "$REPO/.github/workflows/build.yml" ]; then
  APT_PACKAGES="$(ci_apt_packages "$REPO/.github/workflows/build.yml")"
  CLANG_FORMAT_VERSION="$(ci_clang_format "$REPO/.github/workflows/build.yml")"
fi
SOURCE="build.yml"
if [ -z "$APT_PACKAGES" ] || [ -z "$CLANG_FORMAT_VERSION" ]; then
  SOURCE="the built-in copy"
  [ -n "$APT_PACKAGES" ] || APT_PACKAGES="$FALLBACK_APT"
  [ -n "$CLANG_FORMAT_VERSION" ] || CLANG_FORMAT_VERSION="$FALLBACK_CLANG_FORMAT"
fi

if [ "$MODE" = plan ]; then
  echo "repo: ${REPO:-none}"
  echo "source: $SOURCE"
  echo "apt: $APT_PACKAGES"
  echo "clang-format: $CLANG_FORMAT_VERSION"
  exit 0
fi

if [ "$(uname -s)" != "Linux" ]; then
  say "not Linux: nothing to do"
  exit 0
fi

# --- helpers -----------------------------------------------------------------

LOG="$(mktemp "${TMPDIR:-/tmp}/cloud-setup.XXXXXX")"
trap 'rm -f "$LOG"' EXIT

SUDO=""
if [ "$(id -u)" != "0" ]; then SUDO="sudo"; fi

# Runs a command with its output kept out of the way; shows the end of it on failure.
quiet() {
  if "$@" >"$LOG" 2>&1; then return 0; fi
  tail -n 15 "$LOG" | sed 's/^/    | /'
  return 1
}

FAILED=""
step() {
  local name="$1" started=$SECONDS
  shift
  if "$@"; then
    say "ok: $name ($STEP_NOTE, $((SECONDS - started)) s)"
  else
    say "FAILED: $name"
    FAILED="$FAILED${FAILED:+, }$name"
  fi
}

link_tool() {
  local target="$BIN_DIR/${1##*/}"
  [ "$1" -ef "$target" ] && return 0
  mkdir -p "$BIN_DIR" 2>/dev/null
  ln -sf "$1" "$target" 2>/dev/null || $SUDO ln -sf "$1" "$target"
}

# --- steps -------------------------------------------------------------------

apt_packages() {
  local p missing=""
  for p in $APT_PACKAGES; do
    case "$(dpkg -s "$p" 2>/dev/null)" in
      *"Status: install ok installed"*) ;;
      *) missing="$missing $p" ;;
    esac
  done
  if [ -z "$missing" ]; then
    STEP_NOTE="all present"
    return 0
  fi
  # A third-party source that the network refuses must not stop the install.
  quiet $SUDO apt-get update || say "warning: apt-get update failed; installing from the lists already here"
  # shellcheck disable=SC2086  # $missing is a word list
  quiet $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $missing || return 1
  STEP_NOTE="installed$missing"
}

# uv runs the pinned clang-format (`uvx clang-format@<version>`, CLAUDE.md).
uv_tool() {
  local uv
  if uv="$(command -v uv)"; then
    STEP_NOTE="present"
  else
    quiet python3 -m venv "$TOOLS_DIR/uv" || return 1
    quiet "$TOOLS_DIR/uv/bin/python" -m pip install --quiet uv || return 1
    uv="$TOOLS_DIR/uv/bin/uv"
    STEP_NOTE="installed"
  fi
  link_tool "$uv" || return 1
  [ ! -x "${uv}x" ] || link_tool "${uv}x"
}

has_clang_format() {
  case "$("$BIN_DIR/clang-format" --version 2>/dev/null) " in
    *"version $CLANG_FORMAT_VERSION "*) return 0 ;;
  esac
  return 1
}

clang_format() {
  if has_clang_format; then
    STEP_NOTE="present"
    return 0
  fi
  quiet env UV_TOOL_BIN_DIR="$BIN_DIR" uv tool install --force "clang-format==$CLANG_FORMAT_VERSION" || return 1
  has_clang_format || return 1
  STEP_NOTE="installed"
}

# CI lints with its runner image's ShellCheck, which no file here pins.
# Ubuntu 24.04's own (0.9.0) reports findings in scripts/ that CI doesn't,
# so this takes the current release from PyPI (shellcheck-py) instead.
shell_check() {
  if "$BIN_DIR/shellcheck" --version >/dev/null 2>&1; then
    STEP_NOTE="present"
    return 0
  fi
  quiet env UV_TOOL_BIN_DIR="$BIN_DIR" uv tool install --force shellcheck-py || return 1
  "$BIN_DIR/shellcheck" --version >/dev/null 2>&1 || return 1
  STEP_NOTE="installed"
}

# JUCE and hidapi, at the commits the repo pins.
submodules() {
  quiet bash "$REPO/scripts/project-setup.sh" --pinned || return 1
  # It says nothing when there was nothing to do.
  if [ -s "$LOG" ]; then STEP_NOTE="checked out"; else STEP_NOTE="at the pinned commits"; fi
}

# The org-wide rules, for a session whose user-level CLAUDE.md is empty. Only warns.
dev_standards() {
  local dest="${HOME:-/root}/.claude/CLAUDE.md"
  [ ! -s "$dest" ] || return 0
  mkdir -p "${dest%/*}" || return 1
  if curl -fsSL --max-time 30 -o "$dest.part" "$STANDARDS_URL" 2>/dev/null && [ -s "$dest.part" ]; then
    mv "$dest.part" "$dest"
    say "ok: fetched the dev-standards CLAUDE.md"
  else
    rm -f "$dest.part"
    say "warning: could not fetch the dev-standards CLAUDE.md (read $STANDARDS_URL instead)"
  fi
}

# --- run ---------------------------------------------------------------------

say "$MODE: clone ${REPO:-not found}; versions from $SOURCE"
STEP_NOTE=""
step "apt packages" apt_packages
step "uv" uv_tool
step "clang-format $CLANG_FORMAT_VERSION" clang_format
step "shellcheck" shell_check
if [ -n "$REPO" ] && [ -f "$REPO/.gitmodules" ]; then
  step "git submodules" submodules
fi
dev_standards || say "warning: could not write the dev-standards CLAUDE.md"

if [ -n "$FAILED" ]; then
  say "FAILED step(s): $FAILED. The checks that need them will not run until this is fixed; run scripts/cloud-setup.sh again to retry."
  [ "$MODE" = session ] || exit 1
  exit 0
fi
say "ready in $SECONDS s"
