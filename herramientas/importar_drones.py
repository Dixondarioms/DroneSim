"""Importa a Unreal los drones preparados (Saved/Modelos/<clave>/normalizado.glb) en /Game/Drones/<clave>/SM_<clave>.

    UnrealEditor-Cmd DroneSim.uproject -ExecutePythonScript=herramientas/importar_drones.py -unattended

Solo importa los que faltan o cuyo .glb es más nuevo; con la variable DRONES_TODO=1 los rehace todos.
"""
import glob
import os

import unreal

EAL = unreal.EditorAssetLibrary
PROYECTO = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


def main():
    hechos = 0
    for normal in sorted(glob.glob(os.path.join(PROYECTO, "Saved", "Modelos", "d_*", "normalizado.glb"))):
        clave = os.path.basename(os.path.dirname(normal))
        destino = "/Game/Drones/" + clave
        final = "%s/SM_%s" % (destino, clave)
        marca = os.path.join(os.path.dirname(normal), "importado.txt")
        if (EAL.does_asset_exist(final) and os.path.exists(marca) and os.path.getmtime(marca) >= os.path.getmtime(normal)
                and not os.environ.get("DRONES_TODO")):
            continue
        if EAL.does_directory_exist(destino):
            EAL.delete_directory(destino)
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", normal)
        t.set_editor_property("destination_path", destino)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", True)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
        mallas = []
        for ruta in EAL.list_assets(destino, recursive=True):
            a = unreal.load_asset(ruta.split(".")[0])
            if isinstance(a, unreal.StaticMesh):
                mallas.append(a)
            elif isinstance(a, unreal.MaterialInstanceConstant):
                # el importador no respeta doubleSided: sin esto se ven huecos en hélices y piezas finas
                o = a.get_editor_property("base_property_overrides")
                o.set_editor_property("override_two_sided", True)
                o.set_editor_property("two_sided", True)
                a.set_editor_property("base_property_overrides", o)
                EAL.save_loaded_asset(a)
        if not mallas:
            unreal.log_warning("DRONESIM-IMPORTA %s: sin malla" % clave)
            continue
        mallas.sort(key=lambda m: -m.get_num_triangles(0))
        EAL.rename_asset(mallas[0].get_path_name().split(".")[0], final)
        with open(marca, "w") as f:
            f.write("ok")
        hechos += 1
        unreal.log("DRONESIM-IMPORTA %s -> %s (%d mallas, %d secciones)" % (clave, final, len(mallas), mallas[0].get_num_sections(0)))
    unreal.log("DRONESIM-IMPORTA fin: %d importados" % hechos)


main()
unreal.SystemLibrary.quit_editor()
