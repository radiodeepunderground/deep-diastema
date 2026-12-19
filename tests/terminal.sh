#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Exercise the README literally with a local asset and a simulated installation.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export HOME="$tmp/account" asset="$PWD/build/deep.sh"
mkdir "$HOME"
awk '/^## Install from the Linux terminal/{section=1}
     section && /^```bash$/{block=1; next}
     block && /^```$/{exit}
     block{print}' README.md > "$tmp/commands"
test -s "$tmp/commands"

curl(){
    local repo=https://github.com/radiodeepunderground/deep-diastema
    if [[ $1 == -fsS ]]; then
        [[ $2 == --proto && $3 == '=https' && $4 == -o && $5 == /dev/null ]]
        [[ $6 == -w && $7 == '%{redirect_url}' && $8 == "$repo/releases/latest/download/deep.sh" ]]
        if [[ $scenario == wrong_redirect ]]; then
            echo "https://example.invalid/deep.sh"
        else
            echo "$repo/releases/download/test-version/deep.sh"
        fi
        return 0
    fi
    [[ $1 == -fsSL && $2 == --proto && $3 == '=https' && $4 == --proto-redir && $5 == '=https' ]]
    [[ $6 == "$repo/releases/download/test-version/deep.sh?sha256=$(sha256sum "$asset" | cut -d' ' -f1)" ]]
    [[ $7 == -o ]]
    case "$scenario" in
        missing) return 22 ;;
        damaged) printf 'incomplete\n' > "$8" ;;
        valid) cp "$asset" "$8" ;;
    esac
}
bash(){
    [[ $1 == deep-diastema/deep.sh && $2 == install ]]
    cmp "$asset" "$1"
    printf 'install\n' >> "$HOME/invocations"
}
export -f curl bash
for scenario in wrong_redirect missing damaged valid; do
    export scenario
    if /bin/bash "$tmp/commands" > "$tmp/output" 2>&1; then
        [[ $scenario == valid ]]
    else
        if [[ $scenario == valid ]]; then cat "$tmp/output"; exit 1; fi
        [[ ! -e "$HOME/deep-diastema" && ! -e "$HOME/invocations" ]]
    fi
done
[[ $(cat "$HOME/invocations") == install ]]
base="$HOME/deep-diastema"
cmp "$asset" "$base/deep.sh"
printf 'existing\n' > "$base/deep.sh"
if /bin/bash "$tmp/commands" > "$tmp/output" 2>&1; then exit 1; fi
[[ $(cat "$HOME/invocations") == install && $(cat "$base/deep.sh") == existing ]]
echo 'OK terminal download, integrity check, no launch on failure and no overwrite'
