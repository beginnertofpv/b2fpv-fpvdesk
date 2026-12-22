// SPDX-License-Identifier: GPL-2.0-only
#include "spectrum_log.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace fpvdesk {

void SpectrumLog::feed(double t, double first_mhz, double bin_mhz, const std::vector<float> &db) {
  if (db.empty() || bin_mhz <= 0) return;
  if (db.size() != _now.size() || std::fabs(first_mhz - _first) > 1e-6 || std::fabs(bin_mhz - _bin) > 1e-9) {
    const uint64_t v = _version;
    reset();
    _version = v + 1;
    _first = first_mhz;
    _bin = bin_mhz;
    _peak.assign(db.size(), NAN);
  }
  _now = db;
  for (size_t i = 0; i < db.size(); i++)
    if (!std::isnan(db[i]) && !(_peak[i] >= db[i])) _peak[i] = db[i];
  if (t - _row_t < kRowEvery) return;
  _row_t = t;
  _rows.push_back(db);
  if (_rows.size() > size_t(kRows)) _rows.erase(_rows.begin());
  _version++;
}

float SpectrumLog::at(const std::vector<float> &v, double mhz) const {
  if (_bin <= 0) return NAN;
  const long i = std::lround((mhz - _first) / _bin);
  return i < 0 || i >= long(v.size()) ? NAN : v[size_t(i)];
}

float SpectrumLog::busy_db(double mhz, double half_mhz, double seconds) const {
  if (_bin <= 0 || _rows.empty()) return NAN;
  // (the part of the channel inside the span: its edge channels reach past it)
  const long i0 = std::max(0l, std::lround((mhz - half_mhz - _first) / _bin));
  const long i1 = std::min(long(_now.size()) - 1, std::lround((mhz + half_mhz - _first) / _bin));
  if (i1 - i0 < 3) return NAN;
  const int n = std::min(rows(), std::max(1, int(std::lround(seconds / kRowEvery))));
  float most = NAN;
  for (int r = 0; r < n; r++) {
    const auto &v = row(r);
    float a = -1e9f, b = -1e9f, c = -1e9f;  // the three loudest
    bool whole = true;
    for (long i = i0; i <= i1 && whole; i++) {
      const float x = v[size_t(i)];
      if (std::isnan(x)) whole = false;
      else if (x > a) c = b, b = a, a = x;
      else if (x > b) c = b, b = x;
      else if (x > c) c = x;
    }
    if (whole && !(most >= c)) most = c;
  }
  return most;
}

std::vector<PlanChannel> quietest(const std::vector<PlanChannel> &from, const SpectrumLog &log) {
  std::vector<std::pair<float, PlanChannel>> v;
  for (const auto &c : from) {
    if (std::isnan(c.busy)) continue;
    bool twin = false;
    for (const auto &x : v) twin |= x.second.mhz == c.mhz;
    if (twin) continue;
    const float beside = log.busy_db(c.mhz, 20);
    v.push_back({std::max(c.busy, std::isnan(beside) ? 0.f : beside - 15), c});
  }
  std::stable_sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  std::vector<PlanChannel> out;
  for (auto &x : v) out.push_back(x.second);
  return out;
}

namespace {
int mix_distance(const std::vector<const PlanChannel *> &s) {
  int d = 1000;
  for (const auto *a : s)
    for (const auto *b : s) {
      if (a == b) continue;
      const int m = 2 * a->mhz - b->mhz;
      for (const auto *c : s)
        if (c != a && c != b) d = std::min(d, std::abs(m - c->mhz));
    }
  return d;
}
}  // namespace

Plan plan_group(const std::vector<PlanChannel> &from, int n) {
  constexpr int kMinSpacing = 25;
  std::vector<PlanChannel> c;
  for (const auto &x : from) {
    bool twin = std::isnan(x.busy);
    for (const auto &y : c) twin |= y.mhz == x.mhz;
    if (!twin) c.push_back(x);
  }
  std::sort(c.begin(), c.end(), [](const auto &a, const auto &b) { return a.mhz < b.mhz; });
  Plan best;
  float best_score = -1e9f;
  std::vector<const PlanChannel *> s;
  auto consider = [&] {
    int gap = 1000;
    float busy = 0;
    bool on_busy = false;
    for (size_t i = 0; i < s.size(); i++) {
      if (i) gap = std::min(gap, s[i]->mhz - s[i - 1]->mhz);
      busy += std::max(0.f, s[i]->busy - kClearDb);
      on_busy |= air_of(s[i]->busy) == Air::Busy;
    }
    const int imd = mix_distance(s);
    // room between them up to 60 MHz, mixes up to 15 MHz off, and quiet air before both
    const float score = float(std::min(gap, 60)) + 2 * float(std::min(imd, 15)) - 4 * busy;
    if (score <= best_score) return;
    best_score = score;
    best = Plan{};
    for (const auto *x : s) best.channels.push_back(*x);
    best.spacing = gap;
    best.imd = imd;
    best.on_busy = on_busy;
  };
  auto pick = [&](auto &&self, size_t i) -> void {
    if (int(s.size()) == n) return consider();
    for (; i < c.size(); i++) {
      if (!s.empty() && c[i].mhz - s.back()->mhz < kMinSpacing) continue;
      // no room left above for the rest
      if (c[i].mhz + kMinSpacing * (n - int(s.size()) - 1) > c.back().mhz) break;
      s.push_back(&c[i]);
      self(self, i + 1);
      s.pop_back();
    }
  };
  if (n >= 1) pick(pick, 0);
  return best;
}

}  // namespace fpvdesk
