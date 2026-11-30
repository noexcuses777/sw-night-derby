"""Capture the packaged programme without pausing the GPU for synchronous stills."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import re
import subprocess
import time
from pathlib import Path
from uuid import uuid4


def package_manifest(game):
    folder = game.resolve().parent
    content = folder/'OddDerby/Content'
    files = [game.resolve(),folder/'OddDerby/Binaries/Win64/OddDerby.exe']
    files += sorted(path for path in (content/'Paks').iterdir() if path.suffix in {'.ucas','.utoc','.pak'})
    files += sorted(path for path in (content/'Data').rglob('*') if path.is_file())
    if not any(path.suffix == '.ucas' for path in files):
        raise ValueError('Cooked game content is missing.')
    manifest = []
    for path in files:
        with path.open('rb') as stream:
            manifest.append(dict(file=path.relative_to(folder).as_posix(),size=path.stat().st_size,
                                 sha256=hashlib.file_digest(stream,'sha256').hexdigest().upper()))
    return manifest


def verify_package(game, before, session):
    if package_manifest(game) != before:
        raise SystemExit("The tested executable, race data or cooked content changed during the recording.")
    (session/"package-files.json").write_text(json.dumps(before,indent=2)+"\n","utf-8")


def main():
    cli=argparse.ArgumentParser()
    cli.add_argument("game",type=Path)
    cli.add_argument("session",type=Path)
    cli.add_argument("--legacy-observer",action="store_true",help="For builds made before native recording-clock marks.")
    args=cli.parse_args()
    session=(args.session/f"field-15-{uuid4().hex}").resolve()
    session.mkdir(parents=True)
    log=session/"festival.log"
    command=[str(args.game.resolve()),"-windowed","-ForceRes","-nosplash","-ResX=1920","-ResY=1080","-FestivalCheck=15",
             "-FestivalSeed=6",f"-UserDir={session}",f"-abslog={log}","-RenderOffscreen",
             "-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0","-FestivalFilm","-FestivalNoFrames","-DerbyRecord","-DerbyRecordSeconds=265"]
    startup=subprocess.STARTUPINFO()
    startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow=0
    before=package_manifest(args.game)
    child=subprocess.Popen(command,startupinfo=startup)
    print("New native programme:",session,flush=True)
    if not args.legacy_observer:
        # Read the programme once UE has closed its non-sharing append handles.
        # All scene times and submitted JPEGs originate on the same process clock.
        code=child.wait()
        evidence=next((session/"Saved/Workshop/Festival").glob("*/Evidence/status.txt"),None)
        if code or not evidence:
            raise SystemExit(f"Native programme failed: {evidence}")
        text=evidence.read_text("utf-8-sig")
        if "PASS 15 teams" not in text:
            raise SystemExit(f"Native programme did not reach the finish and replay checks: {evidence}")
        info_path=next((session/"Saved/Workshop/Recordings").glob("*/recording.json"))
        info=json.loads(info_path.read_text("utf-8-sig"))
        wall=re.search(r"\[([\d.-]+:\d+)\]\[.*?\]LogTemp: Display: DerbyRecord recording",log.read_text("utf-8-sig",errors="replace"))
        if not wall or "native_start_seconds" not in info:
            raise SystemExit("Recording has no native clock. For an older game use --legacy-observer.")
        epoch=datetime.strptime(wall[1],"%Y.%m.%d-%H.%M.%S:%f").replace(tzinfo=timezone.utc).timestamp()
        stamps=re.findall(r"^Frame\s+(\S+)\s+clock ([\d.]+),[^\n]*?Native mark ([\d.]+)",text,re.M)
        markers={}
        for key,clock,mark in stamps:
            seconds=float(mark)-info["native_start_seconds"]
            markers[key]=dict(movieSeconds=seconds,raceClock=float(clock),observedUnix=epoch+seconds)
        if not markers:
            raise SystemExit("No native scene marks in the finished capture.")
        (session/"native-markers.json").write_text(json.dumps(markers,indent=2),"utf-8")
        verify_package(args.game, before, session)
        print(f"Native programme completed with {len(markers)} render markers.",flush=True)
        return
    evidence=None
    offset=0
    partial=b""
    markers={}
    while True:
        if evidence is None:
            evidence=next((session/"Saved/Workshop/Festival").glob("*/Evidence/status.txt"),None)
        if evidence is not None:
            try:
                with evidence.open("rb") as file:
                    file.seek(offset)
                    latest=file.read()
                    offset=file.tell()
            except PermissionError:
                # UE temporarily holds its Windows append handle exclusively.
                # Keep the cursor on the preceding complete bytes and retry.
                latest=b""
            now=time.time()
            if latest:
                lines=(partial+latest).split(b"\n")
                partial=lines.pop()
                for row in lines:
                    mark=re.match(rb"Frame\s+(\S+)\s+clock\s+([\d.]+),",row)
                    if mark:
                        markers[mark[1].decode()]=dict(observedUnix=now,raceClock=float(mark[2]))
                if any(row.startswith(b"Frame ") for row in lines):
                    snapshot=session/"markers-in-progress.json"
                    alternate=snapshot.with_suffix(".tmp")
                    alternate.write_text(json.dumps(markers,indent=2),"utf-8")
                    alternate.replace(snapshot)
        if child.poll() is not None:
            break
        time.sleep(.006)
    (session/"native-markers.json").write_text(json.dumps(markers,indent=2),"utf-8")
    if child.returncode or not evidence or "PASS 15 teams" not in evidence.read_text("utf-8-sig"):
        raise SystemExit(f"Native programme failed: {evidence}")
    verify_package(args.game, before, session)
    print(f"Native programme completed with {len(markers)} observed render markers.",flush=True)


if __name__=="__main__":
    main()
