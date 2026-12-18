#!/usr/bin/env python3
"""Turn a checkout of fpvDROID's Android app into fpvDESK for Android (B2FPV's name, icon and red), and nothing else.

    python3 android/brand_android.py <fpvDROID checkout> <fpvDESK version, X.Y.Z>

The radio, the picture and every feature (analog and HDZero) stay fpvDROID's. What changes:
  - the app's ID (com.b2fpv.fpvdesk, so it installs next to fpvDROID, not over it), name and version
  - the launcher icon (fpvDESK's, on black) and the accent colour (B2FPV red)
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

# B2FPV red
edit(kt / "Widgets.kt", [("val ACCENT = Color.rgb(61, 220, 180)", "val ACCENT = Color.rgb(224, 58, 47)")])

# what the app calls itself on screen, and where recordings go
edit(kt / "StatusLine.kt", [('label(ctx, "fpvDROID", 11f,', 'label(ctx, "B2FPV FPVDESK", 11f,')])
edit(kt / "DvrFolder.kt", [('const val PATH = "Movies/fpvDROID"', 'const val PATH = "Movies/fpvDESK"')])
edit(kt / "AnalogDvr.kt", [('val name = "fpvDROID-" +', 'val name = "fpvDESK-" +'),
                            ('"Saved Movies/fpvDROID/$name"', '"Saved Movies/fpvDESK/$name"')])
edit(kt / "MainActivity.kt", [
    ('"Android is asking whether fpvDROID may use the adapter."', '"Android is asking whether fpvDESK may use the adapter."'),
    ('"fpvDROID can\'t use the adapter without it."', '"fpvDESK can\'t use the adapter without it."'),
    ("which fpvDROID can't show yet.", "which fpvDESK can't show yet."),
])
print(f"brand_android: fpvDESK {version} for Android")
