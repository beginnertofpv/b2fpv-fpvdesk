<p align="center"><img src="assets/icon.png" width="128" alt="fpvDESK icon"></p>

# fpvDESK by B2FPV

**Watch your FPV video on your computer. No goggles, no video receiver.** Plug a cheap RTL8812BU USB Wi-Fi
adapter into a Mac or a Windows PC and fpvDESK turns it into a 5.8 GHz receiver for **analog** video (NTSC/PAL, in
colour). It has a channel scanner and a spectrum analyser that shows what's on
the air.

Made by [Beginner to FPV](https://b2fpv.com). Quick-start page on our site: **[b2fpv.com/pages/fpvdesk](https://b2fpv.com/pages/fpvdesk)**. The receiver inside, the bit that does the actual radio magic, is
[fpvDROID](https://github.com/Auburn/fpvDROID) by Auburn, its analog half. fpvDESK is **analog only**: HDZero is
not in it. Windows USB fixes come from
[Play RX](https://github.com/scerstt/PlayRX).

> **Early days.** Tested so far: a MacBook Air (Apple Silicon) with an RTL8812BU adapter, solid analog colour
> at 60 fields a second with no dropouts. Windows and the web version build fine but haven't had many testers
> yet. Try it and [open an issue](../../issues) with which computer you have and whether you got a picture.
> Attach `fpvdesk.log` (Radio tab → *Open the log folder*).

## Get it

The apps are under **[Releases](../../releases)**. The web version runs right in your browser:
**[beginnertofpv.github.io/b2fpv-fpvdesk](https://beginnertofpv.github.io/b2fpv-fpvdesk/)**.

| | Mac | Windows | Web |
|---|---|---|---|
| What | `fpvDESK-mac.zip` | `fpvDESK-windows-x64.zip` | [open it](https://beginnertofpv.github.io/b2fpv-fpvdesk/) |
| Runs on | macOS 12+, Apple Silicon or Intel | Windows 10 / 11, 64-bit | Chrome or Edge on a computer |
| Video | Analog | Analog | Analog |
| Install | Unzip, drag **fpvDESK** into Applications | Unzip, run **fpvDESK.exe** | nothing |
| First launch | macOS blocks it: System Settings → Privacy & Security → **Open Anyway** | "Unknown publisher": **More info** → **Run anyway** | click **Connect**, pick the adapter |
| One-time setup | none | WinUSB driver ([below](#windows-first-time-only)) | on Windows, the same WinUSB driver |

Neither one is signed with a paid Apple or Microsoft certificate yet, hence the warnings.

## What you need

- An **RTL8812BU** USB 3 Wi-Fi adapter, about $20. Ones that work: the TP-Link Archer T4U v3 (USB ID
  `2357:0115`) and adapters with Realtek's own ID `0bda:b812` (Comfast, Cudy). The Archer T3U and T3U Plus
  should work too (`2357:012d`, `2357:0138`) but haven't been tried. The RTL8812**AU** (T4U v1/v2) and Wi-Fi 6
  adapters **don't** work.
- A **USB 3** port, straight into the computer if you can. USB 2 doesn't have the speed for video, and some hubs
  only do USB 2. On a Mac with only USB-C, a plain USB-C to USB-A adapter is fine.
- Something to watch: a quad or any 5.8 GHz **analog** video transmitter. Digital systems (HDZero, DJI, Walksnail)
  show up on the spectrum but can't be watched.

## Windows: first time only

Windows treats the adapter as a Wi-Fi card. fpvDESK needs it on the generic WinUSB driver:

1. Plug in the adapter.
2. Download and run [Zadig](https://zadig.akeo.ie/).
3. **Options → List All Devices**, pick the adapter (USB ID `2357 0115` or `0BDA B812`).
4. Make sure the driver on the right of the green arrow says **WinUSB**, then click **Replace Driver**.
5. Unplug the adapter and plug it back in.

It then stops working as Wi-Fi on that PC. To undo it: Device Manager → the adapter → Uninstall device (tick
"delete the driver"), and replug.

## Your first picture

1. **Plug in the adapter** (USB 3, straight into the computer).
2. **Windows only, once:** give it the WinUSB driver ([below](#windows-first-time-only)). Macs need nothing.
3. **Open fpvDESK** (or the web version, then click **Connect**). Give it a few seconds: it switches the adapter
   to USB 3 and starts the radio.
4. **Power up your quad** (or any video transmitter) somewhere near the computer.
5. **Hit Scan** (or press **S**). It checks every analog channel and jumps to what it finds.
   Already know your channel? Just click it.
6. **Not finding it?** Open the **Spectrum** tab. Your VTX shows up as a tall spike: click it to watch it.

## Using it

1. Plug in the adapter and open fpvDESK. It switches the adapter to USB 3 and starts the radio, which takes a few
   seconds. The line under **B2FPV FPVDESK** tells you what's going on.
2. **Channel**: pick a band and a channel, or hit **Scan**. On the very first run it scans by
   itself.
3. **Spectrum**: a live sweep of the band, with DJI, HDZero and Wi-Fi labelled. Click an analog signal to
   watch it.
4. **Picture**: 4:3 or 16:9, Fit / Stretch / Crop, size, comb filter, smooth lines, low latency.
5. **Radio**: gain, one antenna or both, tuning options, the adapter's state and the log folder.

| Key | What it does |
|---|---|
| Tab or M | Hide or show the panel |
| F / Esc | Full screen on / off |
| Left / Right | Previous / next channel |
| Up / Down | Previous / next band |
| 1-8 | Channel 1-8 of the band |
| S | Scan |
| I | Status pill on/off |

## When something's off

- **No picture, or "Starting..." over and over** (the log says *stream keeps failing* or *banks lost in a
  row*): **try the computer's other USB port**. Ports aren't all equal: on the MacBook Air we tested, one USB-C
  port drops the stream instantly and the other runs perfectly.
- **"The adapter is on USB 2"**: video needs USB 3. Try another port, cable or hub, then unplug and replug.
- **"Could not start the adapter"** on Windows: it doesn't have the WinUSB driver yet (above), or Zadig put it on
  the wrong device. Open Zadig again and check that the adapter's USB ID shows **WinUSB**, then replug it.
- **No picture**: hit Scan, or check the Spectrum tab to see if anything is actually transmitting there.
- **"Signal too strong"** (or tear lines jumping through the picture with the quad close by): the VTX is
  swamping the adapter even at its lowest gain. Move the quad a few feet away, point it away from the adapter, or
  set the VTX to its lowest power (25 mW or pit mode) for bench testing.
- **The picture rolls, tears or breaks up**: try another USB 3 port, close heavy programs (games, video
  editors), and don't park the quad right on top of the adapter: a VTX inches away can swamp it. A few feet is
  plenty.
- **DJI and Walksnail** show up on the spectrum but can't be decoded, and neither can fpvDROID.
- The log and settings live in `~/Library/Application Support/fpvDESK` (Mac) or `%APPDATA%\B2FPV\fpvDESK`
  (Windows).

## Building it yourself

**Mac**, with nothing but Apple's command line tools (no Homebrew, no admin password): download this project
(green **Code** button → **Download ZIP**), unzip it and double-click **Build fpvDESK.command**, or run
`./build-mac.sh`. It builds in `~/fpvDESK`, puts the app in your Applications folder and leaves
`fpvDESK-mac.zip` beside the command file. **Adapter tests.command** runs short stream tests and writes
`~/fpvDESK/diag.log`.

**Windows**, cross-compiled on Linux (Ubuntu 24.04):

```
sudo apt install g++-mingw-w64-x86-64-posix cmake ninja-build pkg-config git zip
scripts/build-windows.sh        # -> dist/fpvDESK-windows-x64.zip
```

**Web**: `scripts/build-web.sh` (needs Emscripten 4.0.12 and `binutils-mipsel-linux-gnu`) builds fpvDROID's
browser receiver and gives it the B2FPV look (`scripts/brand_web.py`, `web/b2fpv.css`) in `dist/web`. GitHub
builds it and puts it on GitHub Pages whenever the web parts change (**Actions** → **Web version**).

GitHub builds both apps on every release: **Actions** → **Build fpvDESK** → **Run workflow**, with a version such as
`v0.2.1` to publish it.

### How it's put together

- `CMakeLists.txt` builds fpvDROID's `native/dsp`, `native/radio` and wifi-sdr/devourer from the `fpvDROID/`
  checkout (pinned in `build-mac.sh` and `scripts/build-windows.sh`), plus the window: `src/`, GLFW and Dear
  ImGui over OpenGL.
- `fw/` holds the adapter's on-chip programs, prebuilt from wifi-sdr's MIPS sources at that pin, so no MIPS
  toolchain is needed.
- `cmake/libusb/` builds libusb from fpvDROID's copy, on Windows with Play RX's RAW_IO patch
  (`patches/libusb-0001-winusb-raw-io.patch`). GLFW is built from source too. The Mac app and the Windows `.exe`
  need nothing outside the operating system.
- fpvDROID's `thread_placement.cpp` is Linux-first. The build makes a copy whose two Linux-only calls go to
  `src/fpvdesk_port.h` (QoS classes on a Mac, thread priorities on Windows).
- The chip's in-place stall fix (fpvDROID's `WSDR_WEDGE_US`, armed only on Android there) is on from the start
  here. On a MacBook Air it took the stream from a few blocks at a time to full rate.
- The fonts (Bebas Neue, Barlow Condensed) are built into the program (`cmake/embed.cmake`).
- Analog only: the build leaves out fpvDROID's HDZero decoder (`dsp/hdz`, `radio_hdz.cpp`, `hdz_watch.cpp`,
  `hdz_scan.cpp`, `osd_draw.cpp`). `src/no_hdzero.cpp` stands in for the few pieces the radio links to.

## License

GPL-2.0 ([LICENSE](LICENSE)), as fpvDROID and wifi-sdr are. Dear ImGui and nlohmann/json are MIT. Bebas Neue and Barlow Condensed are under the SIL Open Font License (`assets/fonts/`).
