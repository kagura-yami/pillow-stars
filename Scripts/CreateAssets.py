"""Import the generated media and initialize the Night level in Unreal."""

from pathlib import Path

import unreal


MEDIA = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())) / "PillowMedia"
GAME = "/Game/PillowStars"
ROOM = GAME + "/Room"
AUDIO = GAME + "/Audio"
INPUT = GAME + "/Input"
LIBRARY = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
GRAPH = unreal.MaterialEditingLibrary


def import_asset(filename, folder, name, media_directory=MEDIA):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(media_directory / filename))
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    TOOLS.import_asset_tasks([task])
    objects = task.get_objects()
    if len(objects) != 1:
        raise RuntimeError(f"Import failed for {filename}: {objects}")
    return objects[0]


def material(name, blend):
    path = f"{ROOM}/{name}"
    asset = LIBRARY.load_asset(path) if LIBRARY.does_asset_exist(path) else TOOLS.create_asset(
        name, ROOM, unreal.Material, unreal.MaterialFactoryNew()
    )
    asset.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    asset.set_editor_property("two_sided", True)
    asset.set_editor_property("blend_mode", blend)
    GRAPH.delete_all_material_expressions(asset)
    return asset


def node(asset, expression_type, y=0, **properties):
    expression = GRAPH.create_material_expression(asset, expression_type, -300, y)
    for key, value in properties.items():
        expression.set_editor_property(key, value)
    return expression


def output(expression, target, name=""):
    if not GRAPH.connect_material_property(expression, name, target):
        raise RuntimeError(f"Could not connect material output {target}")


def save_material(asset):
    GRAPH.recompile_material(asset)
    if not LIBRARY.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {asset.get_name()}")


