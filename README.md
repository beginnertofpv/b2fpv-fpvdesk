<p align="center"><img src="assets/icon.png" width="128" alt="fpvDESK icon"></p>

# fpvDESK by B2FPV

**Watch your FPV video on your computer or Android phone. No goggles, no video receiver.** Plug a cheap RTL8812BU USB Wi-Fi
adapter into a Mac, a Windows PC or an Android phone and fpvDESK turns it into a 5.8 GHz receiver for **analog** video (NTSC/PAL, in
colour). It has a channel scanner and a spectrum analyser that shows what's on
the air.

<p align="center"><strong>New here? Just click your device. The download starts by itself. You don't need a GitHub account.</strong></p>

<h3 align="center">
<a href="https://github.com/beginnertofpv/b2fpv-fpvdesk/releases/latest/download/fpvDESK-mac.zip">⬇ Download for Mac</a>
&nbsp;&nbsp;|&nbsp;&nbsp;
<a href="https://github.com/beginnertofpv/b2fpv-fpvdesk/releases/latest/download/fpvDESK-windows-setup.exe">⬇ Download for Windows</a>
&nbsp;&nbsp;|&nbsp;&nbsp;
<a href="https://github.com/beginnertofpv/b2fpv-fpvdesk/releases/download/android-latest/fpvDESK-android.apk">⬇ Download for Android</a>
&nbsp;&nbsp;|&nbsp;&nbsp;
<a href="https://beginnertofpv.github.io/b2fpv-fpvdesk/">Open in your browser</a>
</h3>

