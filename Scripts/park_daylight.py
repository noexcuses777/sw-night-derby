"""Daylight rig shared by the DerbyPark builder and the focused map update."""
import unreal as ue


def set_track_shadows(light):
    # Centimetres of local contact detail at the sole or rim. Airborne feet
    # still cast the ordinary sun shadow at their actual height.
    light.set_shadow_bias(.38)
    light.set_shadow_slope_bias(.45)
    light.set_editor_property("contact_shadow_length_in_ws", True)
    light.set_editor_property("contact_shadow_length", 13.)


def apply_park_daylight(sun, backdrop, sky):
    # Rays travel from in front of a +X runner toward the infield (+Y).
    # The main stand and the trackside gag camera sit on the -Y side.
    sun.set_actor_rotation(ue.Rotator(pitch=-42, yaw=112), False)
    light = sun.get_component_by_class(ue.DirectionalLightComponent)
    light.set_mobility(ue.ComponentMobility.MOVABLE)
    light.set_intensity(3.5)
    light.set_light_color(ue.LinearColor(1, .956, .88, 1))
    light.set_light_source_angle(1.5)
    set_track_shadows(light)

    backdrop.set_editor_property("cubemap", sky)
    backdrop.set_editor_property("size", 1800.)
    backdrop.set_editor_property("intensity", 1.)
    # The visual material and the actual illuminant are separate.
    # Scene capture excludes this dome at the default 1,500 m sky threshold.
    embedded = backdrop.get_component_by_class(ue.SkyLightComponent)
    if not embedded:
        raise RuntimeError("HDRIBackdrop에 하늘광 컴포넌트가 없습니다.")
    # The plugin construction script controls intensity/cubemap on this component
    # even after loading a placed instance. Its AffectsWorld override does persist.
    embedded.set_editor_property("affects_world", False)
    embedded.set_visibility(False)
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    fills = [a for a in actors.get_all_level_actors() if isinstance(a, ue.SkyLight)
             and "OddDerbyDaylightFill" in [str(t) for t in a.tags]]
    if len(fills) > 1:
        raise RuntimeError("경기장 하늘광이 중복되었습니다.")
    if fills:
        owner = fills[0]
    else:
        owner = actors.spawn_actor_from_class(ue.SkyLight, ue.Vector(0, 8000, 800), ue.Rotator())
        owner.set_editor_property("tags", ["OddDerbyWorkshop", "OddDerbyDaylightFill"])
        owner.set_actor_label("초원 반사광")
    fill = owner.get_component_by_class(ue.SkyLightComponent)
    fill.set_mobility(ue.ComponentMobility.MOVABLE)
    fill.set_editor_property("source_type", ue.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP)
    fill.set_editor_property("cubemap", sky)
    fill.set_editor_property("real_time_capture", False)
    fill.set_editor_property("lower_hemisphere_is_black", True)
    fill.set_lower_hemisphere_color(ue.LinearColor(.135, .15, .13, 1))
    fill.set_intensity(.76)
    fill.set_min_occlusion(.28)
    if (fill.get_editor_property("cubemap") != sky
            or fill.get_editor_property("source_type") != ue.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP):
        raise RuntimeError("하늘광 HDR 큐브맵 연결 실패")
