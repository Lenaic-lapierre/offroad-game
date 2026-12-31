# Range les scans de Decor/Source dans Content/Decor : couches de sol, sapins, herbe, fleurs, rochers.
# Lancer Tools/make-decor.sh, pas ce fichier directement. Une seule fois : les materiaux sont dans make_styles.py.
import glob
import os
import unreal

ROOT = os.environ["OFFROAD_ROOT"].replace("\\", "/")
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDIT = unreal.EditorAssetLibrary
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")


def bring(path, folder, name, options=None):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = path, folder, name
    task.automated, task.replace_existing, task.save = True, True, False
    if options:
        task.options = options
    TOOLS.import_asset_tasks([task])
    return [str(p) for p in task.imported_object_paths]


def picture(path, folder, name, kind):
    found = bring(path, folder, name)
    if not found:
        raise RuntimeError("image illisible : " + path)
    t = unreal.load_asset(found[0])
    t.set_editor_property("srgb", kind == "couleur")
    settings = {"couleur": unreal.TextureCompressionSettings.TC_BC7, "relief": unreal.TextureCompressionSettings.TC_NORMALMAP,
                "couche": unreal.TextureCompressionSettings.TC_BC7, "gris": unreal.TextureCompressionSettings.TC_MASKS}[kind]
    t.set_editor_property("compression_settings", settings)
    if kind == "relief" and "_gl_" in path:
        t.set_editor_property("flip_green_channel", True)
    EDIT.save_loaded_asset(t)
    return t


def layers():
    for letter, name, kind in (("c", "Couleurs", "couleur"), ("r", "Reliefs", "couche")):
        parts = [picture(p, "/Game/Decor/Couches", "T_" + os.path.basename(p)[:-4], kind) for p in sorted(glob.glob(ROOT + "/Intermediate/Couches/" + letter + "_*.png"))]
        path = "/Game/Decor/T_" + name
        if EDIT.does_asset_exist(path):
            EDIT.delete_asset(path)
        whole = TOOLS.create_asset("T_" + name, "/Game/Decor", unreal.Texture2DArray, unreal.Texture2DArrayFactory())
        whole.set_editor_property("source_textures", parts)
        whole.set_editor_property("srgb", kind == "couleur")
        whole.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
        whole.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
        whole.set_editor_property("address_y", unreal.TextureAddress.TA_WRAP)
        EDIT.save_loaded_asset(whole)
        unreal.log("DECOR OK : %s, %d couches" % (path, len(parts)))
    # Les images separees ne servent plus.
    EDIT.delete_directory("/Game/Decor/Couches")


def model(name):
    folder = "/Game/Decor/" + name
    for p in sorted(glob.glob(ROOT + "/Decor/Source/" + name + "/textures/*")):
        short = os.path.basename(p).rsplit(".", 1)[0]
        if "_disp_" in short or "_mask_" in short:
            continue
        picture(p, folder, "T_" + short, "couleur" if "_diff_" in short else "relief" if "_nor_" in short else "gris")
    ui = unreal.FbxImportUI()
    ui.import_mesh, ui.import_materials, ui.import_textures, ui.import_as_skeletal = True, False, False, False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    ui.automated_import_should_detect_type = False
    data = ui.static_mesh_import_data
    data.combine_meshes, data.auto_generate_collision, data.generate_lightmap_u_vs = False, False, False
    data.set_editor_property("build_nanite", True)
    data.set_editor_property("transform_vertex_to_absolute", True)
    for path in bring(glob.glob(ROOT + "/Decor/Source/" + name + "/*.fbx")[0], folder, "", ui):
        mesh = unreal.load_asset(path)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        box = mesh.get_bounds()
        unreal.log("DECOR OK : %s, %d triangles, demi-taille %.0f %.0f %.0f, centre %.0f %.0f %.0f, matieres %s" % (
            path, mesh.get_num_triangles(0), box.box_extent.x, box.box_extent.y, box.box_extent.z, box.origin.x, box.origin.y, box.origin.z, [str(m.material_slot_name) for m in mesh.static_materials]))
        EDIT.save_loaded_asset(mesh)


wanted = os.environ.get("OFFROAD_DECOR", "couches grass_medium_01 grass_medium_02 dandelion_01 celandine_01 boulder_01 rock_moss_set_01 tree_stump_01 fir_sapling_medium fir_tree_01").split()
for one in wanted:
    try:
        layers() if one == "couches" else model(one)
    except Exception as why:
        unreal.log_error("DECOR : ECHEC : %s : %s" % (one, why))
unreal.log("DECOR FINI")
