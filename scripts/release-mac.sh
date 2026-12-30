#!/usr/bin/env bash
# Build, sign, notarize and attach the macOS release files from a Mac, for
# when the release workflow's macOS job can't run (no GitHub Mac runner).
# Needs the Developer ID certificates and a notarytool profile.
#
#   scripts/release-mac.sh <version> [options]
#
#   <version>                 e.g. 1.4.0 (a leading v is accepted)
#   --dry-run                 do everything except upload
#   --clobber                 replace macOS files already attached to the release
#   --notary-profile <name>   notarytool keychain profile (default: $FTU_NOTARY_PROFILE, else "flowtoys")
#   --run-id <id>             release run to take missing Windows/Linux files from
#                             (default: the Release Please run on the tag's commit)
#   -h, --help
#
# It refuses to start unless the tag exists on GitHub and here at the same
# commit, CMakeLists.txt's version equals it, this checkout is a clean copy of
# the tag, the GitHub Release exists, the Developer ID identities are in the
# keychain and the notarytool profile works. It then builds, signs, packages,
# notarizes, staples and verifies exactly as release.yml does (the shared steps
# are scripts/macos-release.sh), checks the results with Gatekeeper, and
# uploads with `gh release upload`. Missing Windows/Linux files are taken from
# the tag's release run. Each file goes up twice, with and without the version
# in its name (scripts/unversioned-copies.sh). Nothing already attached is
# replaced without --clobber, and Windows/Linux files are never replaced.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
STEPS="$ROOT/scripts/macos-release.sh"
COPIES="$ROOT/scripts/unversioned-copies.sh"

REPO="${FTU_REPO:-flowtoys-inc/FlowtoysUpdater}"
REMOTE="${FTU_REMOTE:-https://github.com/$REPO.git}"
TEAM_ID="${FTU_TEAM_ID:-YLHB8LP34S}"
NOTARY_PROFILE="${FTU_NOTARY_PROFILE:-flowtoys}"

DRY_RUN=false
CLOBBER=false
RUN_ID=""
VERSION=""

say() { echo "==> $*"; }
die() {
  echo "error: $*" >&2
  exit 1
}

usage() {
  sed -n '6,15p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
}

while [ $# -gt 0 ]; do
  case "$1" in
    --dry-run) DRY_RUN=true ;;
    --clobber) CLOBBER=true ;;
    --notary-profile)
      [ $# -ge 2 ] || die "--notary-profile needs a name"
      NOTARY_PROFILE="$2"
      shift
      ;;
    --run-id)
      [ $# -ge 2 ] || die "--run-id needs a run id"
      RUN_ID="$2"
      shift
      ;;
    -h | --help)
      usage
      exit 0
      ;;
    -*)
      usage >&2
      die "unknown option $1"
      ;;
    *)
      [ -z "$VERSION" ] || die "only one version, please"
      VERSION="${1#v}"
      ;;
  esac
  shift
done

[ -n "$VERSION" ] || {
  usage >&2
  die "give the release version, e.g. 1.4.0"
}
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || die "'$VERSION' is not a version like 1.4.0"
[ -n "$NOTARY_PROFILE" ] || die "the notarytool profile name is empty"
[[ -z "$RUN_ID" || "$RUN_ID" =~ ^[0-9]+$ ]] || die "--run-id must be a number"

TAG="v$VERSION"
MAC_FILES=("FlowtoysUpdater-osx-$VERSION.zip" "FlowtoysUpdater-osx-$VERSION.pkg"
  "FlowtoysUpdater-osx.zip" "FlowtoysUpdater-osx.pkg")
WIN_FILE="FlowtoysUpdater-win-x64-$VERSION.exe"
LINUX_FILE="FlowtoysUpdater-linux-$VERSION.zip"
OTHER_FILES=("$WIN_FILE" "$LINUX_FILE" "FlowtoysUpdater-win-x64.exe" "FlowtoysUpdater-linux.zip")

cd "$ROOT"

# ---------------------------------------------------------------------------
# Preflight: every refusal happens here, before anything is built.
# ---------------------------------------------------------------------------

