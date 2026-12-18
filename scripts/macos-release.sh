#!/usr/bin/env bash
# The macOS release steps, shared by the release workflow's macOS job
# (.github/workflows/release.yml) and the local fallback command
# (scripts/release-mac.sh), so the two can't drift apart.
#
#   scripts/macos-release.sh build    <build-dir>
#   scripts/macos-release.sh sign     <app>
#   scripts/macos-release.sh package  <app> <version> <out-dir>
#   scripts/macos-release.sh notarize <app> <version> <out-dir>
#   scripts/macos-release.sh verify   <app> <version> <out-dir>
#
# Each step reads the same switches the CI job sets, all "true"/"false":
#   HAVE_SIGNING            a Developer ID Application identity is available
#   HAVE_INSTALLER_SIGNING  a Developer ID Installer identity is available
#   HAVE_NOTARIZATION       notarytool credentials are available
# and, optionally, the identities to sign with (defaults match the CI keychain,
# which holds exactly one of each):
#   SIGN_IDENTITY_APP        default "Developer ID Application"
#   SIGN_IDENTITY_INSTALLER  default "Developer ID Installer"
#
# notarize authenticates with NOTARY_KEYCHAIN_PROFILE (a profile saved with
# `xcrun notarytool store-credentials`) if it is set, otherwise with
# NOTARY_APPLE_ID, NOTARY_PASSWORD and NOTARY_TEAM_ID from the environment.
# Nothing here prints them.
#
# Output names follow the self-updater's contract (brain/SELF-UPDATE.md):
#   <out-dir>/FlowtoysUpdater-osx-<version>.zip and .pkg

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

: "${HAVE_SIGNING:=false}"
: "${HAVE_INSTALLER_SIGNING:=false}"
: "${HAVE_NOTARIZATION:=false}"
: "${SIGN_IDENTITY_APP:=Developer ID Application}"
: "${SIGN_IDENTITY_INSTALLER:=Developer ID Installer}"

die() {
  echo "error: $*" >&2
  exit 1
}

usage() {
  sed -n '6,10p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//' >&2
  exit 2
}

# The release build: universal, Release, default generator. CI's macOS
# release job and the local command both build exactly this.
step_build() {
  local dir="$1"
  cmake -B "$dir" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
  cmake --build "$dir" --parallel
}

step_sign() {
  local app="$1"
  [ "$HAVE_SIGNING" = "true" ] || die "sign needs HAVE_SIGNING=true"
  codesign --force --deep --options runtime --timestamp --sign "$SIGN_IDENTITY_APP" "$app"
}

step_package() {
  local app="$1" v="$2" out="$3"
  mkdir -p "$out"
  if [ "$HAVE_SIGNING" != "true" ]; then
    # No Developer ID: seal the bundle with an ad-hoc signature, or
    # quarantined downloads get killed at launch on newer macOS (#24).
    codesign --force --deep --sign - "$app"
  fi
  codesign --verify --deep --strict "$app"
  rm -f "$out/FlowtoysUpdater-osx-$v.zip" "$out/FlowtoysUpdater-osx-$v.pkg"
  ditto -c -k --keepParent "$app" "$out/FlowtoysUpdater-osx-$v.zip"
  # Same postinstall auto-launch behavior as the old Packages.app pkg.
  local scripts
  scripts="$(mktemp -d)"
  cp "$ROOT/launchApp.sh" "$scripts/postinstall"
  chmod +x "$scripts/postinstall"
  local sign_args=()
  if [ "$HAVE_INSTALLER_SIGNING" = "true" ]; then
    sign_args=(--sign "$SIGN_IDENTITY_INSTALLER" --timestamp)
  fi
  pkgbuild --component "$app" \
    --install-location /Applications \
    --identifier com.benkuper.flowtoysupdater \
    --version "$v" \
    --scripts "$scripts" \
    ${sign_args[@]+"${sign_args[@]}"} \
    "$out/FlowtoysUpdater-osx-$v.pkg"
  rm -rf "$scripts"
}

