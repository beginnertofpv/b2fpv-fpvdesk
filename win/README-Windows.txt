fpvDESK for Windows - by B2FPV (Beginner to FPV)
=================================================

Watch analog (and, as a beta, HDZero) FPV video on your PC with a cheap RTL8812BU USB Wi-Fi adapter.
Project page: https://github.com/beginnertofpv/b2fpv-fpvdesk

WHAT YOU NEED
- Windows 10 or 11, 64-bit.
- An RTL8812BU USB 3 Wi-Fi adapter, such as the TP-Link Archer T4U v3, Comfast or Cudy AC1300.
  (The T4U v1/v2 and Wi-Fi 6 adapters do NOT work.)
- A blue USB 3 port. On USB 2 there isn't enough speed for video.

FIRST TIME ONLY: GIVE THE ADAPTER THE WINUSB DRIVER
Used the installer with the adapter plugged in? Then this is done already. For another adapter:
Start menu -> fpvDESK - Set up adapters. With the plain zip, by hand:
Windows uses the adapter as a Wi-Fi card. fpvDESK needs it on the generic WinUSB driver instead:
1. Plug in the adapter.
2. Download and run Zadig: https://zadig.akeo.ie/
3. In Zadig: Options -> List All Devices, then pick the adapter in the list
   (it shows a USB ID of 2357 0115 or 0BDA B812).
4. Make sure the driver on the right of the green arrow says WinUSB, then click Replace Driver.
5. Unplug the adapter and plug it back in.
The adapter then stops working as Wi-Fi on this PC. To undo it: Device Manager -> the adapter ->
Uninstall device (tick "delete the driver"), then plug it back in.

RUNNING
Double-click fpvDESK.exe. Windows may warn that it's from an unknown publisher (it isn't signed):
click "More info", then "Run anyway".
It finds the adapter, switches it to USB 3 by itself (it drops off and comes back, a few seconds),
and starts. On the first run it scans for video by itself.

KEYS
Tab or M: hide or show the panel     F / Esc: full screen on / off
Left / Right: channel                Up / Down: band
1-8: channel of the band             S: scan
H: analog / HDZero                   O: HDZero OSD on/off
R: record on / off                   P: screenshot
I: status pill on/off
Double-click the picture: full screen

IF SOMETHING IS WRONG
- No picture, or it keeps restarting: try another USB 3 port. Ports aren't all equal; some
  drop the adapter's stream and the one next to it works fine.
- "Could not start the adapter": it probably doesn't have the WinUSB driver yet (see above).
- "The adapter is on USB 2": move it to a blue USB 3 port on the PC itself, then unplug and replug it.
- Settings and the log are in %APPDATA%\B2FPV\fpvDESK (Radio tab -> Open the log folder).
  Please send fpvdesk.log with any problem report (an "issue" on the project page).

fpvdesk_live.exe is fpvDROID's command-line receiver, for testing an adapter: fpvdesk_live --test 1 10

The receiver inside is fpvDROID's (github.com/Auburn/fpvDROID), with Windows USB fixes from Play RX
(github.com/scerstt/PlayRX). License: GPL-2.0 (LICENSE.txt); the source is on the project page.
