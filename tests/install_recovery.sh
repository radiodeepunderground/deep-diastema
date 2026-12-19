#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Run the real installer in a disposable tree. No Docker daemon or network.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp -R deploy LICENSE "$tmp/"
export HOME="$tmp/home" MOCK="$tmp/state"
mkdir -p "$MOCK" "$HOME"
cd "$tmp"
cat > mocks.sh <<'MOCKS'
flock(){ :; }
sleep(){ :; }
sha256sum(){ cat >/dev/null; echo 'testhash  -'; }
openssl(){
    case $1 in
        req) touch out/private/{cert,key}.pem ;;
        rand) echo attempt1 ;;
        x509) echo fingerprint ;;
        base64) cat ;;
        *) exit 30 ;;
    esac
}
python3(){
    case "$*" in
        *discover.py*) printf '%s\n' az image station 1000 1000 /station ;;
        *persist18.py*publish*) touch "$MOCK/published"; echo replacement ;;
        *persist18.py*) : ;;
        *rdu_profile.py*) echo profile ;;
        *) cat >/dev/null; echo preview ;;
    esac
}
bash(){ [[ $1 == deploy/server/probe.sh ]]; mkdir -p out; }
curl(){
    if [[ ! -e $MOCK/healthy ]]; then return 7; fi
    if [[ $1 == --config ]]; then
        cat >/dev/null
        cat deploy/server/index16.html
    else
        printf 401
    fi
}
docker(){
    local last="${!#}"
    case "$1 $2" in
        'context show') echo default ;;
        'volume create') echo attempt1 > "$MOCK/$last" ;;
        'volume inspect') cat "$MOCK/$last" ;;
        'volume rm') rm "$MOCK/$last" ;;
        'inspect --type') cat "$MOCK/service" ;;
        'inspect -f') if [[ -e $MOCK/published ]]; then echo replacement; else echo az; fi ;;
        'rm -f') [[ $last == temporary ]] || return 33; rm "$MOCK/service" ;;
        'run -d') echo "temporary attempt1" > "$MOCK/service" ;;
        'run --rm'|'build -q') : ;;
        'exec -u') return 1 ;;
        'exec -i')
            if [[ -e $MOCK/published && $5 != replacement ]]; then return 36; fi
            case "$6" in
                test) [[ $7 == '!' ]] ;;
                php) cat >/dev/null ;;
                sh) : ;;
                sha256sum) echo 'testhash  module' ;;
                liquidsoap) echo lazer_pct ;;
                /usr/local/bin/rdu-control-016)
                    cat >/dev/null
                    if [[ ${7:-} != seed ]]; then
                        awk 'BEGIN{printf "ok 1 0"; for(i=4;i<=38;i++) printf " %s",(i==16?1:i==17?-2.7:0); print " saved"}'
                    fi ;;
                *) return 34 ;;
            esac ;;
        *) echo "Unexpected command: $1 $2" >&2; return 35 ;;
    esac
}
MOCKS
run_install(){
    BASH_ENV="$tmp/mocks.sh" /bin/bash deploy/server/install.sh 10.23.42.55 10.23.42.0/24 station
}
endpoint="$HOME/.local/share/deep-diastema-016/endpoint"
if run_install > failed.log 2>&1; then exit 1; fi
grep -q 'Échec HTTPS' failed.log || { cat failed.log; exit 1; }
[[ ! -e "$endpoint" && ! -e "$MOCK/service" && ! -e "$MOCK/published" ]]
[[ ! -e "$MOCK/deep-diastema-016-data" && ! -e "$MOCK/deep-diastema-016-keys" ]]
if grep -q 'dans votre navigateur' failed.log; then exit 1; fi
touch "$MOCK/healthy"
run_install > success.log
grep -Fq 'dans votre navigateur depuis le réseau privé · https://10.23.42.55:8443/' success.log
[[ -s "$endpoint" && -e "$MOCK/service" && -e "$MOCK/published" ]]
if run_install > duplicate.log; then exit 1; fi
grep -q 'existante' duplicate.log
[[ -s "$MOCK/deep-diastema-016-data" && -s "$MOCK/deep-diastema-016-keys" ]]
echo 'OK HTTPS failure, rollback, retry and refusal to overwrite'
