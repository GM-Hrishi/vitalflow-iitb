#pragma once
/*
 * Bedside page. The ESP32 keeps its own access point (VitalFlow-<bed>, WPA2,
 * http://192.168.4.1) next to the hospital WiFi, and the server answers on both
 * interfaces, so a phone on the same hospital WiFi can open http://<LAN IP>/ and
 * keep its internet. No internet is needed to load the page.
 *
 * An HTTPS dashboard cannot fetch an HTTP device (mixed content), so the dashboard
 * does not read this page; the page is opened directly by IP.
 *
 *   GET /             the page, which polls /api/state every 2 s
 *   GET /api/state    the live JSON plus the hotspot name
 *   GET /api/live     as in v3: the nurse app's hotspot mode polls this
 *   GET /api/history  as in v3: ?min=30, this boot's flash log, at most 360 points
 *
 * Read-only: no endpoint changes a setting; settings change only on the TFT menu.
 * The JSON holds no WiFi credentials or keys. Anything but GET gets a bare 405.
 *
 * Needs from the sketch: buildLiveJson(), LIVE_JSON_CAP, BED_ID, `logbook`.
 */
#include <WebServer.h>

WebServer web(80);

static const char LOCAL_PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>VitalFlow bedside</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Cpath fill='%230E7C6F' d='M16 2C16 2 5 15 5 21a11 11 0 0 0 22 0C27 15 16 2 16 2z'/%3E%3C/svg%3E">
<style>
:root{--bg:#F4FAF8;--card:#fff;--ink:#0F2A33;--mut:#51666E;--line:#D9E7E3;--teal:#0E9F8E;--teal2:#0E7C6F;--crit:#D63D42;--warn:#A86A00;--warnbg:#FBF1DE;--off:#5B6B72}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.45 system-ui,sans-serif}
main{max-width:560px;margin:0 auto;padding:16px}
h1,.big,h2{font-family:Georgia,serif;font-weight:400}
h1{font-size:26px;margin:0;color:var(--teal2)}
.tag{margin:0;color:var(--mut);font-size:14px}
.top{display:flex;justify-content:space-between;align-items:flex-start;gap:12px;margin-bottom:12px}
.bed{font-weight:600;text-align:right;overflow-wrap:anywhere}
.st{display:block;font-weight:400;font-size:13px;color:var(--mut)}
.lost .st{color:var(--off);font-weight:600}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px 16px;margin-bottom:12px}
h2{font-size:17px;margin:0 0 8px}
.lab{margin:0;color:var(--mut);font-size:13px}
.big{font-size:40px;line-height:1.15;font-variant-numeric:tabular-nums}
.pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}
.mid{font-family:Georgia,serif;font-size:26px;line-height:1.2;font-variant-numeric:tabular-nums;overflow-wrap:anywhere}
.small{font-size:14px;color:var(--mut)}
#alarms{list-style:none;margin:0 0 12px;padding:0}
#alarms li{border-radius:10px;padding:10px 14px;margin-bottom:8px;font-weight:600}
#alarms .critical{background:var(--crit);color:#fff}
#alarms .caution{background:var(--warnbg);color:var(--ink);border-left:6px solid var(--warn)}
#calm{color:var(--teal2);font-weight:600;margin:0 0 12px}
.bar{position:relative;height:18px;background:#E6F0ED;border-radius:9px;margin:10px 0 28px}
.fill{height:100%;background:var(--teal);border-radius:9px;width:0}
dl{display:grid;grid-template-columns:auto 1fr;gap:4px 16px;margin:0}
dt{color:var(--mut)}dd{margin:0;text-align:right;font-variant-numeric:tabular-nums}
.foot{margin:0;font-size:14px;color:var(--mut)}
.lost .card,.lost #alarms{opacity:.55}
:focus-visible{outline:3px solid var(--teal2);outline-offset:2px}
</style></head><body><main id="app">
<div class="top"><div><h1>VitalFlow</h1><p class="tag">A watchful eye on every drip</p></div>
<div class="bed"><span id="bed">Bedside unit</span><span class="st" id="st" role="status">Connecting to the unit</span></div></div>
<ul id="alarms" aria-live="polite"></ul><p id="calm" hidden>No alarms active</p>
<section class="card"><p class="lab">Empty in</p><div class="big" id="eta">&ndash;</div><p class="small" id="fluid"></p>
<div class="bar" id="bar" role="img" aria-label="Bottle level"><div class="fill" id="fill"></div></div>
<p class="lab" id="pct"></p></section>
<section class="card"><div><p class="lab">Flow</p><div class="mid" id="flow">&ndash;</div><p class="small" id="order"></p></div>
</section>
<section class="card pair" id="vit" hidden><div><p class="lab" title="Reads high versus a smartwatch in bench tests (best run +4 bpm)">Heart rate</p><div class="mid" id="hr">&ndash;</div><p class="small" id="rh"></p></div>
<div><p class="lab" title="SpO2 not yet validated">SpO2 (not validated)</p><div class="mid" id="o2">&ndash;</div></div></section>
<section class="card"><h2>Stored rules</h2><dl>
<dt>Rate</dt><dd id="rx">&ndash;</dd><dt>Tolerance</dt><dd id="dev">&ndash;</dd>
<dt>Low volume</dt><dd id="low">&ndash;</dd><dt>Bottle</dt><dd id="vol">&ndash;</dd></dl></section>
<p class="foot">Settings are changed on the unit.</p><p class="foot" id="ap"></p>
</main><script>
const $=i=>document.getElementById(i),T=(i,v)=>{const e=$(i);if(e.textContent!==v)e.textContent=v};
const ALARMS={"patient-unresponsive":"Possible unresponsive patient: check the patient now","hr-low":"Low heart rate: check the patient now","hr-high":"High heart rate: patient may be stressed","irregular-rhythm":"Irregular heartbeat: check the pulse by hand","hr-out-of-range":"Heart rate outside this patient's range","bottle-empty":"Bottle empty: replace the IV bottle","flow-stopped":"Flow stopped: check line and cannula","flow-high":"Flow above the order: check infusion settings","flow-low":"Flow below the order: check for a kink or a part-closed flow regulator","low-volume":"Low volume: prepare a replacement bottle"};
const CRIT=new Set(["patient-unresponsive","hr-low","bottle-empty","flow-stopped"]);
const num=v=>typeof v==="number"&&isFinite(v);
function eta(ml,f){if(!num(ml)||!num(f)||f<=1||ml<=0)return"–";const m=Math.round(ml/f*60);return m<60?m+" min":Math.floor(m/60)+" h "+m%60+" min"}
let shown="",last=0,seen=false;
function render(d){
 T("bed",d.bed||"Bedside unit");
 T("eta",eta(d.fluidMl,d.flowRateMlPerHr));
 T("fluid",num(d.fluidMl)&&num(d.capacityMl)?Math.round(d.fluidMl)+" of "+Math.round(d.capacityMl)+" mL left":"");
 const p=num(d.bottlePercentRemaining)?Math.min(100,Math.max(0,d.bottlePercentRemaining)):0,c=d.cfg||{};
 $("fill").style.width=p+"%";T("pct",Math.round(p)+"% left");
 $("bar").setAttribute("aria-label","Bottle "+Math.round(p)+"% full");
 T("flow",num(d.flowRateMlPerHr)?Math.round(d.flowRateMlPerHr)+" mL/hr":"–");
 T("order",c.rxMlHr?"order "+c.rxMlHr+" mL/hr":"no order set");
 const v=num(d.heartRate)||num(d.spo2)||(d.rhythm&&d.rhythm!=="unknown");$("vit").hidden=!v;
 if(v){T("hr",num(d.heartRate)?d.heartRate+" bpm":"–");T("o2",num(d.spo2)?d.spo2+"%":"–");T("rh",d.rhythm&&d.rhythm!=="unknown"?"rhythm "+d.rhythm:"")}
 T("rx",c.rxMlHr?c.rxMlHr+" mL/hr":"No order");T("dev","±"+c.devPct+"%");T("low",c.lowPct+"%");T("vol",c.volumeMl+" mL");
 const a=d.alarms||[],k=a.join();
 if(k!==shown){shown=k;const u=$("alarms");u.textContent="";for(const n of a){const l=document.createElement("li");l.className=CRIT.has(n)?"critical":"caution";l.textContent=ALARMS[n]||n;u.append(l)}}
 $("calm").hidden=a.length>0||d.sensorOnline===false;
 T("ap",d.ap?"Hotspot "+d.ap+" at 192.168.4.1":"");
 T("st",(d.sensorOnline===false?"Load cell offline":"Live")+" · "+(d.ip?"LAN "+d.ip:"hotspot only"));
}
async function poll(){
 try{const r=await fetch("/api/state",{cache:"no-store"});if(!r.ok)throw 0;const d=await r.json();last=Date.now();seen=true;$("app").classList.remove("lost");render(d)}catch(e){}
}
setInterval(()=>{if(seen&&Date.now()-last>6000||!seen&&Date.now()-start>6000){$("app").classList.add("lost");$("calm").hidden=true;T("st","Connection lost")}},1000);
const start=Date.now();poll();setInterval(poll,2000);
</script></body></html>)HTML";

