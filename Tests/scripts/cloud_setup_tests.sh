#!/usr/bin/env bash
# Tests for scripts/cloud-setup.sh: what it reads from build.yml, what it
# skips, where it looks for the clone, and how each mode ends.
#
# Each case runs the script against a throwaway clone with apt-get, dpkg,
# uv, curl, sudo and uname replaced by stubs (Tests/scripts/stubs) that log
# their arguments. Nothing is installed and nothing leaves the machine.
# Runs on macOS and Linux:
#
#   Tests/scripts/cloud_setup_tests.sh            # all cases
#   Tests/scripts/cloud_setup_tests.sh session    # cases whose name matches
#
# Set TEST_BASH=/bin/bash to run the script under macOS's bash 3.2.

set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
TEST_BASH="${TEST_BASH:-bash}"
FILTER="${1:-}"

PASS=0
FAIL=0
FAILED=()

# --- fixture ---------------------------------------------------------------

# A clone below $T/work whose build.yml pins made-up packages and a made-up
# clang-format, an empty home and bin folder, and a fresh stub state.
setup() {
  T="$(mktemp -d)"
  REPO="$T/work/FlowtoysUpdater"
  export FAKE_STATE="$T/state"
  mkdir -p "$FAKE_STATE" "$REPO/scripts" "$REPO/.github/workflows" "$T/home" "$T/bin" "$T/empty"
  cp "$SRC/scripts/cloud-setup.sh" "$SRC/scripts/project-setup.sh" "$REPO/scripts/"
  printf 'cmake_minimum_required(VERSION 3.22)\nproject(FlowtoysUpdater VERSION 1.4.0 LANGUAGES C CXX)\n' >"$REPO/CMakeLists.txt"
  cat >"$REPO/.github/workflows/build.yml" <<'EOF'
jobs:
  lint:
    steps:
      - run: pipx run clang-format==9.8.7 --dry-run --Werror Source/*.cpp
  build:
    steps:
      - run: |
          sudo apt-get update
          sudo DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
            -o Dir::Cache::Archives="$APT_ARCHIVES" \
            libfoo-dev libbar-dev \
            ninja-build
      - run: echo not-a-package
EOF
  export PATH="$HERE/stubs:$ORIG_PATH"
  export HOME="$T/home" CLOUD_SETUP_BIN_DIR="$T/bin" CLOUD_SETUP_TOOLS_DIR="$T/tools"
  export FAKE_UNAME=Linux
  unset CLAUDE_PROJECT_DIR CLAUDE_CODE_REMOTE FAKE_APT_FAIL FAKE_UV_FAIL FAKE_CURL_FAIL
  : >"$FAKE_STATE/installed"
  : >"$FAKE_STATE/log"
}

# Runs the clone's script from the folder above the clone; OUT holds
# stdout+stderr, STATUS the exit code.
run_setup() {
  OUT="$(cd "$T/work" && "$TEST_BASH" FlowtoysUpdater/scripts/cloud-setup.sh "$@" 2>&1)"
  STATUS=$?
}

# The same script with no clone anywhere near it, as a pasted setup script runs.
run_without_clone() {
  OUT="$(cd "$T/empty" && "$TEST_BASH" -s -- "$@" <"$SRC/scripts/cloud-setup.sh" 2>&1)"
  STATUS=$?
}

# --- assertions --------------------------------------------------------------

CASE_OK=true
fail() {
  CASE_OK=false
  echo "    FAIL: $*"
}
expect_status() { [ "$STATUS" -eq "$1" ] || fail "exit $STATUS, expected $1"; }
expect_out() { grep -qF -- "$1" <<<"$OUT" || fail "output lacks: $1"; }
expect_not_out() { ! grep -qF -- "$1" <<<"$OUT" || fail "output has: $1"; }
expect_log() { grep -qF -- "$1" "$FAKE_STATE/log" || fail "no call matching: $1"; }
expect_no_log() { ! grep -qF -- "$1" "$FAKE_STATE/log" || fail "unexpected call: $(grep -F -- "$1" "$FAKE_STATE/log" | head -n1)"; }
expect_no_calls() { [ ! -s "$FAKE_STATE/log" ] || fail "unexpected call: $(head -n1 "$FAKE_STATE/log")"; }

run_case() {
  local name="$1"
  [ -z "$FILTER" ] || [[ "$name" == *"$FILTER"* ]] || return 0
  CASE_OK=true
  OUT=""
  setup
  "$name"
  if $CASE_OK; then
    PASS=$((PASS + 1))
    echo "ok   $name"
  else
    FAIL=$((FAIL + 1))
    FAILED+=("$name")
    echo "FAIL $name"
    while IFS= read -r line; do echo "    | $line"; done <<<"$OUT"
  fi
  rm -rf "$T"
}

# --- what it installs --------------------------------------------------------

test_plan_reads_build_yml() {
  run_setup --plan
  expect_status 0
  expect_out "repo: $REPO"
  expect_out "apt: libbar-dev libfoo-dev ninja-build"
  expect_out "clang-format: 9.8.7"
  expect_no_calls
}

test_installs_what_build_yml_pins() {
  run_setup
  expect_status 0
  expect_log "apt-get update"
  expect_log "apt-get install -y --no-install-recommends libbar-dev libfoo-dev ninja-build"
  expect_log "uv tool install --force clang-format==9.8.7"
  expect_log "uv tool install --force shellcheck-py"
  [ -x "$T/bin/clang-format" ] || fail "clang-format is not in the bin folder"
  [ -x "$T/bin/shellcheck" ] || fail "shellcheck is not in the bin folder"
  [ -e "$T/bin/uv" ] || fail "uv is not linked into the bin folder"
  expect_out "ready in"
}

test_second_run_installs_nothing() {
  run_setup
  : >"$FAKE_STATE/log"
  run_setup
  expect_status 0
  expect_no_log "apt-get"
  expect_no_log "uv tool"
  expect_no_log "curl"
  expect_out "all present"
}

test_installs_only_missing_packages() {
  printf 'libfoo-dev\nninja-build\n' >"$FAKE_STATE/installed"
  run_setup
  expect_status 0
  expect_log "apt-get install -y --no-install-recommends libbar-dev"
  [[ "$(grep -F "apt-get install" "$FAKE_STATE/log")" != *libfoo-dev* ]] || fail "installed libfoo-dev again"
}

test_new_clang_format_pin_reinstalls() {
  run_setup
  : >"$FAKE_STATE/log"
  sed 's/clang-format==9.8.7/clang-format==9.9.0/' "$REPO/.github/workflows/build.yml" >"$T/build.yml"
  mv "$T/build.yml" "$REPO/.github/workflows/build.yml"
  run_setup
  expect_status 0
  expect_log "uv tool install --force clang-format==9.9.0"
  expect_no_log "shellcheck-py"
}

# The copy the script falls back on with no clone must say what the real
# build.yml says, or a session set up before the clone gets stale tools.
test_builtin_copy_matches_build_yml() {
  local from_repo from_copy
  from_repo="$(cd "$SRC" && "$TEST_BASH" scripts/cloud-setup.sh --plan | grep -E '^(apt|clang-format): ')"
  run_without_clone --plan
  expect_status 0
  expect_out "repo: none"
  from_copy="$(grep -E '^(apt|clang-format): ' <<<"$OUT")"
  [ -n "$from_repo" ] || fail "nothing read from the repo's build.yml"
  [ "$from_repo" = "$from_copy" ] || fail "built-in copy differs from build.yml: update FALLBACK_* in scripts/cloud-setup.sh"
}

# --- where it runs -----------------------------------------------------------

test_runs_without_a_clone() {
  run_without_clone
  expect_status 0
  expect_out "clone not found"
  expect_log "apt-get install -y --no-install-recommends build-essential"
  expect_out "ready in"
}

test_finds_the_clone_from_the_hook_variable() {
  OUT="$(cd "$T/empty" && CLAUDE_PROJECT_DIR="$REPO" "$TEST_BASH" -s -- --plan <"$SRC/scripts/cloud-setup.sh" 2>&1)"
  STATUS=$?
  expect_status 0
  expect_out "repo: $REPO"
}

test_not_linux_does_nothing() {
  export FAKE_UNAME=Darwin
  run_setup
  expect_status 0
  expect_out "not Linux"
  expect_no_log "apt-get"
  expect_no_log "uv tool"
}

# --- the dev-standards rules -------------------------------------------------

test_fetches_the_standards_once() {
  run_setup
  expect_log "curl -fsSL --max-time 30 -o $T/home/.claude/CLAUDE.md.part https://raw.githubusercontent.com/flowtoys-inc/dev-standards/main/CLAUDE.md"
  [ -s "$T/home/.claude/CLAUDE.md" ] || fail "no CLAUDE.md in the home folder"
}

test_keeps_an_existing_user_claude_md() {
  mkdir -p "$T/home/.claude"
  echo "mine" >"$T/home/.claude/CLAUDE.md"
  run_setup
  expect_status 0
  expect_no_log "curl"
  [ "$(cat "$T/home/.claude/CLAUDE.md")" = "mine" ] || fail "the user's CLAUDE.md was replaced"
}

test_failed_fetch_only_warns() {
  export FAKE_CURL_FAIL=1
  run_setup
  expect_status 0
  expect_out "warning: could not fetch the dev-standards CLAUDE.md"
  expect_out "ready in"
  [ ! -e "$T/home/.claude/CLAUDE.md" ] || fail "a failed fetch left a CLAUDE.md"
}

# --- how each mode ends ------------------------------------------------------

# With no submodules there is no project step either (project_setup_tests.sh).
test_session_off_cloud_does_nothing() {
  run_setup --session
  expect_status 0
  expect_no_calls
  [ -z "$OUT" ] || fail "printed: $OUT"
}

test_session_on_cloud_installs() {
  export CLAUDE_CODE_REMOTE=true
  run_setup --session
  expect_status 0
  expect_log "uv tool install --force clang-format==9.8.7"
  expect_out "ready in"
}

test_session_names_a_failed_step_and_exits_0() {
  export CLAUDE_CODE_REMOTE=true FAKE_APT_FAIL=1
  run_setup --session
  expect_status 0
  expect_out "FAILED step(s): apt packages"
  expect_out "Unable to fetch some archives"
  expect_log "uv tool install --force clang-format==9.8.7"
  expect_not_out "ready in"
}

test_setup_exits_1_on_a_failed_step() {
  export FAKE_UV_FAIL=1
  run_setup
  expect_status 1
  expect_out "FAILED step(s): clang-format 9.8.7, shellcheck"
  expect_log "apt-get install"
}

test_unknown_option() {
  run_setup --force
  expect_status 2
  expect_out "unknown option --force"
  expect_no_calls
}

# The hook that calls it, as the repo commits it.
test_hook_is_registered() {
  local settings="$SRC/.claude/settings.json"
  OUT="$(tr -d ' \n' <"$settings")"
  expect_out '"SessionStart":[{"matcher":"startup|resume"'
  expect_out 'scripts/cloud-setup.sh--session","timeout":600'
}

# --- run ----------------------------------------------------------------------

ORIG_PATH="$PATH"
cases="$(declare -F | awk '{print $3}' | grep '^test_')"
for c in $cases; do run_case "$c"; done
echo
echo "$PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ] || {
  printf '  %s\n' "${FAILED[@]}"
  exit 1
}
