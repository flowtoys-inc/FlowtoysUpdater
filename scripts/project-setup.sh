#!/usr/bin/env bash
# Checks out this clone's or worktree's submodules (JUCE and hidapi) where
# they're missing. It changes no tracked file, signs in to nothing and
# installs no tool (brain/BUILDING.md has what a build needs).
#
#   scripts/project-setup.sh            by hand: checks out what's missing
#   scripts/project-setup.sh --hook     the SessionStart hook on your own machine,
#                                       through cloud-setup.sh: silent when nothing
#                                       is missing, else one line, and always exit 0
#   scripts/project-setup.sh --pinned   cloud-setup.sh's own step: also moves a
#                                       submodule at another commit back to the pin
#
# Without --pinned, a submodule checked out at another commit stays there: you
# may have put it there on purpose.
#
# Runs under macOS's bash 3.2 too.

set -uo pipefail

# The first character of the `git submodule status` lines to act on: - is not
# checked out, + is at another commit than the pinned one.
MODE=run
WANTED='^-'
case "${1:-}" in
  "") ;;
  --hook) MODE=hook ;;
  --pinned) WANTED='^[-+]' ;;
  *)
    echo "project-setup: unknown option $1" >&2
    exit 2
    ;;
esac

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)" || exit 1

failed() {
  if [ "$MODE" = hook ]; then
    echo "project-setup: the submodules aren't checked out. Run scripts/project-setup.sh to see why."
    exit 0
  fi
  exit "$1"
}

[ -f "$REPO/.gitmodules" ] || exit 0

# A hook has nobody to answer a prompt, and must not read its JSON on stdin.
if [ "$MODE" = hook ]; then
  exec </dev/null 2>/dev/null
  export GIT_TERMINAL_PROMPT=0
fi

status="$(git -C "$REPO" submodule status)" || failed $?

paths=()
while read -r path; do
  [ -z "$path" ] || paths+=("$path")
done <<<"$(grep "$WANTED" <<<"$status" | awk '{print $2}')"
[ "${#paths[@]}" -gt 0 ] || exit 0

update() { git -C "$REPO" submodule update --init --recursive -- "${paths[@]}"; }

if [ "$MODE" = hook ]; then
  update >/dev/null || failed $?
else
  update || failed $?
fi
echo "project-setup: checked out ${paths[*]}"
