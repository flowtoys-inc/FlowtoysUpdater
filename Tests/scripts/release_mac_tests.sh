#!/usr/bin/env bash
# Tests for scripts/release-mac.sh, scripts/macos-release.sh and
# scripts/unversioned-copies.sh: every refusal, the dry run, the upload
# rules, and the shared CI steps.
#
# Each case runs the scripts in a throwaway git repo whose "GitHub" is a
# local bare repo, with gh, security, xcrun, codesign, cmake, … replaced by
# stubs (Tests/scripts/stubs) that log their arguments. No network, no
# keychain, no Apple. Runs on macOS and Linux:
#
#   Tests/scripts/release_mac_tests.sh            # all cases
#   Tests/scripts/release_mac_tests.sh dry_run    # cases whose name matches
#
# Set TEST_BASH=/bin/bash to run the scripts under macOS's bash 3.2.

set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC="$(cd "$HERE/../.." && pwd)"
TEST_BASH="${TEST_BASH:-bash}"
FILTER="${1:-}"

PASS=0
FAIL=0
FAILED=()
V=1.4.0

# --- fixture ---------------------------------------------------------------

# A repo at v$V, pushed with its tag to a bare "GitHub", and a fresh stub state.
setup() {
  T="$(mktemp -d)"
  export FAKE_STATE="$T/state"
  mkdir -p "$FAKE_STATE" "$T/repo/scripts"
  git init -q --bare "$T/origin.git"
  (
    cd "$T/repo" || exit 1
    git init -q -b master
    git config user.email test@example.com
    git config user.name test
    git config commit.gpgsign false
    git config tag.gpgsign false
    cp "$SRC/scripts/release-mac.sh" "$SRC/scripts/macos-release.sh" "$SRC/scripts/unversioned-copies.sh" scripts/
    cp "$SRC/launchApp.sh" .
    printf '/build*/\n' >.gitignore
    write_cmake "$V"
    git add -A
    git commit -qm "release $V"
    git tag "v$V"
    git remote add origin "$T/origin.git"
    git push -q origin master "v$V"
  )
  TAG_SHA="$(git -C "$T/repo" rev-parse HEAD)"

  export PATH="$HERE/stubs:$ORIG_PATH"
  export FTU_REMOTE="$T/origin.git"
  export FTU_REPO=test/FlowtoysUpdater
  unset FTU_NOTARY_PROFILE FTU_TEAM_ID
  # Defaults for the stubs: a Mac, a release with no files, both identities,
  # a working notary profile, a release run on the tag's commit.
  export FAKE_UNAME=Darwin FAKE_VERSION="$V" FAKE_APP_VERSION="$V"
  export FAKE_RUN_ID=111 FAKE_RUN_SHA="$TAG_SHA"
  unset FAKE_NO_RELEASE FAKE_NO_PROFILE FAKE_NOTARY_STATUS FAKE_VERIFY_FAIL \
    FAKE_STAPLER_FAIL FAKE_SPCTL_FAIL FAKE_NO_RUN FAKE_DOWNLOAD_FAIL
  : >"$FAKE_STATE/assets"
  cat >"$FAKE_STATE/identities" <<'EOF'
  1) 1111111111111111111111111111111111111111 "Apple Development: Someone (ABCDE12345)"
  2) 2222222222222222222222222222222222222222 "Developer ID Installer: Flowtoys, Inc. (YLHB8LP34S)"
  3) 3333333333333333333333333333333333333333 "Developer ID Application: Flowtoys, Inc. (YLHB8LP34S)"
     3 valid identities found
EOF
  : >"$FAKE_STATE/log"
}

write_cmake() {
  printf 'cmake_minimum_required(VERSION 3.22)\nproject(FlowtoysUpdater VERSION %s LANGUAGES C CXX) # x-release-please-version\n' "$1" >CMakeLists.txt
}

attach() { printf '%s\n' "$@" >>"$FAKE_STATE/assets"; }

# Runs the command; OUT holds stdout+stderr, STATUS the exit code.
run_release() {
  OUT="$(cd "$T/repo" && "$TEST_BASH" scripts/release-mac.sh "$@" 2>&1)"
  STATUS=$?
}

