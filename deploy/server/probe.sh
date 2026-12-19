#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
mkdir -p out
printf '#define RDU_CONFIG_DIR "%s"\n' "$station" > out/settings.h
docker run --rm --cpus=1 --memory=1500m --security-opt=no-new-privileges \
  -v "$PWD:/src:ro" -v "$PWD/out:/out" -w /tmp debian:bookworm-slim sh -ec '
 apt-get update -qq
 apt-get install -y --no-install-recommends g++ ladspa-sdk >/dev/null
 flags="-DRDU_METERS -std=c++20 -pthread -O2 -Wall -Wextra -I/src/dsp_core"
 g++ $flags /src/tests/web_live.cpp -o test && ./test || exit 1
 g++ $flags /src/tests/ladspa.cpp -o parity && ./parity || exit 1
 g++ $flags /src/tests/transitions.cpp -o transitions && ./transitions || exit 1
 flags="$flags -DRDU_STARTUP -DRDU_SERVER -include /out/settings.h"
 mkdir /tmp/persist
 g++ $flags /src/tests/web_startup.cpp -o startup && ./startup /tmp/persist || exit 1
 g++ $flags -DRDU_WEB -shared -fPIC -fvisibility=hidden -Wl,-z,defs /src/plugins/ladspa/plugin.cpp -o /out/deepdiastemaserver.so
 g++ $flags /src/plugins/ladspa/controller.cpp -o /out/rdu-control-016
 g++ $flags /src/plugins/ladspa/watch.cpp -o /out/rdu-watch-016
 g++ $flags /src/tests/web_meters.cpp -o meters && ./meters > readings || exit 1
 grep -q "corr.*-1.000" readings
 chmod 755 /out/*
'
cp deploy/server/fresh.liq out/activate.liq
# Verify both read-only bind targets in two independent disposable containers.
for cycle in 1 2; do
 docker run --rm --pull=never --network none --read-only --tmpfs /tmp:rw,noexec,nosuid \
  --cap-drop ALL --security-opt=no-new-privileges --user azuracast --entrypoint /bin/sh \
  -e HOME=/tmp -v "$PWD/out/deepdiastemaserver.so:/usr/lib/ladspa/deepdiastemaserver.so:ro" \
  -v "$PWD/out/rdu-control-016:/usr/local/bin/rdu-control-016:ro" "$image" -ec \
  'test -x /usr/local/bin/rdu-control-016; liquidsoap -h ladspa.deepdiastemaserver > /tmp/info; grep -q lazer_pct /tmp/info'
done
chmod 755 out
chmod 644 out/activate.liq
docker run --rm -i --pull=never --network none --read-only --tmpfs /tmp:rw,noexec,nosuid \
 --cap-drop ALL --security-opt=no-new-privileges --cpus=1 --memory=1g \
 --user azuracast --entrypoint /bin/sh -e HOME=/tmp -e RDU_DIASTEMA_TEST_DIR=/tmp -v "$PWD/out:/test:ro" \
 -v "$PWD/out/deepdiastemaserver.so:/usr/lib/ladspa/deepdiastemaserver.so:ro" "$image" -es <<'PROBE'
cd /tmp
liquidsoap -h ladspa.deepdiastemaserver > help
grep -q lazer_pct help
{ echo 'radio = blank()'; cat /test/activate.liq; echo 'output.dummy(radio)'; } > test.liq
liquidsoap --check test.liq
start(){
 timeout 45 liquidsoap test.liq > log 2>&1 &
 pid=$!
 for i in $(seq 1 50); do
  reply=$(echo get | /test/rdu-control-016 || true)
  case "$reply" in "ok "*) return 0;; esac
  sleep .3
 done
 tail -20 log;exit 1
}
finish(){
 if [ -n "$pid" ]; then kill "$pid" 2>/dev/null || true; wait "$pid" || true; pid=''; fi
}
pid=''
trap finish EXIT
start
set -- $reply
test "$#" = 39 && test "${38}" = 100 && test "${39}" = fallback || exit 1
new=$(echo "$reply" | sed 's/^ok /set /;s/ 100 fallback$/ 30/' | /test/rdu-control-016)
set -- $new
test "$1" = ok && test "$3" = 1 && test "${38}" = 30 || exit 1
echo "pin $2 $3" | /test/rdu-control-016 | grep ' 30 saved$'
finish
start
set -- $reply
test "${38}" = 30 && test "${39}" = saved || exit 1
echo "$reply" | sed 's/^ok /set /;s/ 30 saved$/ 100/' | /test/rdu-control-016 | grep ' 100 different$'
timeout 2 /test/rdu-watch-016 > snapshots || test "$?" = 124
test "$(grep -c 'scope' snapshots)" -ge 5
echo 'OK Liquidsoap isolé · redémarrage avec rappel à 30 % · mesures actives'
PROBE
