"""Check supporting and travelling limbs against the actual Win64 pose output."""
import argparse
import json
import re
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("log", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    source = args.log.read_text("utf-8-sig", errors="replace")
    value = r"([\d.]+)"
    relay = re.findall(f"Relay support phase={value} t={value} hip={value} boots={value}/{value} wrists={value}/{value} lift={value}/{value} cm", source)
    tandem = re.findall(f"Tandem dance rear=([01]) phase={value} boots={value}/{value} kick={value}/{value} cm", source)
    if not relay or not tandem:
        raise ValueError("Run the packaged game with -FestivalActs and include both the tandem and relay teams.")
    boot_holds, wrist_holds, wrist_arcs = [], [], []
    mounted, between, returning, unsupported = 0, 0, 0, 0
    for row in relay:
        event, progress, pelvis, left, right, hand_l, hand_r, lift_l, lift_r = map(float, row)
        early = 1 if event >= .59 else 0
        returning += early
        mounted += .46 < event < .585
        between += .47 < progress < .51
        releases = [False, False]
        releases[early] = .015 < progress < .21 or .55 < progress < .75
        releases[1-early] = .255 < progress < .49 or .77 < progress < .97
        unsupported += (lift_l>.002 and lift_r>.002) or all(releases)
        for hand, free in zip((hand_l, hand_r), releases):
            (wrist_arcs if free else wrist_holds).append(hand)
        boot_holds.extend(error for error, lift in zip((left, right), (lift_l, lift_r)) if lift < .002)
    dances = [tuple(map(float, row)) for row in tandem]
    standing_boots = [error for _, _, left, right, kick_l, kick_r in dances
                      for error, kick in zip((left, right), (kick_l, kick_r)) if kick < .002]
    double_kicks = sum(min(kick_l, kick_r) > .002 for _, _, _, _, kick_l, kick_r in dances)
    report = {
        "units": "cm", "source": "Windows packaged skeletal poses captured with -FestivalActs",
        "twoPony": {"poses": len(relay), "bothMountsBridged": between, "seatedOnReceivingPony": mounted,
                    "returnPoses": returning, "unsupportedPoses": unsupported, "maxSupportingBoot": max(boot_holds),
                    "maxSupportingWrist": max(wrist_holds), "maxTravellingWrist": max(wrist_arcs),
                    "maxPelvis": max(float(row[2]) for row in relay)},
        "standingDance": {"poses": len(tandem), "frontAndRear": len({row[0] for row in dances}) == 2,
                          "simultaneousKicks": double_kicks, "maxPlantedBoot": max(standing_boots)}
    }
    good = (between and mounted and returning and not unsupported and max(wrist_holds) < .8
            and max(boot_holds) < .8 and not double_kicks and max(standing_boots) < .8)
    report["pass"] = bool(good)
    args.output.write_text(json.dumps(report, indent=2, ensure_ascii=False)+"\n", "utf-8")
    print(json.dumps(report, ensure_ascii=False))
    if not good:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
