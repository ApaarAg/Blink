#!/usr/bin/env bash
# Checks the Android version and the F-Droid metadata.
# Usage: android/scripts/check-release.sh [vX.Y.Z]
set -euo pipefail
export LC_ALL=C.UTF-8 # makes ${#text} count characters, not bytes

fail() {
  echo "check-release: $*" >&2
  exit 1
}

# Reads build.gradle.kts from stdin. Only plain literals work, as in F-Droid's own parser.
version_code() { sed -nE 's/^[[:space:]]*versionCode[[:space:]]*=[[:space:]]*([^[:space:]]+).*/\1/p'; }
version_name() { sed -nE 's/^[[:space:]]*versionName[[:space:]]*=[[:space:]]*"([^"]+)".*/\1/p'; }

check_text() {
  local file=$1 limit=$2 text
  [[ -f $file ]] || fail "$file is missing"
  text=$(<"$file")
  [[ $text =~ [^[:space:]] ]] || fail "$file is empty"
  ((${#text} <= limit)) || fail "$file has ${#text} characters, the limit is $limit"
}

tag=${1:-}
cd "$(dirname "$0")/../.."
gradle=android/app/build.gradle.kts
metadata=fastlane/metadata/android/en-US
positive_integer='^[1-9][0-9]*$'

name=$(version_name <"$gradle")
code=$(version_code <"$gradle")
[[ -n $name ]] || fail "no versionName found in $gradle"
[[ $code =~ $positive_integer ]] || fail "versionCode '$code' is not a positive integer"
[[ -z $tag || $tag == "v$name" ]] || fail "tag $tag does not match versionName $name (expected v$name)"

check_text "$metadata/title.txt" 50
check_text "$metadata/short_description.txt" 80
check_text "$metadata/full_description.txt" 4000
check_text "$metadata/changelogs/$code.txt" 500
[[ -s $metadata/images/icon.png ]] || fail "$metadata/images/icon.png is missing or empty"

if [[ -n $tag ]]; then
  tags=$(git tag --list 'v*')
  for other in $tags; do
    [[ $other =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ && $other != "$tag" ]] || continue
    # The v0.1.x tags are older than the Android app.
    git cat-file -e "$other:$gradle" 2>/dev/null || continue
    old=$(git show "$other:$gradle" | version_code)
    [[ $old =~ $positive_integer ]] || fail "cannot read versionCode in tag $other"
    ((code > old)) || fail "versionCode $code must be higher than $old, used by tag $other"
  done
fi

echo "check-release: OK, $name ($code)${tag:+, tag $tag}"
