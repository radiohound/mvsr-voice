#!/usr/bin/env python3
"""Puts the web installer together in the folder given, from web/ and a finished build (pio run). The firmware goes in as separate parts, so
that installing over an earlier install leaves the saved settings (at 0x9000) alone unless "Erase device" is ticked."""
import json, os, shutil, subprocess, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = sys.argv[1]
build = os.path.join(root, ".pio", "build", "mvsr")
core = os.environ.get("PLATFORMIO_CORE_DIR", os.path.expanduser("~/.platformio"))
boot_app0 = os.path.join(core, "packages", "framework-arduinoespressif32", "tools", "partitions", "boot_app0.bin")
git = lambda *a: subprocess.check_output(("git", "-C", root) + a, text=True).strip()
version, date = git("rev-parse", "--short", "HEAD"), git("log", "-1", "--format=%cs")
shutil.rmtree(out, ignore_errors=True)
shutil.copytree(os.path.join(root, "web"), out)
shutil.copy(os.path.join(root, "docs", "screens.png"), out)
parts = [(os.path.join(build, "bootloader.bin"), 0x0), (os.path.join(build, "partitions.bin"), 0x8000), (boot_app0, 0xE000), (os.path.join(build, "firmware.bin"), 0x10000)]
for path, _ in parts:
    shutil.copy(path, out)
page = os.path.join(out, "index.html")
text = open(page, encoding="utf-8").read().replace("{{VERSION}}", version).replace("{{DATE}}", date)
open(page, "w", encoding="utf-8").write(text)
manifest = {"name": "mvsr-voice", "version": version, "new_install_prompt_erase": True,
            "builds": [{"chipFamily": "ESP32-S3", "parts": [{"path": os.path.basename(p), "offset": o} for p, o in parts]}]}
json.dump(manifest, open(os.path.join(out, "manifest.json"), "w"), indent=2)
print("site:", out, "version", version)
