cmake_minimum_required(VERSION 3.16)
project(grdecl_viewer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON) # Автоматическая обработка сигналов/слотов Qt

# Ищем библиотеки
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(VTK REQUIRED COMPONENTS
    CommonCore
    CommonDataModel
    RenderingCore
    RenderingOpenGL2
    InteractionStyle
    GUISupportQt
)

enable_testing()

# Ядро без Qt/VTK: парсер, геометрия, экспортёры.
add_subdirectory(grdecl_core)

# GUI на Qt6 + VTK.
add_executable(grdecl_viewer
    main.cpp
    src/main_window/main_window.cpp
)

target_include_directories(grdecl_viewer PRIVATE ${CMAKE_SOURCE_DIR}/src)

target_link_libraries(grdecl_viewer PRIVATE
    grdecl_core
    Qt6::Widgets
    ${VTK_LIBRARIES}
)

# Это нужно для того, чтобы VTK понимал Qt (в новых версиях VTK)
vtk_module_autoinit(
    TARGETS grdecl_viewer
    MODULES ${VTK_LIBRARIES}
)

# Тест корректности индексации ZCORN и геометрии corner-point.
add_executable(test_zcorn tests/test_zcorn.cpp)
target_link_libraries(test_zcorn PRIVATE grdecl_core)
target_compile_definitions(test_zcorn PRIVATE GRDECL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
set_target_properties(test_zcorn PROPERTIES AUTOMOC OFF)

add_test(NAME zcorn COMMAND test_zcorn)