notary_auth=()
set_notary_auth() {
  if [ -n "${NOTARY_KEYCHAIN_PROFILE:-}" ]; then
    notary_auth=(--keychain-profile "$NOTARY_KEYCHAIN_PROFILE")
  else
    [ -n "${NOTARY_APPLE_ID:-}" ] && [ -n "${NOTARY_PASSWORD:-}" ] && [ -n "${NOTARY_TEAM_ID:-}" ] ||
      die "notarize needs NOTARY_KEYCHAIN_PROFILE, or NOTARY_APPLE_ID, NOTARY_PASSWORD and NOTARY_TEAM_ID"
    notary_auth=(--apple-id "$NOTARY_APPLE_ID" --password "$NOTARY_PASSWORD" --team-id "$NOTARY_TEAM_ID")
  fi
}

# notarytool can exit 0 on a rejected submission; check the status and
# print Apple's log so a rejection is debuggable.
notarize_file() {
  local out id status
  out=$(xcrun notarytool submit "$1" "${notary_auth[@]}" --wait --output-format json)
  echo "$out"
  id=$(echo "$out" | plutil -extract id raw -)
  status=$(echo "$out" | plutil -extract status raw -)
  if [ "$status" != "Accepted" ]; then
    xcrun notarytool log "$id" "${notary_auth[@]}" || true
    echo "::error::Notarization of $1 finished as '$status'." >&2
    return 1
  fi
}

step_notarize() {
  local app="$1" v="$2" out="$3"
  # Apple rejects anything not signed with a Developer ID.
  [ "$HAVE_SIGNING" = "true" ] || die "notarize needs HAVE_SIGNING=true"
  [ "$HAVE_NOTARIZATION" = "true" ] || die "notarize needs HAVE_NOTARIZATION=true"
  set_notary_auth
  notarize_file "$out/FlowtoysUpdater-osx-$v.zip"
  xcrun stapler staple "$app"
  rm "$out/FlowtoysUpdater-osx-$v.zip"
  ditto -c -k --keepParent "$app" "$out/FlowtoysUpdater-osx-$v.zip"
  # The pkg was built before stapling, so the app inside it is signed but
  # not stapled; the pkg itself is notarized and stapled when it is signed.
  if [ "$HAVE_INSTALLER_SIGNING" = "true" ]; then
    notarize_file "$out/FlowtoysUpdater-osx-$v.pkg"
    xcrun stapler staple "$out/FlowtoysUpdater-osx-$v.pkg"
  fi
}

step_verify() {
  local app="$1" v="$2" out="$3"
  [ "$HAVE_SIGNING" = "true" ] || die "verify needs HAVE_SIGNING=true"
  codesign --verify --deep --strict --verbose=2 "$app"
  codesign -dv "$app" 2>&1 | grep -E '^(Authority|TeamIdentifier|Timestamp|Runtime)'
  if [ "$HAVE_NOTARIZATION" = "true" ]; then xcrun stapler validate "$app"; fi
  if [ "$HAVE_INSTALLER_SIGNING" = "true" ]; then
    pkgutil --check-signature "$out/FlowtoysUpdater-osx-$v.pkg"
    if [ "$HAVE_NOTARIZATION" = "true" ]; then xcrun stapler validate "$out/FlowtoysUpdater-osx-$v.pkg"; fi
  fi
}

[ $# -ge 1 ] || usage
cmd="$1"
shift
case "$cmd" in
  build) [ $# -eq 1 ] || usage; step_build "$@" ;;
  sign) [ $# -eq 1 ] || usage; step_sign "$@" ;;
  package) [ $# -eq 3 ] || usage; step_package "$@" ;;
  notarize) [ $# -eq 3 ] || usage; step_notarize "$@" ;;
  verify) [ $# -eq 3 ] || usage; step_verify "$@" ;;
  *) usage ;;
esac
