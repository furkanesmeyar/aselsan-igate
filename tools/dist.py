#!/usr/bin/env python3
"""Bütün kartlar için firmware derler, tek parça .bin'leri ve manifest.json'u bir klasöre yazar.

    python3 tools/dist.py                         # -> dist/kararli/...
    python3 tools/dist.py --kanal beta --out ../yukleyici

Çıktı:
    <out>/manifest.json                    kanal -> sürüm, tarih, kart -> dosya, boyut, sha256
    <out>/firmware/<kanal>/aselsan-igate-<sürüm>-<kart>.bin
"""
import argparse
import configparser
import datetime
import hashlib
import json
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KARTLAR = ["esp32", "esp32s2", "esp32s3", "esp32c3"]


def pio():
    cand = os.path.expanduser("~/.platformio/penv/bin/pio")
    return cand if os.path.exists(cand) else (shutil.which("pio") or "pio")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "dist"))
    ap.add_argument("--kanal", default="kararli", choices=["kararli", "beta"])
    ap.add_argument("--kart", action="append", help="yalnız bu kart(lar)")
    ap.add_argument("--derleme", action="store_true", help="derleme, var olan .bin'leri kullan")
    a = ap.parse_args()

    cfg = configparser.ConfigParser()
    cfg.read(os.path.join(ROOT, "platformio.ini"))
    surum = cfg.get("igate", "surum")
    kartlar = a.kart or KARTLAR

    if not a.derleme:
        cmd = [pio(), "run", "-d", ROOT]
        for k in kartlar:
            cmd += ["-e", k]
        print("derleniyor:", " ".join(kartlar))
        subprocess.check_call(cmd)

    hedef = os.path.join(a.out, "firmware", a.kanal)
    os.makedirs(hedef, exist_ok=True)
    man_yol = os.path.join(a.out, "manifest.json")
    man = {}
    if os.path.exists(man_yol):
        with open(man_yol, encoding="utf-8") as fh:
            man = json.load(fh)
    kanal = {"surum": surum, "tarih": datetime.date.today().isoformat(), "kartlar": {}}
    for k in kartlar:
        ad = "aselsan-igate-%s-%s.bin" % (surum, k)
        kaynak = os.path.join(ROOT, ".pio", "build", k, ad)
        if not os.path.exists(kaynak):
            sys.exit("bulunamadı: %s" % kaynak)
        shutil.copyfile(kaynak, os.path.join(hedef, ad))
        with open(kaynak, "rb") as fh:
            veri = fh.read()
        kanal["kartlar"][k] = {
            "dosya": "firmware/%s/%s" % (a.kanal, ad),
            "boyut": len(veri),
            "sha256": hashlib.sha256(veri).hexdigest(),
        }
        print("  %-8s %8d bayt  %s" % (k, len(veri), ad))
    man[a.kanal] = kanal
    with open(man_yol, "w", encoding="utf-8") as fh:
        json.dump(man, fh, ensure_ascii=False, indent=2)
    print("manifest:", man_yol)


if __name__ == "__main__":
    main()