int buildLiveJson(char *out, size_t cap);  // defined in the sketch

void webLive() {
  char body[LIVE_JSON_CAP];
  buildLiveJson(body, sizeof(body));
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", body);
}

void webState() {
  char body[LIVE_JSON_CAP + 48];
  int len = buildLiveJson(body, LIVE_JSON_CAP);
  snprintf(body + len - 1, sizeof(body) - len + 1, ",\"ap\":\"VitalFlow-%s\"}", BED_ID);
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", body);
}

// [ageSeconds, flow, pct, hr, spo2, flags] per point, newest last.
void webHistory() {
  uint32_t minutes = web.hasArg("min") ? constrain(web.arg("min").toInt(), 1, 120) : 30;
  uint16_t want = minutes * 60;
  LogRec *recs = (LogRec *)ps_malloc(sizeof(LogRec) * want);
  if (!recs) {
    web.send(503, "application/json", "{\"points\":[]}");
    return;
  }
  uint16_t got = logbook.readRecent(recs, want);
  uint16_t step = got > 360 ? (got + 359) / 360 : 1;
  uint32_t now = millis();
  String json;
  json.reserve(32 + (got / step + 1) * 34);
  json = "{\"points\":[";
  char buf[64];
  bool first = true;
  for (uint16_t i = got ? (got - 1) % step : 0; i < got; i += step) {
    const LogRec &r = recs[i];
    snprintf(buf, sizeof(buf), "%s[%lu,%.1f,%u,%u,%u,%u]", first ? "" : ",",
             (unsigned long)((now - r.upMs) / 1000), r.flowX10 / 10.0f, r.pct, r.hr, r.spo2, r.flags);
    json += buf;
    first = false;
  }
  json += "]}";
  free(recs);
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", json);
}