# --- assertions --------------------------------------------------------------

CASE_OK=true
fail() {
  CASE_OK=false
  echo "    FAIL: $*"
}
expect_status() { [ "$STATUS" -eq "$1" ] || fail "exit $STATUS, expected $1"; }
expect_refused() { [ "$STATUS" -ne 0 ] || fail "exited 0, expected a refusal"; }
expect_out() { grep -qF -- "$1" <<<"$OUT" || fail "output lacks: $1"; }
expect_not_out() { ! grep -qF -- "$1" <<<"$OUT" || fail "output has: $1"; }
expect_log() { grep -qF -- "$1" "$FAKE_STATE/log" || fail "no call matching: $1"; }
expect_no_log() { ! grep -qF -- "$1" "$FAKE_STATE/log" || fail "unexpected call: $(grep -F -- "$1" "$FAKE_STATE/log" | head -n1)"; }
# The files of a finished run, under build/release-mac-$V.
expect_same_file() { cmp -s "$T/repo/build/release-mac-$V/$1" "$T/repo/build/release-mac-$V/$2" || fail "$1 and $2 differ or are missing"; }
expect_nothing_built() { expect_no_log "cmake "; }
expect_no_upload() { expect_no_log "gh release upload"; }

run_case() {
  local name="$1"
  [ -z "$FILTER" ] || [[ "$name" == *"$FILTER"* ]] || return 0
  CASE_OK=true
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

# --- refusals ----------------------------------------------------------------

test_no_version() {
  run_release
  expect_refused
  expect_out "give the release version"
}

test_bad_version() {
  run_release 1.4
  expect_refused
  expect_out "is not a version"
}

test_unknown_option() {
  run_release "$V" --force
  expect_refused
  expect_out "unknown option --force"
}

test_not_a_mac() {
  export FAKE_UNAME=Linux
  run_release "$V"
  expect_refused
  expect_out "run it on a Mac"
}

test_tag_missing_on_github() {
  run_release 1.4.1
  expect_refused
  expect_out "tag v1.4.1 does not exist on GitHub"
  expect_nothing_built
}

test_tag_missing_locally() {
  git -C "$T/repo" tag -d "v$V" >/dev/null
  run_release "$V"
  expect_refused
  expect_out "git fetch origin tag v$V"
}

test_local_tag_differs_from_github() {
  (cd "$T/repo" && git commit -q --allow-empty -m other && git tag -f "v$V" >/dev/null)
  run_release "$V"
  expect_refused
  expect_out "GitHub's is $TAG_SHA"
}

test_tag_and_project_version_differ() {
  (cd "$T/repo" && git tag v1.5.0 && git push -q origin v1.5.0 && git switch -q --detach v1.5.0)
  run_release 1.5.0
  expect_refused
  expect_out "has project VERSION '1.4.0'"
  expect_nothing_built
}

test_head_is_not_the_tag() {
  (cd "$T/repo" && git commit -q --allow-empty -m after)
  run_release "$V"
  expect_refused
  expect_out "not v$V"
  expect_out "git switch --detach v$V"
}

test_modified_file() {
  echo "# local edit" >>"$T/repo/launchApp.sh"
  run_release "$V"
  expect_refused
  expect_out "has changes or untracked files"
  expect_out "launchApp.sh"
  expect_nothing_built
}

test_untracked_file() {
  touch "$T/repo/stray.txt"
  run_release "$V"
  expect_refused
  expect_out "stray.txt"
}

test_ignored_build_dir_is_fine() {
  mkdir -p "$T/repo/build/old"
  touch "$T/repo/build/old/junk"
  run_release "$V" --dry-run
  expect_status 0
}

test_no_github_release() {
  export FAKE_NO_RELEASE=1
  run_release "$V"
  expect_refused
  expect_out "no GitHub Release for v$V"
  expect_nothing_built
}

test_mac_zip_already_attached() {
  attach "FlowtoysUpdater-osx-$V.zip"
  run_release "$V"
  expect_refused
  expect_out "FlowtoysUpdater-osx-$V.zip is already attached"
  expect_out "--clobber"
  expect_nothing_built
}

test_mac_pkg_already_attached() {
  attach "FlowtoysUpdater-osx-$V.pkg"
  run_release "$V" --dry-run
  expect_refused
  expect_out "FlowtoysUpdater-osx-$V.pkg is already attached"
}

test_unversioned_mac_file_already_attached() {
  attach "FlowtoysUpdater-osx.pkg"
  run_release "$V"
  expect_refused
  expect_out "FlowtoysUpdater-osx.pkg is already attached"
  expect_nothing_built
}

test_no_application_identity() {
  grep -v 'Developer ID Application' "$FAKE_STATE/identities" >"$FAKE_STATE/i" && mv "$FAKE_STATE/i" "$FAKE_STATE/identities"
  run_release "$V"
  expect_refused
  expect_out "expected one valid 'Developer ID Application' identity for team YLHB8LP34S"
  expect_nothing_built
}

test_no_installer_identity() {
  grep -v 'Developer ID Installer' "$FAKE_STATE/identities" >"$FAKE_STATE/i" && mv "$FAKE_STATE/i" "$FAKE_STATE/identities"
  run_release "$V"
  expect_refused
  expect_out "'Developer ID Installer'"
}

test_other_teams_identity_is_ignored() {
  sed -i.bak 's/Flowtoys, Inc. (YLHB8LP34S)"$/Someone Else (ZZZZZZZZZZ)"/' "$FAKE_STATE/identities"
  run_release "$V"
  expect_refused
  expect_out "found 0"
}

test_duplicate_identity_names() {
  echo '  4) 4444444444444444444444444444444444444444 "Developer ID Application: Flowtoys, Inc. (YLHB8LP34S)"' >>"$FAKE_STATE/identities"
  run_release "$V"
  expect_refused
  expect_out "2 valid identities are named 'Developer ID Application: Flowtoys, Inc. (YLHB8LP34S)'"
  expect_nothing_built
}

test_notary_profile_missing() {
  export FAKE_NO_PROFILE=1
  run_release "$V" --dry-run
  expect_refused
  expect_out "keychain profile 'flowtoys' is missing"
  expect_out "xcrun notarytool store-credentials flowtoys --apple-id <your Apple ID> --team-id YLHB8LP34S"
  expect_nothing_built
}

test_notary_profile_name_from_flag() {
  export FAKE_NO_PROFILE=1
  run_release "$V" --notary-profile ftu-release
  expect_refused
  expect_out "keychain profile 'ftu-release' is missing"
  expect_log "xcrun notarytool history --keychain-profile ftu-release"
}

test_run_built_another_commit() {
  export FAKE_RUN_SHA=0123456789012345678901234567890123456789
  run_release "$V" --dry-run
  expect_refused
  expect_out "run 111 built 0123456789012345678901234567890123456789"
  expect_nothing_built
}

test_no_release_run() {
  export FAKE_NO_RUN=1
  run_release "$V" --dry-run
  expect_refused
  expect_out "pass --run-id"
  expect_nothing_built
}

test_artifact_expired() {
  export FAKE_DOWNLOAD_FAIL=1
  run_release "$V" --dry-run
  expect_refused
  expect_out "couldn't download release-windows from run 111"
  expect_nothing_built
}

test_built_app_reports_another_version() {
  export FAKE_APP_VERSION=1.3.0
  run_release "$V" --dry-run
  expect_refused
  expect_out "the built app says 'FlowtoysUpdater 1.3.0'"
  expect_no_log "codesign --force"
}

# --- checks that stop the upload -------------------------------------------------

test_notarization_rejected() {
  export FAKE_NOTARY_STATUS=Invalid
  run_release "$V"
  expect_refused
  expect_out "finished as 'Invalid'"
  expect_log "xcrun notarytool log"
  expect_no_upload
}

test_signature_check_fails() {
  export FAKE_VERIFY_FAIL=1
  run_release "$V"
  expect_refused
  expect_no_upload
}

test_staple_check_fails() {
  export FAKE_STAPLER_FAIL=1
  run_release "$V"
  expect_refused
  expect_no_upload
}

test_gatekeeper_rejects() {
  export FAKE_SPCTL_FAIL=1
  run_release "$V"
  expect_refused
  expect_out "Gatekeeper rejected"
  expect_no_upload
}

test_mac_file_attached_while_building() {
  # The second `gh release view` (just before uploading) sees a new file.
  echo "FlowtoysUpdater-osx-$V.zip" >"$FAKE_STATE/assets_later"
  run_release "$V"
  expect_refused
  expect_out "was attached to v$V while this ran"
  expect_no_upload
}

# --- dry run and upload ----------------------------------------------------------

test_dry_run_does_everything_but_upload() {
  run_release "$V" --dry-run
  expect_status 0
  expect_log "cmake -B $T/repo/build/release-mac-$V/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
  expect_log 'codesign --force --deep --options runtime --timestamp --sign Developer ID Application: Flowtoys, Inc. (YLHB8LP34S)'
  expect_log 'pkgbuild --component'
  expect_log '--sign Developer ID Installer: Flowtoys, Inc. (YLHB8LP34S) --timestamp'
  expect_log "xcrun notarytool submit $T/repo/build/release-mac-$V/dist/FlowtoysUpdater-osx-$V.zip --keychain-profile flowtoys --wait"
  expect_log "xcrun notarytool submit $T/repo/build/release-mac-$V/dist/FlowtoysUpdater-osx-$V.pkg --keychain-profile flowtoys --wait"
  expect_log "pkgutil --check-signature"
  expect_log "spctl --assess -vv --type install"
  expect_log "gh run download 111 -R test/FlowtoysUpdater -n release-windows"
  expect_log "gh run download 111 -R test/FlowtoysUpdater -n release-linux"
  expect_no_upload
  expect_out "Would upload"
  expect_out "dist/FlowtoysUpdater-osx-$V.zip"
  expect_out "dist/FlowtoysUpdater-osx-$V.pkg"
  expect_out "other/FlowtoysUpdater-win-x64-$V.exe"
  expect_out "other/FlowtoysUpdater-linux-$V.zip"
  expect_out "dist/FlowtoysUpdater-osx.zip"
  expect_out "dist/FlowtoysUpdater-osx.pkg"
  expect_out "other/FlowtoysUpdater-win-x64.exe"
  expect_out "other/FlowtoysUpdater-linux.zip"
}

test_upload_fills_in_missing_files() {
  run_release "$V"
  expect_status 0
  expect_log "gh release upload v$V -R test/FlowtoysUpdater $T/repo/build/release-mac-$V/dist/FlowtoysUpdater-osx-$V.zip $T/repo/build/release-mac-$V/dist/FlowtoysUpdater-osx-$V.pkg $T/repo/build/release-mac-$V/dist/FlowtoysUpdater-osx.zip $T/repo/build/release-mac-$V/dist/FlowtoysUpdater-osx.pkg"
  expect_log "gh release upload v$V -R test/FlowtoysUpdater $T/repo/build/release-mac-$V/other/FlowtoysUpdater-win-x64-$V.exe $T/repo/build/release-mac-$V/other/FlowtoysUpdater-linux-$V.zip $T/repo/build/release-mac-$V/other/FlowtoysUpdater-win-x64.exe $T/repo/build/release-mac-$V/other/FlowtoysUpdater-linux.zip"
  expect_no_log "--clobber"
  expect_same_file "dist/FlowtoysUpdater-osx-$V.zip" dist/FlowtoysUpdater-osx.zip
  expect_same_file "dist/FlowtoysUpdater-osx-$V.pkg" dist/FlowtoysUpdater-osx.pkg
  expect_same_file "other/FlowtoysUpdater-win-x64-$V.exe" other/FlowtoysUpdater-win-x64.exe
  expect_same_file "other/FlowtoysUpdater-linux-$V.zip" other/FlowtoysUpdater-linux.zip
}

test_upload_only_mac_when_others_attached() {
  attach "FlowtoysUpdater-win-x64-$V.exe" "FlowtoysUpdater-linux-$V.zip" FlowtoysUpdater-win-x64.exe FlowtoysUpdater-linux.zip
  run_release "$V"
  expect_status 0
  expect_no_log "gh run"
  expect_log "gh release upload v$V -R test/FlowtoysUpdater $T/repo/build/release-mac-$V/dist/FlowtoysUpdater-osx-$V.zip"
  expect_no_log "FlowtoysUpdater-win-x64-$V.exe $T"
  expect_no_log "other/"
}

# The attached versioned file is the one to copy: a run's artifact could be
# another build.
test_unversioned_copy_comes_from_the_attached_file() {
  attach "FlowtoysUpdater-win-x64-$V.exe" "FlowtoysUpdater-linux-$V.zip" FlowtoysUpdater-linux.zip
  run_release "$V"
  expect_status 0
  expect_no_log "gh run"
  expect_log "gh release download v$V -R test/FlowtoysUpdater -p FlowtoysUpdater-win-x64-$V.exe"
  expect_no_log "-p FlowtoysUpdater-linux"
  expect_log "gh release upload v$V -R test/FlowtoysUpdater $T/repo/build/release-mac-$V/other/FlowtoysUpdater-win-x64.exe"
  expect_no_log "other/FlowtoysUpdater-win-x64-$V.exe"
  [ "$(cat "$T/repo/build/release-mac-$V/other/FlowtoysUpdater-win-x64.exe")" = "attached FlowtoysUpdater-win-x64-$V.exe" ] ||
    fail "the copy isn't the attached file"
}

# Its versioned file would come from the run, perhaps another build.
test_unversioned_file_attached_alone() {
  attach FlowtoysUpdater-win-x64.exe
  run_release "$V"
  expect_refused
  expect_out "FlowtoysUpdater-win-x64.exe is attached to v$V without FlowtoysUpdater-win-x64-$V.exe"
  expect_nothing_built
}

test_attached_file_cannot_be_downloaded() {
  attach "FlowtoysUpdater-win-x64-$V.exe" "FlowtoysUpdater-linux-$V.zip"
  export FAKE_DOWNLOAD_FAIL=1
  run_release "$V"
  expect_refused
  expect_out "couldn't download FlowtoysUpdater-win-x64-$V.exe from the release"
  expect_nothing_built
}

test_only_linux_missing() {
  attach "FlowtoysUpdater-win-x64-$V.exe" FlowtoysUpdater-win-x64.exe
  run_release "$V"
  expect_status 0
  expect_no_log "-n release-windows"
  expect_log "gh release upload v$V -R test/FlowtoysUpdater $T/repo/build/release-mac-$V/other/FlowtoysUpdater-linux-$V.zip"
}

test_clobber_replaces_only_mac_files() {
  attach "FlowtoysUpdater-osx-$V.zip" "FlowtoysUpdater-osx-$V.pkg" FlowtoysUpdater-osx.zip FlowtoysUpdater-osx.pkg "FlowtoysUpdater-linux-$V.zip" FlowtoysUpdater-linux.zip
  run_release "$V" --clobber
  expect_status 0
  expect_log "gh release upload v$V -R test/FlowtoysUpdater --clobber $T/repo/build/release-mac-$V/dist/FlowtoysUpdater-osx-$V.zip"
  # The missing Windows file goes up separately, never with --clobber.
  expect_log "gh release upload v$V -R test/FlowtoysUpdater $T/repo/build/release-mac-$V/other/FlowtoysUpdater-win-x64-$V.exe"
  expect_no_log "--clobber $T/repo/build/release-mac-$V/other"
  expect_no_log "linux-$V.zip"
  expect_no_log "FlowtoysUpdater-linux.zip"
}

test_leading_v_and_run_id() {
  run_release "v$V" --run-id 222 --dry-run
  expect_status 0
  expect_log "gh run view 222"
  expect_no_log "gh run list"
}

test_no_credentials_in_arguments_or_output() {
  export NOTARY_PASSWORD=hunter2-secret NOTARY_APPLE_ID=someone@example.com NOTARY_TEAM_ID=YLHB8LP34S
  run_release "$V" --dry-run
  expect_status 0
  expect_no_log "--password"
  expect_no_log "--apple-id"
  expect_not_out "hunter2-secret"
}

# --- the shared steps as CI runs them --------------------------------------------

run_steps() {
  OUT="$(cd "$T/repo" && "$TEST_BASH" scripts/macos-release.sh "$@" 2>&1)"
  STATUS=$?
}

make_app() { mkdir -p "$T/repo/App.app/Contents/MacOS"; }

test_ci_unsigned_package() {
  make_app
  HAVE_SIGNING=false run_steps package App.app "$V" out
  expect_status 0
  expect_log "codesign --force --deep --sign - App.app"
  expect_log "ditto -c -k --keepParent App.app out/FlowtoysUpdater-osx-$V.zip"
  expect_log "--identifier com.benkuper.flowtoysupdater --version $V"
  expect_no_log "--sign Developer ID Installer"
}

test_ci_signed_package_uses_generic_identity() {
  make_app
  HAVE_SIGNING=true HAVE_INSTALLER_SIGNING=true run_steps package App.app "$V" .
  expect_status 0
  expect_no_log "codesign --force --deep --sign -"
  expect_log "--sign Developer ID Installer --timestamp ./FlowtoysUpdater-osx-$V.pkg"
}

test_ci_notarize_with_apple_id() {
  make_app
  export HAVE_SIGNING=true HAVE_NOTARIZATION=true HAVE_INSTALLER_SIGNING=true
  export NOTARY_APPLE_ID=someone@example.com NOTARY_PASSWORD=hunter2-secret NOTARY_TEAM_ID=YLHB8LP34S
  run_steps package App.app "$V" . && run_steps notarize App.app "$V" .
  expect_status 0
  expect_log "xcrun notarytool submit ./FlowtoysUpdater-osx-$V.zip --apple-id someone@example.com --password hunter2-secret --team-id YLHB8LP34S --wait"
  expect_log "xcrun stapler staple ./FlowtoysUpdater-osx-$V.pkg"
  expect_not_out "hunter2-secret"
  unset HAVE_SIGNING HAVE_NOTARIZATION HAVE_INSTALLER_SIGNING NOTARY_APPLE_ID NOTARY_PASSWORD NOTARY_TEAM_ID
}

test_ci_notarize_without_credentials() {
  HAVE_SIGNING=true HAVE_NOTARIZATION=true run_steps notarize App.app "$V" .
  expect_refused
  expect_out "notarize needs NOTARY_KEYCHAIN_PROFILE"
  expect_no_log "notarytool"
}

test_ci_verify_without_installer_cert_skips_pkg() {
  make_app
  HAVE_SIGNING=true HAVE_NOTARIZATION=true HAVE_INSTALLER_SIGNING=false run_steps verify App.app "$V" .
  expect_status 0
  expect_log "xcrun stapler validate App.app"
  expect_no_log "pkgutil"
}

# release.yml's publish job: every file the build jobs made, under both names.
test_unversioned_copies() {
  mkdir "$T/files"
  local f
  for f in "osx-$V.zip" "osx-$V.pkg" "win-x64-$V.exe" "linux-$V.zip"; do echo "$f" >"$T/files/FlowtoysUpdater-$f"; done
  OUT="$("$TEST_BASH" "$T/repo/scripts/unversioned-copies.sh" "$V" "$T/files" 2>&1)"
  STATUS=$?
  expect_status 0
  [ "$(cd "$T/files" && grep -r . FlowtoysUpdater-osx.zip FlowtoysUpdater-osx.pkg FlowtoysUpdater-win-x64.exe FlowtoysUpdater-linux.zip)" = "FlowtoysUpdater-osx.zip:osx-$V.zip
FlowtoysUpdater-osx.pkg:osx-$V.pkg
FlowtoysUpdater-win-x64.exe:win-x64-$V.exe
FlowtoysUpdater-linux.zip:linux-$V.zip" ] || fail "wrong copies"
  [ "$(find "$T/files" -type f | wc -l)" -eq 8 ] || fail "expected 8 files: $(ls "$T/files")"
}

test_unversioned_copies_of_nothing() {
  mkdir "$T/files"
  echo x >"$T/files/FlowtoysUpdater-osx-9.9.9.zip"
  OUT="$("$TEST_BASH" "$T/repo/scripts/unversioned-copies.sh" "$V" "$T/files" 2>&1)"
  STATUS=$?
  expect_refused
  expect_out "no FlowtoysUpdater-*-$V.* files"
}

test_steps_usage() {
  run_steps frobnicate
  expect_status 2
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
