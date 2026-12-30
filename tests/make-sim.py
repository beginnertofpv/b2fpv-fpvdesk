#!/usr/bin/env python3
"""fpvDESK's test build: fpvDROID's simulated adapter, made cheap enough that the app is what gets timed (each block of
the recording is prepared once and then played again), and its signal generator with an OSD character over HDZero.
    tests/make-sim.py fpvDROID build/sim        SPDX-License-Identifier: GPL-2.0-only"""
import pathlib, shutil, sys

engine, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)


def swap(text, old, new):
    if text.count(old) != 1:
        sys.exit(f"fpvDROID changed, update tests/make-sim.py: {old!r}")
    return text.replace(old, new)


s = (engine / "native/tools/sim_receiver.cpp").read_text()
move = "    const double move = g_sim->rec_centre - m.centre_hz;\n"
s = swap(s, move, """    static std::vector<std::vector<uint8_t>> cache; static uint64_t cgen = ~0ull; static size_t at = 0;
    const size_t loop = g_sim->rec.size() / 2 / dec / N;
    if (cgen != m.gen) { cgen = m.gen; cache.clear(); at = 0; }
    if (cache.size() >= loop) { bank = cache[at++ % loop]; } else {
""" + move)
run = "    run_banks++;\n    if (g_sim->drop_every"
s = swap(s, run, "    cache.push_back(bank); t_next = std::chrono::steady_clock::now(); }\n" + run)
(out / "sim_receiver.cpp").write_text(s)
shutil.copy(engine / "desktop/tools/sim_receiver_quick.cpp", out)
g = (engine / "native/tools/kp_gen.cpp").read_text()
g = swap(g, "  kp::hdztx::Options o;\n", "  kp::hdztx::Options o;\n  o.osd_char = 65;\n")
(out / "kp_gen.cpp").write_text(g)
