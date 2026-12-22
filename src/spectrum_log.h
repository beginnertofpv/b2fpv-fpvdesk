// fpvDESK: what the spectrum page keeps beside the radio's own band picture: the peaks held, the last minute (the
// waterfall), how busy each channel has been, and which channels to pick from that, for one pilot or a group.
// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace fpvdesk {

class SpectrumLog {
public:
  static constexpr double kRowEvery = 0.5;  // s of a waterfall row
  static constexpr int kRows = 120;         // a minute

  // The band picture as polled: dB over the noise floor from first_mhz every bin_mhz, NaN where nothing is seen yet.
  // Another span or bin starts afresh.
  void feed(double t, double first_mhz, double bin_mhz, const std::vector<float> &db);
  void reset() { *this = SpectrumLog{}; }
  void clear_peaks() { _peak = _now; }

  double first_mhz() const { return _first; }
  double bin_mhz() const { return _bin; }
  size_t bins() const { return _now.size(); }
  const std::vector<float> &now() const { return _now; }
  const std::vector<float> &peak() const { return _peak; }
  // rows, the newest first; each bins() long
  int rows() const { return int(_rows.size()); }
  const std::vector<float> &row(int i) const { return _rows[_rows.size() - 1 - i]; }
  uint64_t version() const { return _version; }  // rises with each row

  float at(const std::vector<float> &v, double mhz) const;  // NaN outside
  // How strong the air has been within +-half_mhz of mhz over the last `seconds` (dB over noise): the loudest moment,
  // each moment by its third loudest bin (a lone spike is no transmitter). NaN: not all seen yet.
  float busy_db(double mhz, double half_mhz = 8, double seconds = 10) const;

private:
  double _first = 0, _bin = 0, _row_t = -1e9;
  std::vector<float> _now, _peak;
  std::vector<std::vector<float>> _rows;  // oldest first
  uint64_t _version = 0;
};

// How a channel stands
enum class Air { Unknown, Clear, Some, Busy };
constexpr float kClearDb = 8, kBusyDb = 18;
inline Air air_of(float db) {
  return !(db == db) ? Air::Unknown : db < kClearDb ? Air::Clear : db < kBusyDb ? Air::Some : Air::Busy;
}

struct PlanChannel {
  std::string name;
  int mhz = 0;
  float busy = 0;  // busy_db()
};

// The channels from the quietest, one per frequency. What is on the air beside a channel counts too, 15 dB down.
std::vector<PlanChannel> quietest(const std::vector<PlanChannel> &from, const SpectrumLog &log);

struct Plan {
  std::vector<PlanChannel> channels;  // by frequency; empty: no set fits
  int spacing = 0;     // MHz between the closest two
  int imd = 0;         // MHz from the nearest third-order mix (2*f1 - f2) of two of them to another's channel
  bool on_busy = false;  // the air left no better: a channel of it is in use
};
// n channels to fly together: apart from each other, off each other's mixes and off what is on the air now.
Plan plan_group(const std::vector<PlanChannel> &from, int n);

}  // namespace fpvdesk
