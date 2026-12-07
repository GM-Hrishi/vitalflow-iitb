// PC test for rules.h. Arduino only compiles the sketch's top folder and src/, so
// this file never reaches the firmware. From firmware/vitalflow_v4/tests:
//
//   g++ -std=c++17 -Wall -Wextra -o rules_test rules_test.cpp && ./rules_test rules_cases.json
//
// Dashboard parity check (a later job): the same JSON can drive severity.js from a
// small Node script run at the repo root. For each case:
//   alerts = deriveAlerts(c.reading, {
//     prescribedFlowMlPerHr: config.rxMlHr, flowDeviationPct: config.devPct,
//     lowVolumePct: config.lowPct, flowRange: { min: 0, max: Infinity } })
//   alerts = applyFlowStoppedGrace(alerts,
//     [{ t: c.flowingAtMs, flowRateMlPerHr: 2 }, ...(c.history ?? [])], { lastUpdated: c.nowMs })
// then compare alerts.map(a => a.kind) with c.expected. The open flowRange switches
// off the 20..180 fallback. Only cases marked dashboardDiffers should then disagree,
// and only those about a new bottle (flowHistory.js does not restart the grace).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "../rules.h"

// Just enough JSON for rules_cases.json: objects, arrays, strings, numbers, booleans.
struct Json {
  enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
  bool b = false;
  double n = 0;
  std::string s;
  std::vector<Json> a;
  std::map<std::string, Json> o;

  bool has(const std::string &k) const { return o.count(k) > 0; }
  double num(const std::string &k, double fallback) const { return has(k) ? o.at(k).n : fallback; }
  bool flag(const std::string &k) const { return has(k) && o.at(k).b; }
  std::string str(const std::string &k) const { return has(k) ? o.at(k).s : ""; }
};

struct Parser {
  const std::string &t;
  size_t i = 0;
  explicit Parser(const std::string &text) : t(text) {}

  [[noreturn]] void fail() const {
    std::printf("FAIL: bad JSON near byte %zu\n", i);
    std::exit(2);
  }
  void ws() {
    while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\r' || t[i] == '\t')) i++;
  }
  void expect(char c) {
    ws();
    if (i >= t.size() || t[i] != c) fail();
    i++;
  }
  bool peek(char c) {
    ws();
    return i < t.size() && t[i] == c;
  }
  std::string text() {
    expect('"');
    std::string out;
    while (i < t.size() && t[i] != '"') {
      if (t[i] == '\\') i++;
      out += t[i++];
    }
    expect('"');
    return out;
  }
  Json value() {
    Json v;
    ws();
    if (i >= t.size()) fail();
    if (t[i] == '{') {
      v.type = Json::OBJ;
      i++;
      if (peek('}')) { i++; return v; }
      for (;;) {
        std::string key = text();
        expect(':');
        v.o[key] = value();
        if (peek(',')) { i++; continue; }
        expect('}');
        return v;
      }
    }
    if (t[i] == '[') {
      v.type = Json::ARR;
      i++;
      if (peek(']')) { i++; return v; }
      for (;;) {
        v.a.push_back(value());
        if (peek(',')) { i++; continue; }
        expect(']');
        return v;
      }
    }
    if (t[i] == '"') { v.type = Json::STR; v.s = text(); return v; }
    if (t.compare(i, 4, "true") == 0) { v.type = Json::BOOL; v.b = true; i += 4; return v; }
    if (t.compare(i, 5, "false") == 0) { v.type = Json::BOOL; i += 5; return v; }
    char *end = nullptr;
    v.type = Json::NUM;
    v.n = std::strtod(t.c_str() + i, &end);
    if (end == t.c_str() + i) fail();
    i = (size_t)(end - t.c_str());
    return v;
  }
};

static std::string join(const std::vector<std::string> &items) {
  std::string out;
  for (size_t i = 0; i < items.size(); i++) out += (i ? "," : "") + items[i];
  return "[" + out + "]";
}

static int failures = 0, passes = 0;

static void check(const char *name, bool ok) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  ok ? passes++ : failures++;
}

