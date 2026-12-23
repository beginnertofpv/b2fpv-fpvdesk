#!/usr/bin/env python3
"""Turn a checkout of fpvDROID's Android app into fpvDESK for Android: B2FPV's name, icon and look.

    python3 android/brand_android.py <fpvDROID checkout> <fpvDESK version, X.Y.Z>

The radio, the picture and every feature (analog and HDZero) stay fpvDROID's. What changes:
  - the app's ID (com.b2fpv.fpvdesk, so it installs next to fpvDROID, not over it), name and version
  - the launcher icon (fpvDESK's, on black) and the look: B2FPV's fonts, red on black, squared blocks, the spectrum
    in LEDs (android/app/B2fpv.kt)
  - the Spectrum tab lists the free channels; the Signal tab leads to the B2FPV group and page
  - the name the app uses for itself on screen, and the folder recordings go to (Movies/fpvDESK)
  - the release key's alias (fpvdesk)
Each change must find exactly what it expects, so a newer fpvDROID that moved something fails here, not quietly.
"""
import pathlib
import re
import shutil
import sys

root = pathlib.Path(sys.argv[1])
version = sys.argv[2]
here = pathlib.Path(__file__).resolve().parent
app = root / "android/app"
src = app / "src/main"
kt = src / "java/com/fpvdroid/app"


def edit(path, pairs, regex=False):
    s = path.read_text()
    for old, new in pairs:
        n = len(re.findall(old, s)) if regex else s.count(old)
        if n != 1:
            sys.exit(f"brand_android: {path.relative_to(root)}: expected one {old!r}, found {n}")
        s = re.sub(old, new, s) if regex else s.replace(old, new)
    path.write_text(s)


# versionName is matched by pattern (fpvDROID's own version changes); the rest literally
s = (app / "build.gradle.kts").read_text()
for old, new in [('applicationId = "com.fpvdroid.app"', 'applicationId = "com.b2fpv.fpvdesk"'),
                 ('keyAlias = "fpvdroid"', 'keyAlias = "fpvdesk"')]:
    if s.count(old) != 1:
        sys.exit(f"brand_android: build.gradle.kts: expected one {old!r}")
    s = s.replace(old, new)
s, n = re.subn(r'versionName = "\d+\.\d+\.\d+"', f'versionName = "{version}"', s)
if n != 1:
    sys.exit("brand_android: build.gradle.kts: expected one versionName")
(app / "build.gradle.kts").write_text(s)

edit(src / "AndroidManifest.xml", [('android:label="fpvDROID"', 'android:label="fpvDESK"')])

# icon: fpvDESK's artwork as the adaptive icon's foreground, on B2FPV black; no monochrome (themed) layer
(src / "res/drawable-nodpi").mkdir(exist_ok=True)
shutil.copy(here / "ic_launcher_fg.png", src / "res/drawable-nodpi/ic_launcher_fpvdesk.png")
edit(src / "res/mipmap-anydpi-v26/ic_launcher.xml", [
    ('android:drawable="@drawable/ic_launcher_foreground"', 'android:drawable="@drawable/ic_launcher_fpvdesk"'),
    ('    <monochrome android:drawable="@drawable/ic_launcher_monochrome" />\n', ''),
])
edit(src / "res/values/ic_launcher_background.xml", [('#7B66F2', '#0E0E10')])

# ---- B2FPV's look: its fonts, black panels, squared blocks, red with black words on what is chosen
fonts = here.parent / "assets/fonts"
(src / "resources/b2fpv").mkdir(parents=True, exist_ok=True)
for f in ("BebasNeue-Regular.ttf", "BarlowCondensed-Medium.ttf", "BarlowCondensed-SemiBold.ttf"):
    shutil.copy(fonts / f, src / "resources/b2fpv" / f)
for f in fonts.glob("*.txt"):  # their licence (OFL)
    shutil.copy(f, src / "resources/b2fpv" / f.name)
shutil.copy(here / "app/B2fpv.kt", kt / "B2fpv.kt")


def swap(path, old, new, count):
    """Every one of exactly `count` places."""
    s = path.read_text()
    if s.count(old) != count:
        sys.exit(f"brand_android: {path.relative_to(root)}: expected {count} of {old!r}, found {s.count(old)}")
    path.write_text(s.replace(old, new))