[ "$(uname -s)" = "Darwin" ] || die "this builds the macOS release; run it on a Mac"
for tool in git gh cmake xcrun codesign pkgbuild ditto security spctl; do
  command -v "$tool" >/dev/null 2>&1 || die "'$tool' not found on PATH"
done

say "Checking tag $TAG"
remote_refs="$(git ls-remote "$REMOTE" "refs/tags/$TAG" "refs/tags/$TAG^{}")" ||
  die "could not list tags on $REMOTE"
# An annotated tag lists twice; the peeled (^{}) line is the commit.
remote_sha="$(echo "$remote_refs" | awk '$2 ~ /\^\{\}$/ {print $1}')"
[ -n "$remote_sha" ] || remote_sha="$(echo "$remote_refs" | awk 'NF {print $1}' | head -n1)"
[ -n "$remote_sha" ] || die "tag $TAG does not exist on GitHub ($REPO). Is the version right, and has release-please tagged it?"
local_sha="$(git rev-parse -q --verify "refs/tags/$TAG^{commit}" || true)"
[ -n "$local_sha" ] || die "tag $TAG is not in this checkout. Run: git fetch origin tag $TAG"
[ "$local_sha" = "$remote_sha" ] ||
  die "local tag $TAG is $local_sha but GitHub's is $remote_sha. Run: git fetch -f origin tag $TAG"

cmake_version_at_tag="$(git show "$TAG:CMakeLists.txt" | sed -nE 's/^project\(FlowtoysUpdater VERSION ([0-9.]+).*/\1/p')"
[ "$cmake_version_at_tag" = "$VERSION" ] ||
  die "tag $TAG has project VERSION '$cmake_version_at_tag' in CMakeLists.txt, not $VERSION. The app would look for files with a different version."

say "Checking this checkout is a clean copy of $TAG"
head_sha="$(git rev-parse HEAD)"
[ "$head_sha" = "$local_sha" ] || die "HEAD is $head_sha, not $TAG ($local_sha). Run: git switch --detach $TAG"
dirty="$(git status --porcelain --untracked-files=all --ignore-submodules=none)"
[ -z "$dirty" ] || die "the checkout has changes or untracked files; release from a clean copy of $TAG:
$dirty"
bad_submodules="$(git submodule status --recursive | grep -v '^ ' || true)"
[ -z "$bad_submodules" ] ||
  die "submodules aren't at $TAG's commits (run: git submodule update --init --recursive):
$bad_submodules"
cmake_version_here="$(sed -nE 's/^project\(FlowtoysUpdater VERSION ([0-9.]+).*/\1/p' CMakeLists.txt)"
[ "$cmake_version_here" = "$VERSION" ] || die "CMakeLists.txt here says $cmake_version_here, not $VERSION"

say "Checking the GitHub Release $TAG"
release_assets="$(gh release view "$TAG" -R "$REPO" --json assets --jq '.assets[].name')" ||
  die "there is no GitHub Release for $TAG in $REPO (or gh isn't logged in: gh auth status)"
# Here-strings, not pipes, into grep -q: under pipefail an early grep exit
# can fail the writer with SIGPIPE and turn a match into a miss.
has_asset() { grep -qxF -- "$1" <<<"$release_assets"; }
for f in "${MAC_FILES[@]}"; do
  if has_asset "$f" && [ "$CLOBBER" != "true" ]; then
    die "$f is already attached to $TAG. Pass --clobber to replace it."
  fi
done
need_other=()
for f in "${OTHER_FILES[@]}"; do has_asset "$f" || need_other+=("$f"); done
# Where to get each platform's file: the release run if it isn't attached; if
# only its unversioned copy is missing, the attached file itself, so both
# names hold the same bytes.
from_run=()
from_release=()
for f in "$WIN_FILE" "$LINUX_FILE"; do
  copy="${f/-$VERSION./.}"
  if ! has_asset "$f"; then
    ! has_asset "$copy" ||
      die "$copy is attached to $TAG without $f, so the two could end up as different builds. Delete $copy from the release, then run this again."
    from_run+=("$f")
  elif ! has_asset "$copy"; then
    from_release+=("$f")
  fi
done

