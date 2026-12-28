// SPDX-License-Identifier: GPL-2.0-only
#include "settings.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "instance.h"
#include "json.hpp"

namespace fpvdesk {
using nlohmann::json;
namespace fs = std::filesystem;

std::string Settings::dir() {
#ifdef _WIN32
  // the wide one: the plain getenv gives the PC's old 8-bit letters, and a name like José in it made path throw,
  // before there was a window to say so
  const wchar_t *appdata = _wgetenv(L"APPDATA");
  const fs::path d = fs::path(appdata ? appdata : L".") / "B2FPV" / "fpvDESK";
#else
  const char *home = std::getenv("HOME");
  const fs::path h = home ? home : ".";
#ifdef __APPLE__
  const fs::path d = h / "Library" / "Application Support" / "fpvDESK";
#else
  const fs::path d = h / ".config" / "fpvdesk";
#endif
#endif
  std::error_code ec;
  fs::create_directories(d, ec);
  const std::u8string u = d.u8string();  // UTF-8 everywhere: open files with fs::u8path
  return std::string(u.begin(), u.end());
}

// window 1: settings.json; another window (instance.h): settings-2.json ...
std::string Settings::file_name() {
  return window_number() == 1 ? "settings.json" : "settings-" + std::to_string(window_number()) + ".json";
}

template <class T> static void get(const json &j, const char *k, T &v) {
  if (auto it = j.find(k); it != j.end()) try { v = it->get<T>(); } catch (...) {}
}

void Settings::load() {
  obs_port = 8095 + window_number() - 1;  // each window its own, unless its settings say
  std::ifstream f(fs::u8path(dir() + "/" + file_name()));
  if (!f) return;
  json j;
  try { f >> j; } catch (...) { return; }
  get(j, "hdzero", hdzero);
  hdzero = false;  // analog only
  std::string b;
  get(j, "band", b);
  if (b.size() == 1 && std::string("RFABEL").find(b[0]) != std::string::npos) band = b[0];
  get(j, "channel_mhz", channel_mhz);
  get(j, "wide", wide);
  int fi = int(fit);
  get(j, "fit", fi);
  fit = Fit(std::clamp(fi, 0, 2));
  get(j, "scale", scale);
  scale = std::clamp(scale, 0.5f, 1.5f);
  get(j, "stats", stats);
  get(j, "comb", comb);
  get(j, "smooth_lines", smooth_lines);
  get(j, "low_latency", low_latency);
  get(j, "sharp_osd", sharp_osd);
  get(j, "hd", hd);
  get(j, "hold_torn", hold_torn);
  get(j, "auto_levels", auto_levels);
  get(j, "noise_filter", noise_filter);
  get(j, "brightness", brightness);
  get(j, "contrast", contrast);
  get(j, "saturation", saturation);
  get(j, "mono", mono);
  get(j, "alarm", alarm);
  get(j, "auto_record", auto_record);
  get(j, "rate_hold", rate_hold);
  get(j, "obs", obs);
  get(j, "obs_lan", obs_lan);
  get(j, "obs_port", obs_port);
  get(j, "osd", osd);
  get(j, "rate40", rate40);
  get(j, "auto20", auto20);
  get(j, "sp_waterfall", sp_waterfall);
  get(j, "sp_peak", sp_peak);
  get(j, "sp_bars", sp_bars);
  get(j, "sp_group", sp_group);
  sp_group = std::clamp(sp_group, 2, 6);
  get(j, "sp_raceband", sp_raceband);
  get(j, "diversity", diversity);
  diversity = std::clamp(diversity, 0, 2);
  get(j, "offset_tune", offset_tune);
  get(j, "blind_spot_repair", blind_spot_repair);
  get(j, "gain_auto", gain_auto);
  get(j, "gain_db", gain_db);
  gain_db = std::clamp(gain_db, 0.f, 45.f);
  int m = int(marks);
  get(j, "marks", m);
  marks = SpecMarks(std::clamp(m, 0, 2));
  get(j, "dji_model", dji_model);
}

void Settings::save() const {
  json j = {{"hdzero", hdzero}, {"band", std::string(1, band)}, {"channel_mhz", channel_mhz}, {"wide", wide},
            {"fit", int(fit)}, {"scale", scale}, {"stats", stats}, {"comb", comb}, {"smooth_lines", smooth_lines},
            {"low_latency", low_latency}, {"sharp_osd", sharp_osd}, {"hd", hd}, {"hold_torn", hold_torn}, {"auto_levels", auto_levels}, {"noise_filter", noise_filter},
            {"brightness", brightness}, {"contrast", contrast}, {"saturation", saturation}, {"mono", mono},
            {"alarm", alarm}, {"auto_record", auto_record}, {"rate_hold", rate_hold}, {"obs", obs}, {"obs_lan", obs_lan}, {"obs_port", obs_port}, {"osd", osd}, {"rate40", rate40}, {"auto20", auto20}, {"sp_waterfall", sp_waterfall}, {"sp_peak", sp_peak}, {"sp_bars", sp_bars}, {"sp_group", sp_group}, {"sp_raceband", sp_raceband}, {"diversity", diversity},
            {"offset_tune", offset_tune}, {"blind_spot_repair", blind_spot_repair}, {"gain_auto", gain_auto},
            {"gain_db", gain_db}, {"marks", int(marks)}, {"dji_model", dji_model}};
  const std::string p = dir() + "/" + file_name();
  std::ofstream f(fs::u8path(p + ".tmp"));
  f << j.dump(2);
  f.close();
  std::error_code ec;
  fs::rename(fs::u8path(p + ".tmp"), fs::u8path(p), ec);
}

}  // namespace fpvdesk
