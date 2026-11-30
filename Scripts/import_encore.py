"""Import and validate the authored #13–15 stage hardware and wooden coat."""
import json
import sys
from pathlib import Path
import unreal as u

root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
sys.path.insert(0,str(root/"Scripts"))
from import_event_field import import_one,save

def import_encore():
    src=root/"ArtSource/Encore"
    names="CoinBase CoilColumn RockRail WindKey CoinChute ArcadeCoin RoadWheel CycleHull AxleFork RelayPennon".split()
    receipt={"meshes":{}}
    for name in names:
        source=src/(name+".json")
        obj=u.StadiumWorkshop.import_park_mesh(str(source),"/Game/Environment/Encore/"+name)
        if not isinstance(obj,u.StaticMesh):
            raise RuntimeError("Missing imported "+name)
        if not all(slot.material_interface for slot in obj.static_materials):
            raise RuntimeError("Missing material on "+name)
        save(obj)
        receipt["meshes"][name]=len(json.loads(source.read_text("utf8"))["faces"])
    tex=import_one(src/"ClockworkCoat.png","/Game/Characters/Encore",u.Texture2D)
    save(tex)
    receipt["coat"]=tex.get_path_name()
    path=root/"Saved/Workshop/encore.json"
    path.parent.mkdir(exist_ok=True,parents=True)
    path.write_text(json.dumps(receipt,indent=2),"utf8")
    return receipt

if __name__ in ("__main__","builtins"):
    import_encore()