say "Checking Developer ID identities for team $TEAM_ID"
# One valid identity of each kind for the team, named in full, so codesign
# and pkgbuild can't pick another team's (or an expired) certificate.
find_identity() {
  local policy="$1" kind="$2" names count
  names="$(security find-identity -v -p "$policy" | sed -nE "s/.*\"($kind: .*\($TEAM_ID\))\"$/\1/p" | sort -u)"
  count="$(printf '%s' "$names" | grep -c . || true)"
  [ "$count" -eq 1 ] || die "expected one valid '$kind' identity for team $TEAM_ID in the keychain, found $count (security find-identity -v -p $policy)."
  # Two certificates with this same name (a renewal) would be ambiguous too.
  count="$(security find-identity -v -p "$policy" | grep -cF "\"$names\"" || true)"
  [ "$count" -eq 1 ] || die "$count valid identities are named '$names'; codesign can't choose. Remove the expired or duplicate one from the keychain."
  printf '%s' "$names"
}
SIGN_IDENTITY_APP="$(find_identity codesigning "Developer ID Application")"
SIGN_IDENTITY_INSTALLER="$(find_identity basic "Developer ID Installer")"
echo "    $SIGN_IDENTITY_APP"
echo "    $SIGN_IDENTITY_INSTALLER"

say "Checking notarytool keychain profile '$NOTARY_PROFILE'"
if ! xcrun notarytool history --keychain-profile "$NOTARY_PROFILE" >/dev/null 2>&1; then
  die "the notarytool keychain profile '$NOTARY_PROFILE' is missing or doesn't work.
Set it up once (it prompts for the app-specific password and keeps it in your keychain):
  xcrun notarytool store-credentials $NOTARY_PROFILE --apple-id <your Apple ID> --team-id $TEAM_ID
then check it with: xcrun notarytool history --keychain-profile $NOTARY_PROFILE
Or pass another profile with --notary-profile <name>."
fi

