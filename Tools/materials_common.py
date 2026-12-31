# Outils communs a make_materials.py et make_styles.py.
import os
import re

import unreal

LIB = unreal.MaterialEditingLibrary
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3

NOISE = """
struct FBruit
{
	float Hash(float2 P) { P = frac(P * float2(0.1031, 0.1130)); P += dot(P, P.yx + 33.33); return frac((P.x + P.y) * P.x * 7.13); }
	float Value(float2 P)
	{
		float2 I = floor(P), F = frac(P); F = F * F * (3 - 2 * F);
		return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + float2(1, 1)), F.x), F.y);
	}
	float Fbm(float2 P) { return 0.55 * Value(P) + 0.30 * Value(P * 2.13 + 17.1) + 0.15 * Value(P * 4.31 + 5.7); }
};
FBruit B;
"""


# Ou commence la carte : lu dans World.h, jamais recopie ici. Sinon, le lointain se decale des que le garage bouge.
_world = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../Source/OffroadSim/Public/OffroadSim/World.h"), encoding="utf-8").read()


def _of_world(name):
    return float(re.search(r"\b" + name + r" = (-?[0-9.]+)", _world.split("class World", 1)[1]).group(1))


CARTE = {name: _of_world(name) for name in ("GarageAltM", "MinX", "MinY", "StepM", "SideX", "SideY", "OuterMinX", "OuterMinY", "OuterStepM", "OuterX", "OuterY")}
CARTE["MaxX"] = CARTE["MinX"] + (CARTE["SideX"] - 1) * CARTE["StepM"]
CARTE["MaxY"] = CARTE["MinY"] + (CARTE["SideY"] - 1) * CARTE["StepM"]
# La largeur du fondu des sapins : lue dans le jeu, pour la meme raison.
CARTE["FadeM"] = float(re.search(r"\bFadeM = ([0-9.]+)", open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../Source/Offroad/OffroadForest.h"), encoding="utf-8").read()).group(1))


def carte(code):
    # Remplace @MinX, @GarageAltM... par leur valeur.
    return re.sub(r"@([A-Za-z]+)", lambda m: "(%.1f)" % CARTE[m.group(1)], code)


FOLDER = "/Game/Materials"


def new_material(name):
    path = FOLDER + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def node(mat, kind, x, y, **props):
    made = LIB.create_material_expression(mat, kind, x, y)
    for key, value in props.items():
        made.set_editor_property(key, value)
    return made


def link(a, out, b, name):
    if not LIB.connect_material_expressions(a, out, b, name):
        raise RuntimeError("lien impossible vers " + name + ", entrees : " + str(LIB.get_material_expression_input_names(b)))


def out(a, prop):
    if not LIB.connect_material_property(a, "", prop):
        raise RuntimeError("sortie impossible " + str(prop))


def custom(mat, code, kind, sources, y):
    inputs = []
    for name in sources:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        inputs.append(pin)
    made = node(mat, unreal.MaterialExpressionCustom, -300, y, code=carte(code), output_type=kind, inputs=inputs)
    for name, (source, pin) in sources.items():
        link(source, pin, made, name)
    return made


def scalar(mat, name, value, y):
    return node(mat, unreal.MaterialExpressionScalarParameter, -900, y, parameter_name=name, default_value=value)


def finish(mat, name):
    # Pour quelle position de carte ces materiaux sont faits : l'essai « depart » verifie que le jeu a la meme.
    folder = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + FOLDER.replace("/Game/", "")
    with open(folder + "/repere.txt", "w") as note:
        note.write("%.1f %.1f %.1f" % (CARTE["MinX"], CARTE["MinY"], CARTE["GarageAltM"]))
    LIB.recompile_material(mat)
    if not unreal.EditorAssetLibrary.save_asset(FOLDER + "/" + name, only_if_is_dirty=False):
        raise RuntimeError("enregistrement impossible : " + name)
    unreal.log("MATERIAU OK : " + name)


def common(mat, wrapped=True):
    world = node(mat, unreal.MaterialExpressionWorldPosition, -1600, 0)
    if wrapped:
        # Les positions se comptent modulo 512 m : a 20 km du garage, le grain du sol reste net.
        part = node(mat, unreal.MaterialExpressionDivide, -1450, 0, const_b=51200.0)
        link(world, "", part, "A")
        rest = node(mat, unreal.MaterialExpressionFrac, -1300, 0)
        link(part, "", rest, "")
        flat = node(mat, unreal.MaterialExpressionMultiply, -1150, 0, const_b=51200.0)
        link(rest, "", flat, "A")
    else:
        flat = node(mat, unreal.MaterialExpressionTruncateLWC, -1000, 0)
        link(world, "", flat, "")
    return flat, node(mat, unreal.MaterialExpressionVertexColor, -1000, 150), node(mat, unreal.MaterialExpressionTime, -1000, 700)


def plain_picture():
    # Une image de depart sans correction de couleur : le jeu met la vraie a sa place.
    for path in unreal.EditorAssetLibrary.list_assets("/Engine/EngineMaterials", recursive=False):
        found = unreal.load_asset(path)
        if isinstance(found, unreal.Texture2D) and not found.get_editor_property("srgb") and found.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_DEFAULT:
            unreal.log("Image neutre : " + path)
            return found
    raise RuntimeError("aucune image neutre")


def picture(mat, name, uv, y, color):
    sample = node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, y, parameter_name=name)
    sample.set_editor_property("texture", unreal.load_asset("/Engine/EngineResources/DefaultTexture") if color else plain_picture())
    sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if color else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    link(uv, "", sample, "UVs")
    return sample
