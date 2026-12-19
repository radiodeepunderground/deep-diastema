#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
# This internal entry point requires a confirmed target from the Linux CLI.
umask 077
cd "$(dirname "$0")/../.."
host=${1:?Adresse privée requise}
lan=${2:?Sous-réseau requis}
if [[ -n ${DOCKER_HOST:-} || -n ${DOCKER_CONTEXT:-} || $(docker context show) != default ]]; then
    echo 'Contexte Docker local requis.'
    exit 2
fi
name=deep-diastema-016
state="$HOME/.local/share/$name"
mkdir -p "$state"
exec 9>"$state/installation.lock"
flock -n 9 || { echo 'Installation en cours'; exit 2; }
python3 -B deploy/server/discover.py "$host" "$lan" "${3:-}" > "$state/detected"
meta=()
while IFS= read -r line; do meta+=("$line"); done < "$state/detected"
[[ ${#meta[@]} == 6 ]] || exit 2
cid=${meta[0]}
export image=${meta[1]}
slug=${meta[2]}
uid=${meta[3]}
gid=${meta[4]}
source_dir=${meta[5]}
export station="/var/azuracast/stations/$slug/config/.deep16"
echo "Station $slug · $(uname -m) · $host"
echo "Dossier de maintenance : $PWD"
target=/usr/lib/ladspa/deepdiastemaserver.so
az(){ docker exec -i -u azuracast "$cid" "$@"; }
signature_action(){
 python3 -B - "$1" "$slug" <<'PYDATA' | az php -r "$(tail -n +2 deploy/server/switch_rdu.php)"
import json,sys
from deploy.server.rdu_profile import station_block
print(json.dumps([sys.argv[1],sys.argv[2],station_block()]))
PYDATA
}
# Fresh installations only. Keep the existing processor and credentials intact.
if [[ -e "$state/endpoint" ]] || docker inspect --type container "$name" >/dev/null 2>&1 ||
   docker volume inspect "$name-data" >/dev/null 2>&1 ||
   docker volume inspect "$name-keys" >/dev/null 2>&1 ||
   az test -e "$station/startup-016"; then
  echo 'Installation DEEP existante. Aucune migration automatique.'
  exit 2
fi
python3 -B deploy/server/rdu_profile.py field > "$state/signature.liq"
signature_action preview
url="https://$host:8443/"
verify_module(){
[[ $(docker inspect -f '{{.Id}}' azuracast) == "$cid" ]]
for path in /usr/local/bin/rdu-control-016 "$target"; do
 file=out/${path##*/}
 sha=$(sha256sum "$file" | cut -d' ' -f1)
 az sha256sum "$path" | grep "^$sha "
done
az liquidsoap -h ladspa.deepdiastemaserver > out/check
grep -q lazer_pct out/check
}

python3 -B deploy/server/persist18.py "$cid" check
command -v openssl >/dev/null
command -v curl >/dev/null
python3 - "$host" <<'PY'
import socket,sys
with socket.socket() as s:s.bind((sys.argv[1],8443))
PY
echo 'Test du module dans un AzuraCast temporaire sans accès aux médias.'
bash deploy/server/probe.sh
mkdir -p out/site
cp LICENSE deploy/server/{app.py,index16.html,Dockerfile} deploy/web/{server.py,preset_bank.py} out/site/
chmod 644 out/site/*
docker build -q -t "$name:local" out/site
data="$name-data"
keys="$name-keys"

# Before HTTPS is confirmed no startup preset, endpoint or Compose override
# has been committed. Clean up only the resources carrying this run's nonce.
attempt=$(openssl rand -hex 16)
cleanup_staging(){
    local vol id
    if [[ -e "$state/endpoint" ]]; then return; fi
    rm -f out/private/key.pem out/private/auth.sha256
    id=$(docker inspect --type container -f '{{.Id}} {{index .Config.Labels "deep.attempt"}}' "$name" 2>/dev/null) || id=''
    if [[ -n "$id" && "${id#* }" == "$attempt" ]]; then
        docker rm -f "${id%% *}" >/dev/null || echo 'Conteneur temporaire à vérifier.' >&2
    fi
    for vol in "$data" "$keys"; do
        if [[ $(docker volume inspect -f '{{index .Labels "deep.attempt"}}' "$vol" 2>/dev/null) == "$attempt" ]]; then
            docker volume rm "$vol" >/dev/null || echo "Volume temporaire à vérifier · $vol" >&2
        fi
    done
}
trap cleanup_staging EXIT
trap 'exit 130' INT TERM HUP

for vol in "$data" "$keys"; do
    docker volume create --label "rdu.station=$slug" --label "deep.attempt=$attempt" "$vol" >/dev/null
    [[ $(docker volume inspect -f '{{index .Labels "deep.attempt"}}' "$vol") == "$attempt" ]]
done
mkdir -p out/private
openssl req -x509 -newkey rsa:3072 -nodes -days 365 -subj "/CN=$host" -addext "subjectAltName=IP:$host" -addext 'basicConstraints=critical,CA:FALSE' -keyout out/private/key.pem -out out/private/cert.pem 2>out/cert.log
openssl x509 -in out/private/cert.pem -noout -fingerprint -sha256 > out/private/fingerprint
password=$(openssl rand -hex 18)
printf 'Basic %s' "$(printf 'rdu:%s' "$password" | openssl base64 -A)" | sha256sum | cut -d' ' -f1 > out/private/auth.sha256
 python3 -B deploy/server/rdu_profile.py bank > out/private/bank.json
docker run --rm --network none --user 0:0 --entrypoint sh --security-opt=no-new-privileges \
 -v "$PWD/out/private:/seed:ro" -v "$keys:/keys" -v "$data:/data" "$name:local" -ec '
 umask 077
 if test -f /seed/bank.json && ! test -f /data/bank.json; then cp /seed/bank.json /data/; fi
 cp /seed/cert.pem /seed/key.pem /seed/auth.sha256 /keys/
 chown -R "$1:$2" /data /keys
 chmod 700 /keys /data
 ' sh "$uid" "$gid"
rm -f out/private/key.pem out/private/auth.sha256
docker run --rm --network none --read-only --user "$uid:$gid" --cap-drop ALL \
 -v "$data:/data" -v "$keys:/keys:ro" --entrypoint python3 "$name:local" -c 'import app;app.configure(app.Path("/opt/deep/app"),app.Path("/data"));app.make("127.0.0.1",0,"127.0.0.1","127.0.0.0/8",app.Path("/keys"),app.core.page).server_close()'
[[ $(docker inspect -f '{{.Id}}' azuracast) == "$cid" ]]
az sh -ec 'test ! -L "$1"; mkdir -p -m 700 "$1"; test -w "$1"' sh "$station"
docker run -d --name "$name" --label "deep.attempt=$attempt" --label "rdu.station=$slug" --restart unless-stopped \
 --user "$uid:$gid" --cap-drop ALL --security-opt=no-new-privileges --read-only \
 --pids-limit 80 --memory=192m --cpus=1 -p "$host:8443:8443" \
 -e DEEP_HOST="$host" -e DEEP_LAN="$lan" \
 --mount "type=bind,source=$source_dir,target=/station,readonly" \
 -v "$data:/data" -v "$keys:/keys:ro" "$name:local" >/dev/null
verify(){
 local status
 status=$(curl --noproxy '*' --cacert out/private/cert.pem --connect-timeout 2 --max-time 4 -s -o /dev/null -w '%{http_code}' "$url") || return 1
 [[ $status == 401 ]] || return 1
 printf 'user = "rdu:%s"\n' "$password" | curl --config - --noproxy '*' --cacert out/private/cert.pem --max-time 5 -fsS "$url" > out/returned.html || return 1
 cmp -s out/returned.html deploy/server/index16.html
}

verified=false
for n in {1..10}; do
    if verify; then
        verified=true
        break
    fi
    sleep 1
done
if [[ $verified != true ]]; then
    echo 'Échec HTTPS. Nettoyage des ressources temporaires avant une nouvelle installation.' >&2
    exit 1
fi

# Commit the verified dashboard. From here on credentials and data must
# survive any failure of the independent station activation.
cp out/private/fingerprint "$state/fingerprint"
printf '%s %s\n' "$url" "$lan" > "$state/endpoint.tmp"
mv "$state/endpoint.tmp" "$state/endpoint"
trap - EXIT INT TERM HUP
echo "OK SERVER 0.19 · HTTPS vérifié · $url"
cat "$state/fingerprint"
echo "Identifiant : rdu"
echo 'Conserve le mot de passe ci-dessous dans ton trousseau. Ne le partage pas.'
printf 'Mot de passe privé : %s\n' "$password"

[[ $(docker inspect -f '{{.Id}}' azuracast) == "$cid" ]]
echo 'Recréation du service AzuraCast et vérification des deux montages en lecture seule.'
cid=$(python3 -B deploy/server/persist18.py "$cid" publish "$host" "$lan")
[[ -n "$cid" && "$cid" != "${meta[0]}" ]]
meta[0]=$cid
printf '%s\n' "${meta[@]}" > "$state/detected"
verify_module
verify || { echo 'Régie HTTPS indisponible après recréation.'; exit 1; }
echo 'Deux montages DEEP actifs. AutoDJ et régie HTTPS disponibles.'
signature_action preview
az test ! -e "$station/startup-016"
python3 -B deploy/server/rdu_profile.py seed | az /usr/local/bin/rdu-control-016 seed
signature_action on
printf 'get\n' | az /usr/local/bin/rdu-control-016 | awk 'NF==39 && $1=="ok" && $9==0 && $16==1 && $17 < -2.699 && $17 > -2.701 && $39=="saved"{ok=1} END{exit !ok}'
echo 'DEEP actif · réglages mémorisés · plafond −2,7 dBTP.'
printf 'Ouvrez la régie DEEP dans votre navigateur depuis le réseau privé · %s\n' "$url"