WORK="$ROOT/build/release-mac-$VERSION"
OTHER="$WORK/other"
if [ ${#need_other[@]} -gt 0 ]; then
  say "The release lacks ${need_other[*]}; fetching them"
  rm -rf "$OTHER"
  mkdir -p "$OTHER"
fi
if [ ${#from_run[@]} -gt 0 ]; then
  if [ -z "$RUN_ID" ]; then
    RUN_ID="$(gh run list -R "$REPO" --workflow release-please.yml --commit "$local_sha" --limit 1 --json databaseId --jq '.[0].databaseId // empty')" || true
    [ -n "$RUN_ID" ] || die "found no Release Please run for $TAG's commit $local_sha; pass --run-id"
  fi
  run_sha="$(gh run view "$RUN_ID" -R "$REPO" --json headSha --jq .headSha)" || die "can't read run $RUN_ID"
  [ "$run_sha" = "$local_sha" ] || die "run $RUN_ID built $run_sha, not $TAG ($local_sha)"
  for f in "${from_run[@]}"; do
    case "$f" in
      "$WIN_FILE") artifact=release-windows ;;
      *) artifact=release-linux ;;
    esac
    gh run download "$RUN_ID" -R "$REPO" -n "$artifact" -D "$OTHER" ||
      die "couldn't download $artifact from run $RUN_ID (it may have expired or never been built)"
    [ -s "$OTHER/$f" ] || die "run $RUN_ID's $artifact has no $f"
  done
fi
for f in ${from_release[@]+"${from_release[@]}"}; do
  gh release download "$TAG" -R "$REPO" -p "$f" -D "$OTHER" ||
    die "couldn't download $f from the release"
done
[ ${#need_other[@]} -eq 0 ] || "$COPIES" "$VERSION" "$OTHER"

# ---------------------------------------------------------------------------
# Build, sign, package, notarize, verify: the shared steps.
# ---------------------------------------------------------------------------

export HAVE_SIGNING=true HAVE_INSTALLER_SIGNING=true HAVE_NOTARIZATION=true
export SIGN_IDENTITY_APP SIGN_IDENTITY_INSTALLER
export NOTARY_KEYCHAIN_PROFILE="$NOTARY_PROFILE"
BUILD="$WORK/build"
DIST="$WORK/dist"
APP="$BUILD/FlowtoysUpdater_artefacts/Release/FlowtoysUpdater.app"

say "Building $TAG in $BUILD ($(xcodebuild -version 2>/dev/null | head -n1 || echo 'Xcode version unknown'))"
rm -rf "$BUILD" "$DIST"
"$STEPS" build "$BUILD"

say "Checking the built app"
version_out="$("$APP/Contents/MacOS/FlowtoysUpdater" --version | tr -d '\r')"
[ "$version_out" = "FlowtoysUpdater $VERSION" ] || die "the built app says '$version_out', expected 'FlowtoysUpdater $VERSION'"
archs="$(lipo -archs "$APP/Contents/MacOS/FlowtoysUpdater")"
for a in arm64 x86_64; do
  [[ " $archs " == *" $a "* ]] || die "the built app lacks $a (has: $archs)"
done

say "Signing, packaging, notarizing"
"$STEPS" sign "$APP"
"$STEPS" package "$APP" "$VERSION" "$DIST"
"$STEPS" notarize "$APP" "$VERSION" "$DIST"
"$STEPS" verify "$APP" "$VERSION" "$DIST"

# The shared verify checks the app in the build tree. Also check the files
# that get uploaded, the way a user's Mac will: Gatekeeper on the app from
# the zip and on the pkg.
say "Gatekeeper checks on the files to upload"
check="$(mktemp -d)"
trap 'rm -rf "$check"' EXIT
ditto -x -k "$DIST/FlowtoysUpdater-osx-$VERSION.zip" "$check"
gatekeeper() {
  local out
  out="$(spctl --assess -vv "$@" 2>&1)" || {
    echo "$out" >&2
    die "Gatekeeper rejected ${*: -1}"
  }
  echo "$out"
  grep -q 'source=Notarized Developer ID' <<<"$out" || die "${*: -1} is not notarized (Gatekeeper: $out)"
}
gatekeeper --type execute "$check/FlowtoysUpdater.app"
xcrun stapler validate "$check/FlowtoysUpdater.app"
signer="$(codesign -dv "$check/FlowtoysUpdater.app" 2>&1)"
grep -qx "TeamIdentifier=$TEAM_ID" <<<"$signer" || die "the app in the zip isn't signed by team $TEAM_ID"
gatekeeper --type install "$DIST/FlowtoysUpdater-osx-$VERSION.pkg"
xcrun stapler validate "$DIST/FlowtoysUpdater-osx-$VERSION.pkg"
"$COPIES" "$VERSION" "$DIST"

# ---------------------------------------------------------------------------
# Upload.
# ---------------------------------------------------------------------------

# The release may have changed while we built; look again.
release_assets="$(gh release view "$TAG" -R "$REPO" --json assets --jq '.assets[].name')" ||
  die "can't read the GitHub Release $TAG any more"
mac_paths=()
for f in "${MAC_FILES[@]}"; do
  if has_asset "$f" && [ "$CLOBBER" != "true" ]; then
    die "$f was attached to $TAG while this ran. Nothing uploaded; pass --clobber to replace it."
  fi
  mac_paths+=("$DIST/$f")
done
other_paths=()
for f in ${need_other[@]+"${need_other[@]}"}; do
  if has_asset "$f"; then
    say "$f was attached while this ran; leaving it"
  else
    other_paths+=("$OTHER/$f")
  fi
done

clobber_arg=()
[ "$CLOBBER" = "true" ] && clobber_arg=(--clobber)

if [ "$DRY_RUN" = "true" ]; then
  say "Dry run: every check passed. Would upload to $REPO $TAG:"
  for p in "${mac_paths[@]}" ${other_paths[@]+"${other_paths[@]}"}; do echo "    $p"; done
  say "Files are in $DIST${other_paths[*]:+ and $OTHER}"
  exit 0
fi

say "Uploading the macOS files to $TAG"
gh release upload "$TAG" -R "$REPO" ${clobber_arg[@]+"${clobber_arg[@]}"} "${mac_paths[@]}"
if [ ${#other_paths[@]} -gt 0 ]; then
  say "Uploading the missing Windows/Linux files to $TAG"
  gh release upload "$TAG" -R "$REPO" "${other_paths[@]}"
fi
say "Done: https://github.com/$REPO/releases/tag/$TAG"
