"""Extract photographed broadcast marks exclusively from one continuous game recording."""
import argparse
import bisect
import csv
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import shutil

from PIL import Image


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("session",type=Path)
    parser.add_argument("game",type=Path)
    parser.add_argument("verified_manifest",type=Path)
    parser.add_argument("--matched",type=Path,help="Frame-location receipt from visual comparison if the host observer was interrupted")
    args=parser.parse_args()
    if args.matched:
        session=next(args.session.rglob("festival.log")).parent
        matches=json.loads(args.matched.read_text("utf-8"))
        markers=matches["frames"]
    else:
        ledger=next(args.session.rglob("native-markers.json"))
        session=ledger.parent
        markers=json.loads(ledger.read_text("utf-8"))
    status=next((session/"Saved/Workshop/Festival").glob("*/Evidence/status.txt"))
    report=status.read_text("utf-8-sig")
    if not re.search(r"^PASS 15 teams, \d+ checkpoints, 0 native PNGs,",report,re.M):
        raise ValueError("The continuous run did not pass its own finish and replay checks.")
    raw=next((session/"Saved/Workshop/Recordings").glob("*/recording.json")).parent
    start=json.loads((raw/"recording.json").read_text("utf-8-sig")).get("native_start_seconds")
    native={}
    if start is not None and not args.matched:
        for name,clock,mark in re.findall(r"^Frame\s+([\w-]+)\s+clock ([\d.]+),[^\n]*?Native mark ([\d.]+)",report,re.M):
            native[name]={"movieSeconds":float(mark)-start,"raceClock":float(clock)}
        if native:
            markers=native
    # The writer commits JPEGs asynchronously. The display-order timestamps,
    # rather than disk write completion order, define the programme timeline.
    samples=sorted(csv.DictReader((raw/"frames.csv").open()),key=lambda r:float(r["wall_seconds"]))
    times=[float(s["wall_seconds"]) for s in samples]
    if any(a>=b for a,b in zip(times,times[1:])):
        raise ValueError("The native render timestamps are not increasing.")
    text=(session/"festival.log").read_text("utf-8-sig",errors="replace")
    value=re.search(r"\[([\d.-]+:[\d]+)\]\[.*?\]LogTemp: Display: DerbyRecord recording",text)
    if not value:
        raise ValueError("The engine did not identify the recording start.")
    epoch=datetime.strptime(value[1],"%Y.%m.%d-%H.%M.%S:%f").replace(tzinfo=timezone.utc).timestamp()
    out=session/"Programme"
    out.mkdir(exist_ok=True)
    frames={}
    for key, stamp in markers.items():
        if args.matched or native:
            at=stamp["movieSeconds"]
        else:
            at=stamp["observedUnix"]-epoch
        i=bisect.bisect_left(times,at)
        # Scene state is written during the simulation tick. Take the first
        # viewport readback submitted after that mark; do not borrow a frame
        # from another run even for a short, fast-moving beat.
        i=min(i,len(times)-1)
        image=raw/samples[i]["file"]
        if args.matched and image.name!=stamp["sourceJPEG"]:
            raise ValueError(f"Recovered render index differs from the continuous clock for {key}.")
        with Image.open(image) as source:
            if source.size!=(1920,1080):
                raise ValueError(f"Unexpected native resolution for {key}.")
            source.convert("RGB").save(out/(key+".png"),compress_level=2)
        frames[key]=dict(sourceJPEG=image.name,sha256=hashlib.sha256(image.read_bytes()).hexdigest(),
                         raceClock=stamp["raceClock"],movieSeconds=times[i])
        if args.matched:
            frames[key]["sameSeedVisualError"]=stamp["comparisonMeanAbsoluteRGBError"]
        elif native:
            frames[key]["nativeMovieSeconds"]=round(at,8)
        else:
            frames[key]["observedMovieSeconds"]=round(at,5)
    needed=("tumble-brace","tumble-airborne","tumble-hands","tumble-knees","tumble-split","tumble-rise","tumble-rejoin","tumble-running")
    if any(frames[a]["movieSeconds"]>=frames[b]["movieSeconds"] for a,b in zip(needed,needed[1:])):
        raise ValueError("The real recording did not separate successive beats of the costume fall.")
    (out/"render-markers.json").write_text(json.dumps(frames,indent=2)+"\n","utf-8")
    if args.matched:
        shutil.copy2(args.matched,out/"visual-alignment.json")
    shutil.copy2(status,out/"status.txt")
    # Relate the actual filmed executable and cooked data to the separately
    # tested package. Rehash the current files before publishing that receipt.
    manifest=json.loads(args.verified_manifest.read_text("utf-8-sig"))
    for row in manifest:
        item=args.game.parent/row["file"]
        if item.stat().st_size!=row["size"]:
            raise ValueError(f"Package length changed: {row['file']}")
        with item.open("rb") as src:
            if hashlib.file_digest(src,"sha256").hexdigest().lower()!=row["sha256"].lower():
                raise ValueError(f"The filmed package differs from the tested package: {row['file']}")
    (out/"package-files.json").write_text(json.dumps(manifest,indent=2,ensure_ascii=False)+"\n","utf-8")
    print(out,flush=True)


if __name__=="__main__":
    main()
