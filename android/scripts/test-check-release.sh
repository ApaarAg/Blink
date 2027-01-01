#!/usr/bin/env bash
# Tests check-release.sh in a temporary git repository.
set -euo pipefail

script=$(cd "$(dirname "$0")" && pwd)/check-release.sh
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
export GIT_AUTHOR_NAME=test GIT_AUTHOR_EMAIL=test@example.com
export GIT_COMMITTER_NAME=test GIT_COMMITTER_EMAIL=test@example.com

m=fastlane/metadata/android/en-US
passed=0
failed=0

set_version() { printf '    versionCode = %s\n    versionName = "%s"\n' "$1" "$2" >android/app/build.gradle.kts; }
chars() { printf "%0$1d" 0; }
release() { git add -A && git commit -qm "$1" && git tag "$1"; }

# expect <name> <expected output> <tag or ''> <command that changes the good repo>
# Expected output starting with "OK" means the check must pass.
expect() {
  local name=$1 want=$2 tag=$3 change=$4 out status=0 want_status=1
  [[ $want != OK* ]] || want_status=0
  rm -rf "$tmp/case"
  cp -r "$tmp/good" "$tmp/case"
  cd "$tmp/case"
  eval "$change"
  # LC_ALL=C proves that the script counts characters in any locale.
  out=$(LC_ALL=C android/scripts/check-release.sh ${tag:+"$tag"} 2>&1) || status=$?
  if [[ $status == "$want_status" && $out == *"$want"* ]]; then
    echo "ok   - $name"
    passed=$((passed + 1))
  else
    echo "FAIL - $name (exit $status): $out"
    failed=$((failed + 1))
  fi
}

# History: v0.1.0 has no android/ folder, v0.2.0 has versionCode 2, v0.3.0 is the good release.
mkdir "$tmp/good"
cd "$tmp/good"
git init -q
echo linux >README.md
release v0.1.0
mkdir -p android/app android/scripts "$m/changelogs" "$m/images"
cp "$script" android/scripts/
set_version 2 0.2.0
release v0.2.0
set_version 3 0.3.0
for file in title.txt short_description.txt full_description.txt changelogs/3.txt images/icon.png; do
  echo text >"$m/$file"
done
release v0.3.0

expect "good release without a tag" "OK, 0.3.0 (3)" "" true
expect "good release with its tag" "OK, 0.3.0 (3), tag v0.3.0" v0.3.0 true
expect "only older tag has no android/ folder" "OK" v0.3.0 "git tag -d v0.2.0 >/dev/null"

expect "tag differs from versionName" "does not match versionName" v0.4.0 true
expect "versionCode is zero" "not a positive integer" "" "set_version 0 0.3.0"
expect "versionCode is not a number" "not a positive integer" "" "set_version abc 0.3.0"
expect "versionCode equals another tag" "must be higher than 3, used by tag v0.3.0" v0.4.0 "set_version 3 0.4.0"
expect "versionCode is lower than another tag" "must be higher than 2, used by tag v0.2.0" v0.4.0 \
  "set_version 1 0.4.0; cp $m/changelogs/3.txt $m/changelogs/1.txt"

for entry in title.txt:50 short_description.txt:80 full_description.txt:4000 changelogs/3.txt:500; do
  file=${entry%:*}
  limit=${entry#*:}
  expect "$file is missing" "$file is missing" "" "rm $m/$file"
  expect "$file is empty" "$file is empty" "" "echo >$m/$file"
  expect "$file is at its limit" "OK" "" "chars $limit >$m/$file"
  expect "$file is over its limit" "the limit is $limit" "" "chars $((limit + 1)) >$m/$file"
done
expect "50 two-byte characters fit in title.txt" "OK" "" "printf 'é%.0s' {1..50} >$m/title.txt"
expect "icon.png is missing" "icon.png is missing or empty" "" "rm $m/images/icon.png"
expect "icon.png is empty" "icon.png is missing or empty" "" ": >$m/images/icon.png"

echo "$passed passed, $failed failed"
((failed == 0))