// The core's WebServer caps header lines and URI length itself, but buffers a
// non-GET body on the heap before routing. This handler takes every non-GET request
// first, so the core streams the body through a small fixed buffer instead, and the
// connection is cut as soon as the body passes the limit.
const size_t WEB_MAX_BODY = 1024;

class RejectNonGetHandler : public RequestHandler {
 public:
  bool canHandle(WebServer &, HTTPMethod method, const String &) override { return method != HTTP_GET; }
  bool canRaw(WebServer &, const String &) override { return true; }
  void raw(WebServer &server, const String &, HTTPRaw &upload) override {
    if (upload.totalSize > WEB_MAX_BODY) server.client().stop();
  }
  bool handle(WebServer &server, HTTPMethod, const String &) override {
    server.send(405, "text/plain", "Method not allowed");
    return true;
  }
};

void webTask(void *) {
  static RejectNonGetHandler rejectNonGet;
  web.addHandler(&rejectNonGet);
  web.on("/", HTTP_GET, []() {
    web.sendHeader("X-Content-Type-Options", "nosniff");
    web.send_P(200, "text/html", LOCAL_PAGE);
  });
  web.on("/api/state", HTTP_GET, webState);
  web.on("/api/live", HTTP_GET, webLive);
  web.on("/api/history", HTTP_GET, webHistory);
  web.onNotFound([]() { web.send(404, "text/plain", "Not found"); });
  web.begin();
  for (;;) {
    web.handleClient();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
