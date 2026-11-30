"""Blender: cast the horse head and sewn saddle puppet from the project's licensed models."""
from pathlib import Path
import json
import bpy

project = Path(__file__).resolve().parents[1]
out = project / "ArtSource/DuetHorse"
bpy.ops.wm.open_mainfile(filepath=str(project / "ArtSource/RigLab/RigLab.blend"))
bpy.data.objects["HorseRig"].animation_data.action = bpy.data.actions["HorseIdle"]
bpy.data.objects["RiderRig"].animation_data.action = bpy.data.actions["RiderGallop"]
bpy.context.scene.frame_set(4)
graph = bpy.context.evaluated_depsgraph_get()

# The static mesh importer requires an existing park slot. The costume importer
# then binds the matching original face, cloth, eye and mane material with its UVs.
slots = dict(horse_brown="GalleryOchre",hair_brown="GalleryHair",BitMetal="Brass",
             SaddleLeather="AttachLeather",DerbyIris="GallerySilver",DerbyLid="GallerySkinC",
             hele_a="GallerySkinA",Silks="GalleryBlue",SilkGold="ClubSaffron",Peak="GallerySlate",
             Breeches="ClubCream",BootLeather="GalleryShoe",Glove="GalleryDenim")
parts = {"FaceCast": ["Tessalian_horse", "Horse_mane_01", "RacehorseOcularDetail",
                      "Cheekpiece_L","Cheekpiece_R","BitRing_L","BitRing_R","Noseband"],
         "DuetPilot": ["m_tunic_short"],
         "DuetPilotHead": ["dude_head","HelmetPeak","HelmetSilk"]}

def cutoff(v):
    x,y,z=v[:3]
    return min(x-.49, z-1.21+(x-.65)*.37)

def trim(points):
    result=[]
    for a,b in zip(points[-1:]+points[:-1],points):
        da,db=cutoff(a),cutoff(b)
        if (da>=0)!=(db>=0):
            t=da/(da-db)
            result.append([aa+(bb-aa)*t for aa,bb in zip(a,b)])
        if db>=0:result.append(b)
    return result

for name,objects in parts.items():
    faces=[]; materials=[]
    for key in objects:
        obj=bpy.data.objects[key].evaluated_get(graph)
        mesh=obj.to_mesh();mesh.calc_loop_triangles()
        uv=mesh.uv_layers.active.data if mesh.uv_layers.active else None
        for tri in mesh.loop_triangles:
            mat=slots[obj.material_slots[tri.material_index].name]
            coords=[]
            for loop in tri.loops:
                vert=mesh.vertices[mesh.loops[loop].vertex_index]
                xyz=obj.matrix_world@vert.co
                coords.append([*xyz,uv[loop].uv.x if uv else xyz.x,1.-uv[loop].uv.y if uv else xyz.z])
            if key=="Tessalian_horse":coords=trim(coords)
            if len(coords)<3:continue
            if mat not in materials:materials.append(mat)
            points=[]
            for x,y,z,u,v in coords:
                if name=="FaceCast":
                    x=(x-.49)*.921+.575
                    z+=.41
                    y*=1.10
                else:
                    # Set the folded dummy astride the broader costume. Lower
                    # limbs open from the thigh; the torso retains its proportions.
                    s=max(0.,min(1.,(1.63-z)/.37))
                    y*=1.+.61*s
                    x-=.305
                    z+=.38
                points.append([round(q,5) for q in (x,y,z,u,v)])
            faces.append([materials.index(mat),*points])
        obj.to_mesh_clear()
    (out/(name+".json")).write_text(json.dumps(dict(materials=materials,faces=faces),separators=(",",":")),"utf8")
