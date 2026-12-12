"""Generate the shared, texture-free firefly and ember material only."""

from pathlib import Path
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CreateAssets import GRAPH, custom_float, material, node, output, save_material


def connect(source, target, name):
    if not GRAPH.connect_material_expressions(source, "", target, name):
        raise RuntimeError(f"Could not connect {target.get_name()} input {name}")


def create_firelight():
    asset = material("M_Firelight", unreal.BlendMode.BLEND_TRANSLUCENT)
    asset.set_editor_property("used_with_instanced_static_meshes", True)
    uv = node(asset, unreal.MaterialExpressionTextureCoordinate)
    fade = node(asset, unreal.MaterialExpressionScalarParameter, 100, parameter_name="StarFade", default_value=1.0)
    depth = node(asset, unreal.MaterialExpressionPixelDepth, 200)
    # Pass the pulse through the vertex stage, including on mobile non-GPU-scene paths.
    pulse = node(asset, unreal.MaterialExpressionPerInstanceCustomData, 300, data_index=0, const_default_value=1.0)
    interpolated = node(asset, unreal.MaterialExpressionVertexInterpolator, 400)
    connect(pulse, interpolated, "VS")
    opacity = custom_float(asset, "Soft light with close-range falloff", """
        float Radius = length(UV - 0.5);
        float Feather = clamp(0.5 * max(length(ddx(UV)), length(ddy(UV))), 0.008, 0.23);
        float Core = 1.0 - smoothstep(max(0.0, 0.05 - Feather), 0.083 + Feather, Radius);
        float Halo = exp2(-25.0 * Radius * Radius) * (1.0 - smoothstep(0.34, 0.49, Radius));
        return (0.69 * Core + 0.28 * Halo) * smoothstep(125.0, 260.0, DepthCm) * Pulse * Fade;
    """, UV=uv, DepthCm=depth, Pulse=interpolated, Fade=fade)
    core = node(asset, unreal.MaterialExpressionVectorParameter, 500,
                parameter_name="Tint", default_value=unreal.LinearColor(0.42, 0.54, 0.1, 1.0))
    glow = node(asset, unreal.MaterialExpressionVectorParameter, 600,
                parameter_name="GlowTint", default_value=unreal.LinearColor(0.22, 0.36, 0.025, 1.0))
    mix = custom_float(asset, "Warm center", "return smoothstep(0.02, 0.17, length(UV - 0.5));", UV=uv)
    color = node(asset, unreal.MaterialExpressionLinearInterpolate, 700)
    connect(core, color, "A")
    connect(glow, color, "B")
    connect(mix, color, "Alpha")
    output(color, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    output(opacity, unreal.MaterialProperty.MP_OPACITY)
    save_material(asset)
    unreal.log("PILLOW_FIRELIGHT_READY")


if __name__ == "__main__":
    create_firelight()
