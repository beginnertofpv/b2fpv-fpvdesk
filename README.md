# fpvDESK

**An FPV video receiver for your Mac.** Plug a cheap RTL8812BU Wi-Fi adapter into your Mac and watch **analog**
(NTSC/PAL, in colour) and **HDZero** video, with HDZero's OSD, a channel scanner and a 5.8 GHz spectrum analyser.
From Beginner to FPV (B2FPV).

The receiver itself (the radio, the analog and HDZero decoders, the spectrum) is
[fpvDROID](https://github.com/Auburn/fpvDROID)'s, the Android app by Auburn, unchanged. fpvDESK is the Mac app
around it.

> **Status: early test version.** The app builds and runs, finds the adapter, switches it to USB 3 and starts the
> radio. On the first Mac it was tried on (a MacBook Air), the adapter chip's data stream keeps stalling, so no
> picture comes up yet. Other Macs may behave differently. If you try it, please
> [open an issue](../../issues) and say which Mac you have and whether you got a picture. Attach `fpvdesk.log`
> (Radio tab, *Open the log folder*).

## Download

Get **fpvDESK-mac.zip** from [Releases](../../releases). It runs on Apple Silicon and Intel Macs with macOS 12 or
later and needs nothing else installed. Unzip it and drag **fpvDESK** into Applications.

The app isn't signed with an Apple Developer account, so the first time you open it macOS blocks it. Go to
**System Settings → Privacy & Security**, scroll down and click **Open Anyway**. After that it opens normally.

## What you need

- A Mac with macOS 12 or later.
- A USB 3 Wi-Fi adapter with the Realtek **RTL8812BU** chip, the same as fpvDROID uses, such as the Comfast one or
  a TP-Link Archer T4U v3. Plug it into a **USB 3** port.

## Using it

1. Plug in the adapter and open fpvDESK. It switches the adapter to USB 3 and starts the radio, which takes a few
   seconds. The line at the top of the panel says what is happening.
2. **Channel tab**: pick Analog or HDZero, a band and a channel, or press **Scan**. On the very first run, the app
   scans by itself.
3. **Spectrum tab**: a live sweep of the band, with DJI, HDZero and Wi-Fi labelled. Click an analog or HDZero signal
   to watch it.
4. **Picture tab**: 4:3 or 16:9, Fit, Stretch or Crop, size, comb filter, smooth lines, low latency, HDZero OSD.
5. **Radio tab**: gain, one antenna or both, analog tuning options, the adapter's state and the log folder.

| Key | What it does |
|---|---|
| Tab or M | Hide or show the panel |
| F / Esc | Full screen on / off |
| Left / Right | Previous / next channel |
| Up / Down | Previous / next band |
| 1-8 | Channel 1-8 of the band |
| H | Analog / HDZero |
| S | Scan |
| O | HDZero OSD on/off |
| I | Status pill on/off |

## Building it yourself

You need Apple's command line tools and nothing else: no Homebrew and no admin password.

1. Download this project (green **Code** button → **Download ZIP**) and unzip it.
2. Double-click **Build fpvDESK.command**. If macOS says it can't verify it, right-click it and choose **Open**.

It downloads its build tools into a folder of its own, fetches fpvDROID's receiver code, builds in `~/fpvDESK`, puts
the app in your Applications folder, and leaves **fpvDESK-mac.zip** next to the command file, ready to share. From
Terminal it's `./build-mac.sh`.

**Adapter tests.command** runs short stream tests with fpvDROID's command-line receiver and writes
`~/fpvDESK/diag.log`. It's useful when you report a problem.

## How it's put together

- `CMakeLists.txt` builds fpvDROID's `native/dsp`, `native/radio` and wifi-sdr/devourer from the `fpvDROID/`
  checkout, plus the window (`src/`, GLFW and Dear ImGui over OpenGL).
- `fw/` holds the adapter's on-chip programs, prebuilt from wifi-sdr's MIPS sources (fpvDROID commit `cb757c2`), so
  a Mac needs no MIPS toolchain.
- `mac/libusb/` builds libusb from fpvDROID's copy. GLFW is built from source too, so the app depends on nothing
  outside macOS.
- `src/thread_placement_mac.cpp` replaces the radio's one Linux-only file. `src/adapter.cpp` switches the adapter to
  USB 3 in a helper process, because on macOS letting go of the adapter as it drops off the bus can hang.

## License

GPL-2.0 ([LICENSE](LICENSE)), as fpvDROID and wifi-sdr are. Dear ImGui and nlohmann/json are MIT. The HDZero OSD
font is the HDZero goggles' (MIT).
