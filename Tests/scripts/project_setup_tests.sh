#!/usr/bin/env bash
# Tests for scripts/project-setup.sh: what it checks out, what it leaves
# alone, and what it says as the SessionStart hook and by hand.
#
# Each case runs it in a throwaway clone whose two submodules are local
# repos served over file://, so nothing leaves the machine. Runs on macOS and
# Linux:
#
#   Tests/scripts/project_setup_tests.sh          # all cases
#   Tests/scripts/project_setup_tests.sh hook     # cases whose name matches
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

# Only the fixture's own git settings: the developer's stay out of it.
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.invalid
export GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.invalid
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=protocol.file.allow GIT_CONFIG_VALUE_0=always

# A clone at $REPO with the submodules liba and libb, neither checked out.
setup() {
  T="$(mktemp -d)"
  REPO="$T/clone"
  local lib
  git init -q "$T/origin" || return 1
  mkdir "$T/origin/scripts"
  cp "$SRC/scripts/cloud-setup.sh" "$SRC/scripts/project-setup.sh" "$T/origin/scripts/"
  for lib in liba libb; do
    git init -q "$T/$lib"
    echo "$lib" >"$T/$lib/file"
    git -C "$T/$lib" add file
    git -C "$T/$lib" commit -qm one
    git -C "$T/origin" submodule --quiet add "file://$T/$lib" "ThirdParty/$lib" 2>/dev/null
  done
  git -C "$T/origin" add -A
  git -C "$T/origin" commit -qm one
  git clone -q "$T/origin" "$REPO"
}

# Runs the clone's script from outside it; OUT holds stdout+stderr.
run_in() {
  local repo="$1"
  shift
  OUT="$(cd "$T" && echo '{"hook_event_name":"SessionStart"}' | "$TEST_BASH" "$repo/scripts/project-setup.sh" "$@" 2>&1)"
  STATUS=$?
}
run_setup() { run_in "$REPO" "$@"; }

# A checkout of liba at a commit the clone doesn't pin.
move_liba() {
  echo more >>"$REPO/ThirdParty/liba/file"
  git -C "$REPO/ThirdParty/liba" commit -qam two
  MOVED="$(git -C "$REPO/ThirdParty/liba" rev-parse HEAD)"
}

# --- assertions --------------------------------------------------------------

CASE_OK=true
fail() {
  CASE_OK=false
  echo "    FAIL: $*"
}
expect_status() { [ "$STATUS" -eq "$1" ] || fail "exit $STATUS, expected $1"; }
expect_out() { grep -qF -- "$1" <<<"$OUT" || fail "output lacks: $1"; }
expect_silent() { [ -z "$OUT" ] || fail "printed: $OUT"; }
expect_one_line() { [ "$(grep -c '' <<<"$OUT")" -eq 1 ] || fail "not one line: $OUT"; }
expect_file() { [ -f "$1" ] || fail "missing: $1"; }
expect_clean() { [ -z "$(git -C "$1" status --porcelain)" ] || fail "changed: $(git -C "$1" status --porcelain)"; }
expect_liba_at() { [ "$(git -C "$REPO/ThirdParty/liba" rev-parse HEAD)" = "$1" ] || fail "liba is not at $1"; }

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
  fi
  rm -rf "$T"
}

# --- cases -------------------------------------------------------------------

test_hook_checks_out_what_is_missing() {
  run_setup --hook
  expect_status 0
  expect_one_line
  expect_out "project-setup: checked out ThirdParty/liba ThirdParty/libb"
  expect_file "$REPO/ThirdParty/liba/file"
  expect_file "$REPO/ThirdParty/libb/file"
  expect_clean "$REPO"
}

test_hook_is_silent_when_nothing_is_missing() {
  run_setup --hook
  run_setup --hook
  expect_status 0
  expect_silent
}

test_works_in_a_worktree() {
  git -C "$REPO" worktree add -q "$T/tree" -b tree
  run_in "$T/tree" --hook
  expect_status 0
  [ -f "$T/tree/.git" ] || fail ".git is not a file"
  expect_file "$T/tree/ThirdParty/libb/file"
  expect_clean "$T/tree"
}

test_leaves_a_submodule_at_another_commit() {
  run_setup --hook
  move_liba
  run_setup --hook
  expect_status 0
  expect_silent
  expect_liba_at "$MOVED"
}

test_leaves_it_while_checking_out_another() {
  run_setup --hook
  move_liba
  git -C "$REPO" submodule deinit -q -f ThirdParty/libb
  run_setup --hook
  expect_out "project-setup: checked out ThirdParty/libb"
  expect_liba_at "$MOVED"
}

test_pinned_moves_it_back() {
  run_setup --hook
  local pinned
  pinned="$(git -C "$REPO/ThirdParty/liba" rev-parse HEAD)"
  move_liba
  run_setup --pinned
  expect_status 0
  expect_liba_at "$pinned"
}

test_hook_names_the_script_to_run_when_it_fails() {
  rm -rf "$T/libb"
  run_setup --hook
  expect_status 0
  expect_one_line
  expect_out "Run scripts/project-setup.sh"
}

test_by_hand_fails_with_gits_reason() {
  rm -rf "$T/libb"
  run_setup
  [ "$STATUS" -ne 0 ] || fail "exit 0 after a failed checkout"
  expect_out "libb"
}

test_off_cloud_session_hook_runs_it() {
  OUT="$(cd "$T" && env -u CLAUDE_CODE_REMOTE "$TEST_BASH" "$REPO/scripts/cloud-setup.sh" --session 2>&1)"
  STATUS=$?
  expect_status 0
  expect_one_line
  expect_file "$REPO/ThirdParty/liba/file"
}

test_unknown_option() {
  run_setup --force
  expect_status 2
  expect_out "unknown option --force"
}

# --- run ---------------------------------------------------------------------

cases="$(declare -F | awk '{print $3}' | grep '^test_')"
for c in $cases; do run_case "$c"; done
echo
echo "$PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ] || {
  printf '  %s\n' "${FAILED[@]}"
  exit 1
}
