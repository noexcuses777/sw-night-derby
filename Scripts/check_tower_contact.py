"""Check both hands, the seated pelvis and skull at full weight in a packaged race."""
import argparse
import json
import re
from pathlib import Path

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("log",type=Path)
    parser.add_argument("out",type=Path)
    args=parser.parse_args()
    pattern=r"Tower contact t=([\d.]+) phase=([\d.]+) hip=([\d.]+) wrist=([\d.]+) head=(-?[\d.]+) cm event=(\d+)"
    rows=[tuple(map(float,m)) for m in re.findall(pattern,args.log.read_text(encoding="utf-8-sig",errors="replace"))]
    if not rows:
        raise ValueError("Run the packaged game with -FestivalActs and register the longneck first.")
    result={}
    for key in sorted({int(r[5]) for r in rows}):
        take=[r for r in rows if int(r[5])==key]
        result[key]=dict(frames=len(take), minPhase=min(r[1] for r in take),maxPhase=max(r[1] for r in take),
            maxPelvisErrorCm=max(r[2] for r in take), maxOfBothWristErrorsCm=max(r[3] for r in take),
            minSkullClearanceCm=min(r[4] for r in take),maxSkullClearanceCm=max(r[4] for r in take))
    stable=result.get(0)
    ok=bool(stable and stable["frames"]>=16 and stable["minPhase"]<.24 and stable["maxPhase"]>.78
            and all(v["maxPelvisErrorCm"]<1. and v["maxOfBothWristErrorsCm"]<2.0 and
                    v["minSkullClearanceCm"]>=13. for v in result.values()))
    report=dict(passed=ok,units="centimetres",phases="seat weight > 0.995",
                wristMeasure="larger of both joint-to-surface target errors",
                eventTypes={"0":"Signature","2":"Finale","3":"Encore","4":"LineBeat"},events=result)
    args.out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print(json.dumps(report))
    if not ok:
        raise SystemExit(1)

if __name__=="__main__":
    main()