int main(int argc, char **argv) {
  const char *path = argc > 1 ? argv[1] : "rules_cases.json";
  std::ifstream file(path);
  if (!file) {
    std::printf("FAIL: cannot open %s\n", path);
    return 2;
  }
  std::stringstream buffer;
  buffer << file.rdbuf();
  const std::string text = buffer.str();
  Parser parser(text);
  Json root = parser.value();

  for (const Json &c : root.o["cases"].a) {
    const Json &rj = c.o.at("reading");
    const Json &cj = c.o.at("config");

    Config cfg = configDefaults();
    cfg.rxMlHr = (uint16_t)cj.num("rxMlHr", cfg.rxMlHr);
    cfg.devPct = (uint16_t)cj.num("devPct", cfg.devPct);
    cfg.lowPct = (uint16_t)cj.num("lowPct", cfg.lowPct);
    cfg.volumeMl = (uint16_t)cj.num("volumeMl", cfg.volumeMl);

    Reading r = {};
    r.bottlePercentRemaining = rj.num("bottlePercentRemaining", 0);  // severity.js: ?? 0
    r.bottleEmpty = rj.flag("bottleEmpty");
    r.bottlePresent = !rj.has("bottlePresent") || rj.flag("bottlePresent");  // missing = true, like the struct default
    r.flowRateMlPerHr = rj.num("flowRateMlPerHr", 0);                // severity.js: ?? 0
    r.hasHeartRate = rj.has("heartRate");
    r.heartRate = rj.num("heartRate", 0);
    r.rhythmIrregular = rj.str("rhythm") == "irregular";
    r.hrOutOfRange = rj.flag("hrOutOfRange");
    r.hasHrLow = rj.has("hrLow");
    r.unresponsive = rj.flag("unresponsive");
    // Same order as serviceAlarmEngine(): earlier samples, then this reading, then the rules.
    const uint32_t nowMs = (uint32_t)c.num("nowMs", 0);
    r.flowingAtMs = (uint32_t)c.num("flowingAtMs", 0);
    if (c.has("history")) {
      for (const Json &h : c.o.at("history").a) {
        r.flowingAtMs = noteFlowing(r.flowingAtMs, h.num("flowRateMlPerHr", 0), h.flag("bottleEmpty"), (uint32_t)h.num("t", 0));
      }
    }
    r.flowingAtMs = noteFlowing(r.flowingAtMs, r.flowRateMlPerHr, r.bottleEmpty, nowMs);

    AlarmSet got = evaluate(r, cfg, nowMs);

    std::vector<std::string> gotNames, wantNames;
    for (uint8_t i = 0; i < got.count; i++) gotNames.push_back(alarmKindName(got.kinds[i]));
    for (const Json &k : c.o.at("expected").a) wantNames.push_back(k.s);

    bool ok = gotNames == wantNames;
    check(c.str("name").c_str(), ok);
    if (!ok) std::printf("      expected %s, got %s\n", join(wantNames).c_str(), join(gotNames).c_str());
  }

  // Empty detection: the drift floor and the debounce.
  check("empty limit: 100 mL bottle uses the 7 g drift floor, not 5 mL",
        std::abs(emptyLimitMl(100, 5, 1.005) - 7.0 / 1.005) < 1e-9);
  check("empty limit: 500 mL bottle keeps the 5 percent rule", std::abs(emptyLimitMl(500, 5, 1.005) - 25.0) < 1e-9);
  {
    EmptyDetector e;
    bool early = false;
    for (int i = 0; i < EMPTY_DEBOUNCE_SAMPLES - 1; i++) early = early || e.update(true);
    check("empty: no alarm before the debounce completes", !early && !e.empty);
    check("empty: alarm on the Nth consecutive sample", e.update(true));
    bool dropped = false;
    for (int i = 0; i < EMPTY_DEBOUNCE_SAMPLES - 1; i++) dropped = dropped || !e.update(false);
    check("empty: stays on until the debounce completes", !dropped);
    check("empty: clears on the Nth consecutive sample", !e.update(false));
  }
  {
    EmptyDetector e;
    for (int i = 0; i < 200; i++) e.update(i % 10 != 9);
    check("empty: one noise spike every 10 samples never completes the debounce", !e.empty);
    e.update(true);
    e.reset();
    check("empty: reset clears the state and the count", !e.empty && e.run == 0);
  }

  // Direct checks that have no place in the shared case list.
  Config d = configDefaults();
  check("defaults match v3: no order, tolerance 30, low 10, bottle 100, capacity from calibration",
        d.rxMlHr == 0 && d.devPct == 30 && d.lowPct == 10 && d.volumeMl == 100 && !d.volumeSet);

  struct Limit { ConfigField f; int32_t lo, hi; const char *name; };
  const Limit limits[] = {{CF_RX, 0, 999, "rate"}, {CF_DEV, 5, 80, "tolerance"}, {CF_LOW, 1, 50, "low volume"},
                          {CF_VOLUME, 50, 5000, "bottle"}};
  for (const Limit &l : limits) {
    Config before = configDefaults();
    uint16_t old = configGet(before, l.f);
    bool rejected = !configSet(before, l.f, l.lo - 1) && !configSet(before, l.f, l.hi + 1) && configGet(before, l.f) == old;
    bool accepted = configSet(before, l.f, l.lo) && configGet(before, l.f) == l.lo && configSet(before, l.f, l.hi) &&
                    configGet(before, l.f) == l.hi;
    std::string name = std::string("limits for ") + l.name + ": out of range keeps the old value, edges accepted";
    check(name.c_str(), rejected && accepted);
  }

  // millis() rolls over after about 49.7 days; the grace must survive it.
  Reading wrap = {};
  wrap.bottlePercentRemaining = 50;
  wrap.flowingAtMs = 0xFFFFFFF0u;
  check("grace across millis() rollover, still inside", !evaluate(wrap, d, 1000).has(ALARM_FLOW_STOPPED));
  check("grace across millis() rollover, expired", evaluate(wrap, d, 60000).has(ALARM_FLOW_STOPPED));

  check("Reading defaults to a bottle present, so older cases keep their meaning", Reading{}.bottlePresent);
  check("noteFlowing moves only while flowing or empty",
        noteFlowing(5, 1, false, 9) == 5 && noteFlowing(5, 1.5, false, 9) == 9 && noteFlowing(5, 0, true, 9) == 9);

  std::printf("\n%d passed, %d failed: %s\n", passes, failures, failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