W = kt / "Widgets.kt"
edit(W, [
    ("val ACCENT = Color.rgb(61, 220, 180)",
     "val ACCENT = Color.rgb(224, 58, 47)\n    val GOOD = Color.rgb(64, 200, 110)   // a signal, a picture: live"),
    ("val PANEL = Color.rgb(20, 22, 26)", "val PANEL = Color.rgb(16, 16, 18)"),
    ("val ON_LIGHT = Color.rgb(16, 18, 22)", "val ON_LIGHT = Color.rgb(8, 8, 10)"),
    ('val MEDIUM: Typeface = Typeface.create("sans-serif-medium", Typeface.NORMAL)', "val MEDIUM: Typeface = B2fpv.BOLD"),
    ('val REGULAR: Typeface = Typeface.create("sans-serif", Typeface.NORMAL)', "val REGULAR: Typeface = B2fpv.TEXT"),
    ("fun View.sp(v: Float): Float = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, v, resources.displayMetrics)",
     "fun View.sp(v: Float): Float = TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_SP, v * B2fpv.TEXT_SCALE, resources.displayMetrics)"),
    ("setTextSize(TypedValue.COMPLEX_UNIT_SP, size)", "setTextSize(TypedValue.COMPLEX_UNIT_SP, size * B2fpv.TEXT_SCALE)"),
    # buttons
    ("setTextSize(TypedValue.COMPLEX_UNIT_SP, 14f)", "setTextSize(TypedValue.COMPLEX_UNIT_SP, 16.5f)"),
    ("setTextSize(TypedValue.COMPLEX_UNIT_SP, 13f)", "setTextSize(TypedValue.COMPLEX_UNIT_SP, 15.5f)"),
    ("        val r = dp(22f)\n", "        val r = dp(6f)\n"),
    ("rounded(Color.argb(if (isEnabled) 240 else 90, 255, 255, 255), r)", "rounded(Skin.alpha(Skin.ACCENT, if (isEnabled) 255 else 90), r)"),
    ("const val RADIUS_DP = 14f", "const val RADIUS_DP = 4f"),
    # one of a few: a block, not a pill
    ("        c.drawRoundRect(box, h / 2, h / 2, paint)\n        paint.color = Color.argb(238, 255, 255, 255)\n",
     "        c.drawRoundRect(box, dp(6f), dp(6f), paint)\n        paint.color = Skin.ACCENT\n"),
    ("c.drawRoundRect(box, (h - 2 * pad) / 2, (h - 2 * pad) / 2, paint)", "c.drawRoundRect(box, dp(4f), dp(4f), paint)"),
    # a channel
    ("typeface = Skin.MEDIUM; textSize = sp(19f)", "typeface = B2fpv.DISPLAY; textSize = sp(22f)"),
    ("        val r = dp(14f)\n", "        val r = dp(5f)\n"),
    ("if (isPressed) Skin.FILL_STRONG else Skin.FILL, Color.argb(235, 255, 255, 255), sel)", "if (isPressed) Skin.FILL_STRONG else Skin.FILL, Skin.ACCENT, sel)"),
    ("Color.argb(170, 16, 18, 22)", "Color.argb(225, 8, 8, 10)"),
    ("Skin.mix(Skin.ACCENT, Color.rgb(0, 150, 115), sel)", "Skin.mix(Skin.GOOD, Skin.ON_LIGHT, sel)"),
    ("bars, Skin.ACCENT, Skin.FILL_STRONG)", "bars, Skin.GOOD, Skin.FILL_STRONG)"),
])
swap(W, "dp(24f)", "dp(6f)", 2)  # Menu, over the picture
s = W.read_text()  # a found signal's chip (the switch keeps its round ends)
at = s.index("class FoundChip(")
if s[at:].count("c.drawRoundRect(box, h / 2, h / 2, paint)") != 2:
    sys.exit("brand_android: Widgets.kt: FoundChip changed")
W.write_text(s[:at] + s[at:].replace("c.drawRoundRect(box, h / 2, h / 2, paint)", "c.drawRoundRect(box, dp(5f), dp(5f), paint)"))

