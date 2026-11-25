"""web/ klasöründeki dosyaları gzip'leyip src/web_files.h'ye gömer.

PlatformIO her derlemeden önce çalıştırır (platformio.ini: extra_scripts).
Elle de çalışır:  python3 tools/web2h.py
"""
import gzip
import os

try:
    Import("env")  # noqa: F821  (PlatformIO SCons ortamı)
    ROOT = env.subst("$PROJECT_DIR")  # noqa: F821
except NameError:
    ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

WEB = os.path.join(ROOT, "web")
OUT = os.path.join(ROOT, "src", "web_files.h")
MIME = {
    ".html": "text/html; charset=utf-8",
    ".js": "application/javascript; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".svg": "image/svg+xml",
    ".png": "image/png",
}


def main():
    files = sorted(f for f in os.listdir(WEB) if os.path.splitext(f)[1] in MIME)
    out = [
        "// Otomatik üretildi: tools/web2h.py (web/ klasöründen). Elle düzenlemeyin.",
        "#pragma once",
        "#include <Arduino.h>",
        "",
        "struct WebFile { const char* path; const char* mime; const uint8_t* data; size_t len; };",
        "",
    ]
    entries = []
    for i, name in enumerate(files):
        with open(os.path.join(WEB, name), "rb") as fh:
            data = gzip.compress(fh.read(), 9, mtime=0)
        var = "WF_%d" % i
        out.append("static const uint8_t %s[] PROGMEM = {" % var)
        for j in range(0, len(data), 24):
            out.append("  " + ",".join(str(b) for b in data[j:j + 24]) + ",")
        out.append("};")
        entries.append('  {"/%s", "%s", %s, %d},' % (name, MIME[os.path.splitext(name)[1]], var, len(data)))
    out.append("")
    out.append("static const WebFile WEB_FILES[] = {")
    out.extend(entries)
    out.append("};")
    out.append("static const size_t WEB_FILES_N = %d;" % len(files))
    text = "\n".join(out) + "\n"
    old = None
    if os.path.exists(OUT):
        with open(OUT, encoding="utf-8") as fh:
            old = fh.read()
    if old != text:
        with open(OUT, "w", encoding="utf-8") as fh:
            fh.write(text)
        print("web2h: %d dosya -> src/web_files.h" % len(files))


main()
