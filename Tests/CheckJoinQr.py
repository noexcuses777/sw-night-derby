"""Read the actual QR from the packaged application's captured operator screen."""
from hashlib import sha256
import json
from pathlib import Path
import sys

from PIL import Image
import zxingcpp

folder = Path(sys.argv[1])
expected = json.loads((folder / "browser-checks.json").read_text(encoding="utf-8"))["joinUrlSha256"]
with Image.open(folder / "phone-qr.png") as shot:
    results = zxingcpp.read_barcodes(shot, formats=zxingcpp.BarcodeFormat.QRCode)
    assert len(results) == 1, f"Expected one registration QR in {shot.size} operator view"
    assert sha256(results[0].text.encode("utf-8")).hexdigest() == expected, "QR and browser opened different rooms"
    print(f"PASS {shot.width}x{shot.height} operator-screen QR decoded to the exact tested participant room.")
