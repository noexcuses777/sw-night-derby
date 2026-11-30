"""Fetch the credited animal actors listed in the source manifest."""
import concurrent.futures
import hashlib
import json
from pathlib import Path
import sys
import urllib.request

root = Path(__file__).resolve().parents[1] / "ArtSource" / "EventField"
rows = json.loads((root / "species.json").read_text(encoding="utf8"))

def fetch(row):
    dest = root / "Source" / (row["key"] + ".glb")
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists() and hashlib.sha256(dest.read_bytes()).hexdigest() == row.get("sha256"):
        return
    with urllib.request.urlopen(row["download"], timeout=60) as response:
        data = response.read()
    if data[:4] != b"glTF" or len(data) != row["bytes"]:
        raise ValueError(f"Invalid GLB: {row['key']}")
    digest = hashlib.sha256(data).hexdigest()
    if row.get("sha256") and row["sha256"] != digest:
        raise ValueError(f"Unexpected SHA256: {row['key']}")
    dest.write_bytes(data)
    row["sha256"] = digest
    print(row["key"], len(data), flush=True)

with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
    list(pool.map(fetch, rows))
(root / "species.json").write_text(json.dumps(rows,ensure_ascii=False,indent=2)+"\n", encoding="utf8")
