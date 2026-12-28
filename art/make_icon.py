"""App icon -> ../scripts/phone_discord/icon.png (256x256): the Discord logo (logo.txt, SVG path) on a round blurple tile. Edge draws the path."""
import subprocess, tempfile
from pathlib import Path
from PIL import Image, ImageDraw
R, S = Path(__file__).parent, 1024
html = f'<body style="margin:0;background:#5865f2"><svg width={S} height={S} viewBox="-8 -8 40 40" fill="#fff"><path d="{(R / "logo.txt").read_text().strip()}"/></svg>'
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    (Path(d) / "i.html").write_text(html)
    subprocess.run([r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe", "--headless", f"--user-data-dir={d}/p", f"--window-size={S},{S}", "--hide-scrollbars",
                    f"--screenshot={d}/i.png", (Path(d) / "i.html").as_uri()], check=True, capture_output=True, timeout=60)
    im = Image.open(Path(d) / "i.png").convert("RGB").crop((0, 0, S, S))
m = Image.new("L", (S, S)); ImageDraw.Draw(m).ellipse((0, 0, S, S), fill=255); im.putalpha(m)
im.resize((256, 256), Image.LANCZOS).save(R / "../scripts/phone_discord/icon.png")
