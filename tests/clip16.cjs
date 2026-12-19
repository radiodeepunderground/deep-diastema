// SPDX-License-Identifier: GPL-3.0-only
const fs = require("node:fs"),
  vm = require("node:vm"),
  assert = require("node:assert/strict");
const html = fs.readFileSync("deploy/server/index16.html", "utf8");
assert.equal(html.split('id="clipLamp"').length, 2);
const js = html.split("<script>")[1].split("</script>")[0];
new vm.Script(js);
const lamp = { dataset: {} },
  tp = { dataset: {} },
  ctx = { T: (a) => a, $: (id) => (id === "#clipLamp" ? lamp : tp) };
vm.runInNewContext(js.slice(js.indexOf("let clipUntil"), js.indexOf("let meterFrame")), ctx);
function check(t, left, right, expected) {
  ctx.updateClip({ left, right, tp: 3, gr: 6 }, t);
  assert.equal(lamp.dataset.state, expected);
}
check(0, null, null, "idle");
check(10, -0.01, -120, "ok");
check(20, 0, -12, "clip");
check(3019, -12, -12, "clip");
check(3020, -12, -12, "ok");
check(3100, -6, 0.2, "clip");
check(5000, 1, -1, "clip");
check(7800, -2, -2, "clip");
ctx.updateClip(null, 7900);
assert.equal(lamp.dataset.state, "idle");
check(7950, -2, -2, "ok");
console.log("Clip lamp OK");
assert.equal(tp.dataset.state, "idle");
ctx.updateClip({ left: -1.8, right: -1.8, sampleOver: false, trueOver: true, tp: 1.3 }, 8000);
assert.equal(lamp.textContent, "PCM OK");
assert.equal(tp.textContent, "TP CLIP");
ctx.updateClip({ left: -30, right: -30, sampleOver: false, trueOver: false, tp: 1.3 }, 12000);
assert.equal(tp.textContent, "TP OK");
ctx.updateClip(null, 13000);
assert.equal(tp.textContent, "TP —");
const api = vm.runInNewContext(
  js.slice(0, js.indexOf("function download")) + "({factory,ports,liquidsoap})",
);
const { execFileSync } = require("node:child_process");
const fresh = execFileSync("python3", ["-B", "deploy/server/rdu_profile.py", "field"], {
  encoding: "utf8",
});
for (const v of Object.values(api.factory)) {
  const out = api.liquidsoap(v);
  assert.equal(
    out.split("\n").slice(1, 3).join("\n"),
    "%ifdef ladspa.deepdiastemaserver\nradio = ladspa.deepdiastemaserver(",
  );
  assert.equal(out.match(/ladspa\./g).length, 2);
  assert.equal(out.split("def rdu_mp3_gain").length, 2);
  assert.ok(out.includes(fs.readFileSync("deploy/server/gains_rdu.liq", "utf8")));
  for (const [i, [key]] of api.ports.entries()) {
    const raw = out.match(new RegExp("^  " + key + "=([^,]+),", "m"))[1];
    assert.equal(raw === "true" ? 1 : raw === "false" ? 0 : Number(raw), v[i]);
  }
}
const values = api.ports.map(([key]) => {
  const s = fresh.match(new RegExp("^  " + key + "=([^,]+),", "m"))[1];
  return s === "true" ? 1 : s === "false" ? 0 : Number(s);
});
assert.equal(api.liquidsoap(values), fresh);
console.log("Server export and independent TP alarms OK");