M = kt / "MenuView.kt"
swap(M, "dp(22f), Skin.STROKE", "dp(8f), Skin.STROKE", 2)
edit(M, [
    ("t.background = if (sel) rounded(Skin.FILL_STRONG, dp(13f)) else null", "t.background = if (sel) rounded(Skin.ACCENT, dp(5f)) else null"),
    ("t.setTextColor(if (sel) Skin.TEXT else Skin.TEXT_2)", "t.setTextColor(if (sel) Skin.ON_LIGHT else Skin.TEXT_2)"),
    ("rounded(Color.argb(176, 10, 12, 15), dp(18f))", "rounded(Color.argb(176, 10, 12, 15), dp(6f))"),
    ("Tone.LIVE -> Skin.ACCENT", "Tone.LIVE -> Skin.GOOD"),
])

S = kt / "SpectrumView.kt"
edit(S, [
    ("drawTrace(c, sp, bottom)\n        else if", "B2fpv.leds(c, paint, sp, w, bottom, dp(6.5f), chosenMhz, ::xOf, ::yOf)\n        else if"),
    ("        val r = dp(14f)\n", "        val r = dp(5f)\n"),
    ("                paint.color = Color.argb(235, 255, 255, 255)\n                c.drawRoundRect(box, box.height() / 2, box.height() / 2, paint)",
     "                paint.color = Skin.ACCENT\n                c.drawRoundRect(box, dp(3f), dp(3f), paint)"),
])
# the free channels, where the page says what a sweep found
edit(kt / "SpectrumPage.kt", [
    ("            !st.radioReady -> \"\"\n            !sp?.carriers",
     "            !st.radioReady -> \"\"\n            free.isNotEmpty() -> \"Free: \" + free.joinToString(\"  \")\n            !sp?.carriers"),
    ("        val (lo, hi) = graph.plan.span\n        val words = when {",
     "        val (lo, hi) = graph.plan.span\n        val free = B2fpv.freeChannels(graph.plan, sp)\n        val words = when {"),
])

# ---- what the app calls itself on screen, the way to B2FPV, and where files go
edit(kt / "StatusLine.kt", [
    ('label(ctx, "fpvDROID", 11f, Skin.TEXT_3, medium = true).apply { letterSpacing = 0.32f }',
     'label(ctx, "", 14f, Skin.TEXT, medium = true).apply { text = B2fpv.wordmark(); typeface = B2fpv.DISPLAY; letterSpacing = 0.06f }'),
    # the name always, while the menu is open, with the words after it
    ('wordmark.visibility = if (st.quiet) VISIBLE else GONE', 'wordmark.visibility = if (menuOpen) VISIBLE else GONE'),
    ('addView(detail, LayoutParams(0, -2, 1f))', 'addView(detail, LayoutParams(0, -2, 1f).apply { marginStart = dpi(16f); topMargin = dpi(1.5f) })'),
])
edit(kt / "DevOptions.kt", [("        // the button, and at the row's other end which build this is", "        B2fpv.addLinks(page)\n        // the button, and at the row's other end which build this is")])
edit(kt / "DevFolder.kt", [('const val PATH = "Download/fpvDROID"', 'const val PATH = "Download/fpvDESK"')])
edit(kt / "DvrFolder.kt", [('const val PATH = "Movies/fpvDROID"', 'const val PATH = "Movies/fpvDESK"')])
edit(kt / "DvrClip.kt", [('val name = "fpvDROID-" +', 'val name = "fpvDESK-" +')])
edit(src / "res/values/strings.xml", [
    ('<string name="app_version" translatable="false">fpvDROID %1$s · %2$s</string>',
     '<string name="app_version" translatable="false">fpvDESK %1$s · made from fpvDROID by Auburn (%2$s)</string>'),
    ("Android is asking whether fpvDROID may use the adapter.", "Android is asking whether fpvDESK may use the adapter."),
    ("fpvDROID can\\'t use the adapter without it.", "fpvDESK can\\'t use the adapter without it."),
    ("which fpvDROID can\\'t show yet.", "which fpvDESK can\\'t show yet."),
])
print(f"brand_android: fpvDESK {version} for Android")
