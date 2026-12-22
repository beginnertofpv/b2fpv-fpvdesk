// g++ -std=c++20 -O2 -Isrc tests/spectrum_log_test.cpp src/spectrum_log.cpp -o /tmp/slt && /tmp/slt
#include "spectrum_log.h"
#include <chrono>
#include <cmath>
#include <cstdio>
using namespace fpvdesk;
int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); bad++; } } while (0)
std::vector<float> air(std::vector<std::pair<double, float>> tx) {
  std::vector<float> v;
  for (double f = 5635; f <= 5955; f += .5) {
    float d = 2 + float(std::fmod(f * 7, 3));
    for (auto [m, s] : tx) d = std::max(d, float(s - std::pow((f - m) / 5, 2) * 8));
    v.push_back(d);
  }
  return v;
}
int main() {
  const std::vector<std::pair<const char *, int>> R = {{"R1", 5658}, {"R2", 5695}, {"R3", 5732}, {"R4", 5769}, {"R5", 5806}, {"R6", 5843}, {"R7", 5880}, {"R8", 5917}};
  std::vector<std::pair<const char *, int>> all = R;
  for (auto x : std::vector<std::pair<const char *, int>>{{"F1",5740},{"F2",5760},{"F3",5780},{"F4",5800},{"F5",5820},{"F6",5840},{"F7",5860},{"F8",5880},
      {"A1",5865},{"A2",5845},{"A3",5825},{"A4",5805},{"A5",5785},{"A6",5765},{"A7",5745},{"A8",5725},{"B1",5733},{"B2",5752},{"B3",5771},{"B4",5790},
      {"B5",5809},{"B6",5828},{"B7",5847},{"B8",5866},{"E1",5705},{"E2",5685},{"E3",5665},{"E5",5885},{"E6",5905}}) all.push_back(x);
  SpectrumLog l;
  auto chans = [&](const auto &from) { std::vector<PlanChannel> v; for (auto [n, m] : from) v.push_back({n, m, l.busy_db(m)}); return v; };
  CHECK(std::isnan(l.busy_db(5800)));
  CHECK(quietest(chans(R), l).empty() && plan_group(chans(R), 2).channels.empty());
  for (int i = 0; i < 300; i++) l.feed(i * .5, 5635, .5, air({{5769, 40}}));
  CHECK(l.rows() == SpectrumLog::kRows);
  CHECK(air_of(l.busy_db(5769)) == Air::Busy && air_of(l.busy_db(5658)) == Air::Clear && air_of(l.busy_db(5880)) == Air::Clear);
  CHECK(air_of(l.busy_db(5945)) == Air::Clear);
  const auto q = quietest(chans(R), l);
  CHECK(q.size() == 8 && q.back().name == "R4");
  // gone: clear again after 10 s, the peak held until cleared
  for (int i = 0; i < 30; i++) l.feed(200 + i * .5, 5635, .5, air({}));
  CHECK(air_of(l.busy_db(5769)) == Air::Clear);
  CHECK(l.at(l.peak(), 5769) > 35 && l.at(l.now(), 5769) < 8);
  l.clear_peaks();
  CHECK(l.at(l.peak(), 5769) < 8);
  // a lone spike is no transmitter
  auto s = air({}); s[270] = 50; l.feed(300, 5635, .5, s);
  CHECK(air_of(l.busy_db(5770)) != Air::Busy);
  auto show = [&](const char *t, const Plan &p, double ms) { std::printf("%-18s", t); for (auto &c : p.channels) std::printf(" %s(%d)", c.name.c_str(), c.mhz); std::printf("  gap %d imd %d busy %d  %.0f ms\n", p.spacing, p.imd, p.on_busy, ms); };
  for (int k = 0; k < 2; k++) {
    l.reset();
    for (int i = 0; i < 20; i++) l.feed(i * .5, 5635, .5, k ? air({{5769, 40}}) : air({}));
    for (int n = 1; n <= 6; n++) for (int b = 0; b < 2; b++) {
      const auto c = b ? chans(R) : chans(all);
      const auto t0 = std::chrono::steady_clock::now();
      const Plan p = plan_group(c, n);
      char t[40]; std::snprintf(t, 40, "%s n=%d %s", k ? "R4 on" : "quiet", n, b ? "race" : "all");
      show(t, p, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
      CHECK(int(p.channels.size()) == n && !p.on_busy);
      for (auto &x : p.channels) CHECK(std::abs(x.mhz - 5769) > 10 || !k);
    }
  }
  // the span with a part unseen
  l.reset(); auto h = air({}); for (int i = 0; i < 200; i++) h[i] = NAN; l.feed(0, 5635, .5, h);
  CHECK(std::isnan(l.busy_db(5658)) && !std::isnan(l.busy_db(5880)));
  l.feed(1, 5340, .5, air({})); CHECK(l.rows() == 1);
  std::puts(bad ? "FAILED" : "all passed");
  return bad;
}
