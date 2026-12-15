idf_component_register(SRCS "app_molecules.c" "mol_ui.c" "mol_render.c" "mg_gfx.c" "mg_fonts_data.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES esp-gsp
    PRIV_REQUIRES app_moldata)
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/gsp_bundle.cmake")
mosaico_gsp_add_ui_bundle(${COMPONENT_LIB} "ui/main.json")
