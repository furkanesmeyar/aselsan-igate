"""Derlemeden sonra tek parça (0x0'dan yazılacak) firmware üretir.

bootloader + bölüm tablosu + boot_app0 + uygulama -> .pio/build/<env>/aselsan-igate-<surum>-<env>.bin
Tarayıcıdan yükleme (esptool-js) ve `esptool.py write_flash 0x0 <dosya>` için.
platformio.ini: extra_scripts = post:tools/merge.py
"""
import os
import subprocess

Import("env")  # noqa: F821

SURUM = env.GetProjectConfig().get("igate", "surum")  # noqa: F821


def merge(source, target, env):
    build = env.subst("$BUILD_DIR")
    out = os.path.join(build, "aselsan-igate-%s-%s.bin" % (SURUM, env["PIOENV"]))
    esptool = os.path.join(env.PioPlatform().get_package_dir("tool-esptoolpy"), "esptool.py")
    images = []
    for offset, image in env.get("FLASH_EXTRA_IMAGES", []):
        images += [offset, env.subst(image)]
    images += [env.subst(env.get("ESP32_APP_OFFSET", "0x10000")), str(target[0])]
    cmd = [env.subst("$PYTHONEXE"), esptool, "--chip", env.BoardConfig().get("build.mcu"),
           "merge_bin", "-o", out, "--flash_mode", "keep", "--flash_size", "keep"] + images
    subprocess.check_call(cmd, stdout=subprocess.DEVNULL)
    print("merge: %s (%d bayt)" % (os.path.relpath(out, env.subst("$PROJECT_DIR")), os.path.getsize(out)))


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge)  # noqa: F821
