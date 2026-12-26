#!/bin/sh
set -eu
arc=$PWD/arc
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
cd "$root"
export GIT_CONFIG_GLOBAL=$root/config
git config --global user.name Test
git config --global user.email test@example.org
git config --global url."file://$root/remote/".insteadOf https://github.com/demo/
for lib in first second; do
    git init -q "remote/$lib.git"
done
echo 'IMPORT "inner"' >remote/first.git/lib.arc
echo 'IMPORT "https://github.com/demo/second/value.arc"' >remote/first.git/inner.arc
echo 'fn answer() then return 42 end' >remote/second.git/value.arc
for lib in first second; do
    git -C "remote/$lib.git" add .
    git -C "remote/$lib.git" commit -qm initial
done
printf '%s\n' 'IMPORT "github.com/demo/first"' 'print(answer())' >main.arc
cp main.arc original
"$arc" get github.com/demo/first
check() {
    output=$("$arc" main.arc)
    test "$output" = "$1"
    cmp original main.arc
}
check 42
mv remote offline
check 42
mv offline remote
echo 'fn answer() then return 77 end' >remote/second.git/value.arc
git -C remote/second.git commit -qam updated
mv .arc old-cache
check 42
"$arc" get -u github.com/demo/second
check 77
if "$arc" get github.com/demo/../escape; then exit 1; fi
echo broken >arc.lock/demo/second.sha
if "$arc" get github.com/demo/second; then exit 1; fi
echo PASS