![fpvDESK showing a quad's live analog video](docs/fpvdesk-live-macbook.jpg)

Made by [Beginner to FPV](https://b2fpv.com). Quick-start page on our site: **[b2fpv.com/pages/fpvdesk](https://b2fpv.com/pages/fpvdesk)**. The receiver inside, the bit that does the actual radio magic, is
[fpvDROID](https://github.com/Auburn/fpvDROID) by Auburn. The normal Mac and Windows downloads are **analog only**
for now. HDZero is a beta: in the Android app, and in [a test version for computers](#hdzero-on-mac-and-windows-test-version). Windows USB fixes come from
[Play RX](https://github.com/scerstt/PlayRX), which also inspired the picture clean-ups, recording, OBS feed, USB
check and Windows installer. The picture controls, screenshots, signal alarm, auto-record and keep-awake follow
[FPV_Snowcatcher](https://github.com/Astro-Pete/fpv-snowcatcher) by Astro-Pete. All GPL-2.0, like this.

> **Early days.** Tested so far: a MacBook Air (Apple Silicon) with an RTL8812BU adapter, solid analog colour
> at 60 fields a second. Windows and the web version build fine but haven't had many testers
> yet. Try it and [open an issue](../../issues) with which computer you have and whether you got a picture.
> Attach `fpvdesk.log` (Radio tab → *Open the log folder*).

## Get it

The apps are under **[Releases](../../releases)**. The web version runs right in your browser:
**[beginnertofpv.github.io/b2fpv-fpvdesk](https://beginnertofpv.github.io/b2fpv-fpvdesk/)**.

| | Mac | Windows | Web |
|---|---|---|---|
| What | [`fpvDESK-mac.zip`](https://github.com/beginnertofpv/b2fpv-fpvdesk/releases/latest/download/fpvDESK-mac.zip) | [`fpvDESK-windows-setup.exe`](https://github.com/beginnertofpv/b2fpv-fpvdesk/releases/latest/download/fpvDESK-windows-setup.exe) | [open it](https://beginnertofpv.github.io/b2fpv-fpvdesk/) |
| Runs on | macOS 12+, Apple Silicon or Intel | Windows 10 / 11, 64-bit | Chrome or Edge on a computer |
| Video | Analog | Analog | Analog |
| Install | Unzip, drag **fpvDESK** into Applications | Plug in the adapter, run the installer | nothing |
| First launch | macOS blocks it: System Settings → Privacy & Security → **Open Anyway** | "Unknown publisher": **More info** → **Run anyway** | click **Connect**, pick the adapter |
| One-time setup | none | the installer does it ([or by hand](#windows-first-time-only)) | on Windows, the same WinUSB driver |

Neither one is signed with a paid Apple or Microsoft certificate yet, hence the warnings.

## Android

![fpvDESK for Android: the Spectrum page, with sample signals](docs/fpvdesk-android-spectrum.jpg)

> **Brand new, testers wanted.** It builds and passes its checks, but nobody has reported back from a real phone yet.
> If you try it, tell us which phone you have and whether you got a picture.

- **[Download fpvDESK-android.apk](https://github.com/beginnertofpv/b2fpv-fpvdesk/releases/download/android-latest/fpvDESK-android.apk)** on the phone and open it. Android asks whether to allow
  installing from your browser: allow it. If you had the test build from before December 23, 2026, uninstall that first.
- Needs **Android 10 or newer** and a 64-bit phone or tablet whose USB-C port does **USB 3**. Some phones only do
  USB 2, and the app tells you if so.
- Needs a **USB 3** OTG adapter or cable, and the same RTL8812BU Wi-Fi adapter as below.
- Plug in the adapter, allow USB access when asked, then hit **Scan**.
- Watches **analog**, and **HDZero (beta)**. The Spectrum page lists the free channels.
- Recordings go to Movies/fpvDESK.

It is fpvDROID with the B2FPV look and a few extras: the changes are in [`android/`](android), and GitHub builds it
(**Actions** → **Android**).

## HDZero on Mac and Windows: test version

HDZero is back on computers, with the flight controller's OSD, as a **test version**:
**[fpvDESK v0.7.0 test](https://github.com/beginnertofpv/b2fpv-fpvdesk/releases/tag/v0.7.0-test1)**. It has only seen
generated signals so far, not a real HDZero quad, so if you fly HDZero please try it and
[tell us how it goes](../../issues). The normal downloads above stay on the proven analog version until then.
It needs a USB 3 port that keeps up at full speed, which is also why the browser version can't do HDZero.

## What you need

- An **RTL8812BU** USB 3 Wi-Fi adapter, about $20. Ones that work: the TP-Link Archer T4U v3 (USB ID
  `2357:0115`) and adapters with Realtek's own ID `0bda:b812` (Comfast, Cudy). The Archer T3U and T3U Plus
  should work too (`2357:012d`, `2357:0138`) but haven't been tried. The RTL8812**AU** (T4U v1/v2) and Wi-Fi 6
  adapters **don't** work.
- A **USB 3** port, straight into the computer if you can. USB 2 doesn't have the speed for video, and some hubs
  only do USB 2. On a Mac with only USB-C, a plain USB-C to USB-A adapter is fine.
- Something to watch: a quad or any 5.8 GHz **analog** video transmitter. HDZero needs the Android app or the
  [test version](#hdzero-on-mac-and-windows-test-version). DJI and Walksnail show up on the spectrum but can't be watched.

## Windows: first time only

Windows treats the adapter as a Wi-Fi card. fpvDESK needs it on the generic WinUSB driver. **The installer sets
that up for you** if the adapter is plugged in; for another adapter later: Start menu → **fpvDESK - Set up
adapters**. With the plain zip, or if that didn't work, do it by hand:

1. Plug in the adapter.
2. Download and run [Zadig](https://zadig.akeo.ie/).
3. **Options → List All Devices**, pick the adapter (USB ID `2357 0115` or `0BDA B812`).
4. Make sure the driver on the right of the green arrow says **WinUSB**, then click **Replace Driver**.
5. Unplug the adapter and plug it back in.

It then stops working as Wi-Fi on that PC. To undo it: Device Manager → the adapter → Uninstall device (tick
"delete the driver"), and replug.

## Your first picture

1. **Plug in the adapter** (USB 3, straight into the computer).
2. **Windows only, once:** the adapter needs the WinUSB driver, which the installer sets up ([by hand](#windows-first-time-only)). Macs need nothing.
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
3. **Spectrum**: what is on the air, live. LED bars or a line, a waterfall of the last minute, peak hold, freeze
   (Space), zoom (scroll) and move (drag). It lists the analog signals it hears (click one to watch it), labels DJI,
   HDZero and Wi-Fi, shows which channels are free, and picks channels for 2 to 6 pilots flying together. CH - and
   CH + (or the arrow keys) choose a channel, WATCH tunes to it.
   **Record**, on the Channel tab, saves an MP4 (Movies/fpvDESK on a Mac, Videos\fpvDESK on Windows), by itself
   whenever there is a picture if you like. **Screenshot** saves a PNG beside them. The gauges show the signal, the
   frame rate and how much of the adapter's USB data arrives.

   ![The Spectrum tab: a VTX on R8](docs/fpvdesk-spectrum-0-5.jpg)

4. **Picture**: 4:3 or 16:9, size, torn-line hold, noise filter, sharp OSD, brightness and colour, the low signal
   alarm, and **Send the picture to OBS** (add a Browser source with the address it shows).
5. **Radio**: gain, one antenna or both, tuning options, the adapter's state and the log folder. **USB check** tests
   the adapter and port for 20 seconds and gives you a report to paste when you need help.
6. **Full screen**: press **F**, double-click the picture, or use the button. Just the picture, on whichever screen
   the window is on; move the mouse for the buttons.
7. **Several adapters**: plug them in and use Radio → **Open another receiver window**. Each gets its own window,
   channel and settings.

| Key | What it does |
|---|---|
| Tab or M | Hide or show the panel |
| F / Esc | Full screen on / off |
| Left / Right | Previous / next channel |
| Up / Down | Previous / next band |
| 1-8 | Channel 1-8 of the band |
| S | Scan |
| R | Record on / off |
| P | Screenshot |
| I | Status pill on/off |

## When something's off

- **No picture, or "Starting..." over and over** (the log says *stream keeps failing* or *banks lost in a
  row*): **try the computer's other USB port**. Ports aren't all equal: on the MacBook Air we tested, one USB-C
  port drops the stream instantly and the other runs perfectly.
- **"The adapter is on USB 2"**: video needs USB 3. Try another port, cable or hub, then unplug and replug.
- **"Could not start the adapter"** on Windows: it doesn't have the WinUSB driver yet (above), or Zadig put it on
  the wrong device. Open Zadig again and check that the adapter's USB ID shows **WinUSB**, then replug it.
- **No picture**: hit Scan, or check the Spectrum tab to see if anything is actually transmitting there.
- **"Signal too strong"**: the VTX is swamping the adapter even at its lowest gain. Move the quad a few feet away, point it away from the adapter, or
  set the VTX to its lowest power (25 mW or pit mode) for bench testing.
- **The picture rolls, tears or breaks up**: usually the USB port losing data. Run **USB check** (Radio tab), try
  another USB 3 port, close heavy programs (games, video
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
scripts/build-installer.sh      # -> dist/fpvDESK-windows-setup.exe (needs nsis; GitHub adds the driver tool)
```

**Web**: `scripts/build-web.sh` (needs Emscripten 4.0.12 and `binutils-mipsel-linux-gnu`) builds fpvDROID's
browser receiver, twice (the live page, and the newer engine on [a test page](https://beginnertofpv.github.io/b2fpv-fpvdesk/test/)), and gives it the B2FPV look (`scripts/brand_web.py`, `web/b2fpv.css`) in `dist/web`. GitHub
builds it and puts it on GitHub Pages whenever the web parts change (**Actions** → **Web version**).

GitHub builds both apps on every release: **Actions** → **Build fpvDESK** → **Run workflow**, with a version such as
`v0.2.1` to publish it.

### How it's put together

- `CMakeLists.txt` builds fpvDROID's `native/dsp`, `native/radio` and wifi-sdr/devourer from the `fpvDROID/`
  checkout (pinned in `build-mac.sh` and `scripts/build-windows.sh`), plus the window: `src/`, GLFW and Dear
  ImGui over OpenGL (on Windows also Direct3D 11).
- The adapter's on-chip programs are prebuilt (fpvDROID's `patches/firmware`, the rest in `fw/`), so no MIPS
  toolchain is needed.
- `cmake/libusb/` builds libusb from fpvDROID's copy, on Windows with Play RX's RAW_IO patch
  (`patches/libusb-0001-winusb-raw-io.patch`). GLFW is built from source too. The Mac app and the Windows `.exe`
  need nothing outside the operating system.
- The chip's in-place stall fix (fpvDROID's `WSDR_WEDGE_US`, armed only on Android there) is on from the start
  here. On a MacBook Air it took the stream from a few blocks at a time to full rate.
- The fonts (Bebas Neue, Barlow Condensed) are built into the program (`cmake/embed.cmake`).
- HDZero is fpvDROID's decoder (`dsp/hdz`), with its OSD font (`assets/BTFL_000.bmp`); `src/osd_overlay.h` lays the
  OSD over the picture and into recordings.
- `tests/run-app.sh` runs the real app over made-up analog and HDZero signals. GitHub does that on a Windows PC and a
  Mac for every branch named `test/...` (`.github/workflows/app-test.yml`).

## License

GPL-2.0 ([LICENSE](LICENSE)), as fpvDROID and wifi-sdr are. Dear ImGui and nlohmann/json are MIT. Bebas Neue and Barlow Condensed are under the SIL Open Font License (`assets/fonts/`).
