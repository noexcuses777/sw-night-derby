"""Build the additive exhaust shader and the original turbine recording in the editor."""
from pathlib import Path
import array, math, random, wave
import unreal as u

root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
dest='/Game/Environment/Materials'
assets=u.AssetToolsHelpers.get_asset_tools()
material=u.EditorAssetLibrary.load_asset(dest+'/M_JetExhaust') if u.EditorAssetLibrary.does_asset_exist(dest+'/M_JetExhaust') else None
if not material:
    material=assets.create_asset('M_JetExhaust',dest,u.Material,u.MaterialFactoryNew())
edit=u.MaterialEditingLibrary
edit.delete_all_material_expressions(material)
material.set_editor_property('blend_mode',u.BlendMode.BLEND_ADDITIVE)
material.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property('two_sided',True)
vertex=edit.create_material_expression(material,u.MaterialExpressionVertexColor,0,0)
# The vertex's RGB output is unnamed. Require valid links so a black
# unlit material can never silently pass the asset import.
energy=edit.create_material_expression(material,u.MaterialExpressionMultiply,200,0)
energy.set_editor_property('const_b',5.)
assert edit.connect_material_expressions(vertex,'',energy,'A')
assert edit.connect_material_property(energy,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
assert edit.connect_material_property(vertex,'A',u.MaterialProperty.MP_OPACITY)
assert edit.get_material_property_input_node(material,u.MaterialProperty.MP_EMISSIVE_COLOR)==energy
assert edit.get_material_property_input_node(material,u.MaterialProperty.MP_OPACITY)==vertex
edit.recompile_material(material)
assert u.EditorAssetLibrary.save_loaded_asset(material,False)

# Hot gas at the narrow centre is opaque and independently visible behind
# the additive fringe. Daylight exposure cannot turn the core transparent.
core_path=dest+'/M_JetCore'
core=u.EditorAssetLibrary.load_asset(core_path) if u.EditorAssetLibrary.does_asset_exist(core_path) else assets.create_asset('M_JetCore',dest,u.Material,u.MaterialFactoryNew())
edit.delete_all_material_expressions(core)
core.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT)
core.set_editor_property('two_sided',True)
ink=edit.create_material_expression(core,u.MaterialExpressionVertexColor,0,0)
glow=edit.create_material_expression(core,u.MaterialExpressionMultiply,200,0)
glow.set_editor_property('const_b',3.2)
assert edit.connect_material_expressions(ink,'',glow,'A')
assert edit.connect_material_property(glow,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
edit.recompile_material(core)
assert u.EditorAssetLibrary.save_loaded_asset(core,False)
file=root/'AudioSource/Waves/TwinJet.wav'
rng=random.Random(15908)
rng_noise=0.
rpm=0.
rate=48000
samples=array.array('h')
for i in range(int(2.84*rate)):
    t=i/rate
    u0=min(1,t/.4)
    env=(u0*u0*(3.-2.*u0))*(1-min(1,max(0,(t-1.93)/.91))**1.2)
    flow=.84+.11*math.sin(9*t)+.05*math.sin(17*t)
    freq=225+235*(1-math.exp(-3*t))-90*max(0,t-2.00)
    rpm+=math.tau*freq/rate
    noise=rng.uniform(-1,1)
    rng_noise=.86*rng_noise+.14*noise
    sample=env*flow*(.52*rng_noise+.059*noise+.06*math.sin(rpm)+.021*math.sin(3*rpm)+.023*math.sin(.23*rpm))
    samples.append(round(max(-1,min(1,sample))*32767))
with wave.open(str(file),'wb') as f:
    f.setparams((1,2,rate,0,'NONE','not compressed'))
    f.writeframes(samples.tobytes())
import sys
sys.path.insert(0,str(root/'Scripts'))
from audio_import import import_audio
import_audio({'TwinJet'})
sound=u.EditorAssetLibrary.load_asset('/Game/Audio/TwinJet')
assert sound and 2.83<sound.get_editor_property('duration')<2.85
u.log('TWINJET_OK 48kHz 2.84s, unlit additive particle material')
