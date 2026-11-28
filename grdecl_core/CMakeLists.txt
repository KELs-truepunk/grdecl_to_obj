add_library(grdecl_core STATIC
    src/parser/parser.cpp
    src/grid_builder/grid_builder.cpp
    src/obj_exporter/obj_exporter.cpp
    src/obj_exporter_legacy/obj_exporter_legacy.cpp
    src/stl_exporter/stl_exporter.cpp
    src/ply_exporter/ply_exporter.cpp
    src/vtk_exporter/vtk_exporter.cpp
    src/vtu_exporter/vtu_exporter.cpp
    src/print/marching_tetrahedra.cpp
    src/print/stl_writer.cpp
    src/print/print_pipeline.cpp
)

target_include_directories(grdecl_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(grdecl_core PUBLIC cxx_std_17)

set_target_properties(grdecl_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC OFF
)
