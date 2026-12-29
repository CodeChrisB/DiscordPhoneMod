"""Builds dist/DiscordPhoneApp-<version>.zip for upload. Version = second line of phone_discord.luau."""
import re, sys, zipfile
from pathlib import Path
R = Path(__file__).parent
lua, asi = R / "scripts/phone_discord.luau", R / "plugin/phone_discord.asi"
v = re.search(r"Discord Phone App (\d+\.\d+\.\d+)", lua.read_text("utf8"))[1]
cpp = R / "plugin/phone_discord.cpp"
assert f"DISCORD PHONE APP {v} " in (R / "README.txt").read_text("utf8"), "README.txt has another version"
assert f'info->version = {{"{v}"' in cpp.read_text("utf8"), "phone_discord.cpp has another version"
assert asi.stat().st_mtime > cpp.stat().st_mtime, "phone_discord.asi is older than its source: build first"
files = {"README.txt": R / "README.txt", "scripts/phone_discord.luau": lua, "scripts/phone_discord/icon.png": R / "scripts/phone_discord/icon.png", "scripts/phone_discord/leave.png": R / "scripts/phone_discord/leave.png", "scripts/phone_discord/camera_tall.png": R / "scripts/phone_discord/camera_tall.png", "scripts/phone_discord/camera_wide.png": R / "scripts/phone_discord/camera_wide.png", "scripts/phone_discord/camera_filters.png": R / "scripts/phone_discord/camera_filters.png", "scripts/phone_discord/camera_tall_rec.png": R / "scripts/phone_discord/camera_tall_rec.png", "scripts/phone_discord/camera_wide_rec.png": R / "scripts/phone_discord/camera_wide_rec.png",
         "plugins/phone_discord.asi": asi, "WebView2-LICENSE.txt": R / "plugin/WebView2-LICENSE.txt"}
(R / "dist").mkdir(exist_ok=True)
out = R / f"dist/DiscordPhoneApp-{v}.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for name, p in files.items():
        b = p.read_bytes()
        for t in (b, b.replace(b"\0", b"")):  # also UTF-16
            m = re.search(rb"(?i).{0,20}(c:.users.|cbuch|buchberger|@gmail|coding.gta6).{0,40}", t)
            assert not m, f"private text in {name}: {m}"
        if name.endswith(".txt"): b = b.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
        z.writestr(name, b)
print(out, out.stat().st_size // 1024, "KB"); print("\n".join(files))