def custom_float(asset, description, code, **inputs):
    expression = node(asset, unreal.MaterialExpressionCustom, description=description, code=code,
                      output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    slots = []
    for name in inputs:
        slot = unreal.CustomInput()
        slot.set_editor_property("input_name", name)
        slots.append(slot)
    expression.set_editor_property("inputs", slots)
    for name, source in inputs.items():
        if not GRAPH.connect_material_expressions(source, "", expression, name):
            raise RuntimeError(f"Could not connect {description} input {name}")
    return expression


def create_room_materials():
    tint = material("M_Tint", unreal.BlendMode.BLEND_OPAQUE)
    color = node(tint, unreal.MaterialExpressionVectorParameter,
                 parameter_name="Tint", default_value=unreal.LinearColor(0.01, 0.01, 0.01, 1))
    output(color, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    save_material(tint)

    shade = material("M_Dimmer", unreal.BlendMode.BLEND_TRANSLUCENT)
    opacity = node(shade, unreal.MaterialExpressionScalarParameter, parameter_name="Shade", default_value=0.27)
    output(opacity, unreal.MaterialProperty.MP_OPACITY)
    save_material(shade)


def create_star_material():
    stars = material("M_Stars", unreal.BlendMode.BLEND_MASKED)
    stars.set_editor_property("opacity_mask_clip_value", 0.4)
    stars.set_editor_property("used_with_instanced_static_meshes", True)
    uv = node(stars, unreal.MaterialExpressionTextureCoordinate)
    center = node(stars, unreal.MaterialExpressionConstant2Vector, 100, r=0.5, g=0.5)
    disc = node(stars, unreal.MaterialExpressionSphereMask, 200,
                attenuation_radius=0.48, hardness_percent=80.0)
    if not GRAPH.connect_material_expressions(uv, "", disc, "A") or not GRAPH.connect_material_expressions(center, "", disc, "B"):
        raise RuntimeError("Could not connect the star disc mask")
    light = node(stars, unreal.MaterialExpressionScalarParameter, 300, parameter_name="Starlight", default_value=0.2)
    output(light, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    output(disc, unreal.MaterialProperty.MP_OPACITY_MASK)
    save_material(stars)


def create_celestial_star_material():
    stars = material("M_CelestialStars", unreal.BlendMode.BLEND_TRANSLUCENT)
    stars.set_editor_property("used_with_instanced_static_meshes", True)
    uv = node(stars, unreal.MaterialExpressionTextureCoordinate)
    fade = node(stars, unreal.MaterialExpressionScalarParameter, 100, parameter_name="StarFade", default_value=1.0)
    opacity = custom_float(stars, "Antialiased star disc", """
        const float Core = 0.123;
        const float Feather = clamp(0.5 * max(length(ddx(UV)), length(ddy(UV))), 0.008, 0.34);
        const float Inner = max(0.0, Core - Feather);
        const float Outer = Core + Feather;
        const float Width = Outer - Inner;
        const float Area = Inner * Inner + Inner * Width + 0.3 * Width * Width;
        const float Coverage = 1.0 - smoothstep(Inner, Outer, length(UV - 0.5));
        return Coverage * (Core * Core / Area) * Fade;
    """, UV=uv, Fade=fade)
    phase = node(stars, unreal.MaterialExpressionPerInstanceRandom, 220)
    time = node(stars, unreal.MaterialExpressionTime, 320)
    light = node(stars, unreal.MaterialExpressionScalarParameter, 420, parameter_name="Starlight", default_value=0.2)
    shimmer = custom_float(stars, "Individual slow twinkle", """
        const float Wave = sin(6.283185 * Phase + SkyTime * (0.66 + 0.63 * Phase));
        return Light * (1.0 + 0.065 * Wave);
    """, Phase=phase, SkyTime=time, Light=light)
    output(shimmer, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    output(opacity, unreal.MaterialProperty.MP_OPACITY)
    save_material(stars)


def create_recordings():
    for name in ("S_Ocean", "S_Brook", "S_Crickets"):
        if LIBRARY.does_asset_exist(f"{AUDIO}/{name}"):
            continue
        sound = import_asset(name + ".wav", AUDIO, name)
        sound.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
        sound.set_editor_property("looping", True)
        if not LIBRARY.save_loaded_asset(sound, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save recording {name}")


def create_input_assets():
    def asset(name, asset_class, factory):
        path = f"{INPUT}/{name}"
        if LIBRARY.does_asset_exist(path):
            return LIBRARY.load_asset(path)
        return TOOLS.create_asset(name, INPUT, asset_class, factory())

    context = asset("IMC_Bedside", unreal.InputMappingContext, unreal.InputMappingContext_Factory)
    context.unmap_all()
    bindings = (
        ("IA_LeftSelect", unreal.InputActionValueType.AXIS1D,
         ("PICO4_Left_Trigger_Axis", "PICOUltra_Left_Trigger_Axis", "OculusTouch_Left_Trigger_Axis")),
        ("IA_RightSelect", unreal.InputActionValueType.AXIS1D,
         ("PICO4_Right_Trigger_Axis", "PICOUltra_Right_Trigger_Axis", "OculusTouch_Right_Trigger_Axis")),
        ("IA_Panel", unreal.InputActionValueType.BOOLEAN,
         ("PICO4_Left_Y_Click", "PICO4_Right_B_Click", "PICOUltra_Left_Y_Click", "PICOUltra_Right_B_Click")),
        ("IA_Stars", unreal.InputActionValueType.BOOLEAN,
         ("PICO4_Right_A_Click", "PICOUltra_Right_A_Click")),
        ("IA_LeftSqueeze", unreal.InputActionValueType.AXIS1D,
         ("PICO4_Left_Grip_Axis", "PICOUltra_Left_Grip_Axis", "OculusTouch_Left_Grip_Axis")),
        ("IA_RightSqueeze", unreal.InputActionValueType.AXIS1D,
         ("PICO4_Right_Grip_Axis", "PICOUltra_Right_Grip_Axis", "OculusTouch_Right_Grip_Axis")),
        ("IA_LeftPanelStick", unreal.InputActionValueType.AXIS2D,
         ("PICO4_Left_Thumbstick_2D", "PICOUltra_Left_Thumbstick_2D", "OculusTouch_Left_Thumbstick_2D")),
        ("IA_RightPanelStick", unreal.InputActionValueType.AXIS2D,
         ("PICO4_Right_Thumbstick_2D", "PICOUltra_Right_Thumbstick_2D", "OculusTouch_Right_Thumbstick_2D")),
    )
    for name, value_type, keys in bindings:
        action = asset(name, unreal.InputAction, unreal.InputAction_Factory)
        action.set_editor_property("value_type", value_type)
        for key_name in keys:
            key = unreal.Key()
            key.import_text(key_name)
            context.map_key(action, key)
        if not LIBRARY.save_loaded_asset(action, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save {name}")
    if not LIBRARY.save_loaded_asset(context, only_if_is_dirty=False):
        raise RuntimeError("Could not save the bedside input mappings")


def create():
    create_room_materials()
    create_star_material()
    create_celestial_star_material()
    create_recordings()
    create_input_assets()

    for name in ["S_WhiteNoise", "S_Rain", "S_Purr", "S_Goodnight"]:
        if name == "S_Rain" and LIBRARY.does_asset_exist(f"{AUDIO}/{name}"):
            continue
        sound = import_asset(name + ".wav", AUDIO, name)
        sound.set_editor_property("sound_asset_compression_type", unreal.SoundAssetCompressionType.PCM)
        sound.set_editor_property("looping", name != "S_Goodnight")
        LIBRARY.save_loaded_asset(sound)

    map_path = GAME + "/Night"
    if not LIBRARY.does_asset_exist(map_path):
        world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
        if not world:
            raise RuntimeError("Could not create the Night level")
        actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        actor_subsystem.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 0, 0), unreal.Rotator())
        if not unreal.EditorLoadingAndSavingUtils.save_map(world, map_path):
            raise RuntimeError("Could not save the Night level")
    unreal.log("PILLOW_STARS_ASSETS_READY")


if __name__ == "__main__":
    create()
