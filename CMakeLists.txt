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

# Консольная проверка ядра без GUI.
add_executable(grdecl_cli cli/grdecl_cli.cpp)
target_link_libraries(grdecl_cli PRIVATE grdecl_core)
set_target_properties(grdecl_cli PROPERTIES AUTOMOC OFF)

# Тесты ядра.
add_executable(test_zcorn tests/test_zcorn.cpp)
target_link_libraries(test_zcorn PRIVATE grdecl_core)
target_compile_definitions(test_zcorn PRIVATE GRDECL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
set_target_properties(test_zcorn PROPERTIES AUTOMOC OFF)

add_executable(test_parser tests/test_parser.cpp)
target_link_libraries(test_parser PRIVATE grdecl_core)
target_compile_definitions(test_parser PRIVATE GRDECL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
set_target_properties(test_parser PROPERTIES AUTOMOC OFF)

add_executable(test_print tests/test_print.cpp)
target_link_libraries(test_print PRIVATE grdecl_core)
set_target_properties(test_print PROPERTIES AUTOMOC OFF)

add_test(NAME zcorn COMMAND test_zcorn)
add_test(NAME parser COMMAND test_parser)
add_test(NAME print COMMAND test_print)

if(EXISTS "${CMAKE_SOURCE_DIR}/ach/ach.GRDECL")
    add_test(NAME cli_ach COMMAND grdecl_cli "${CMAKE_SOURCE_DIR}/ach/ach.GRDECL")
    set_tests_properties(cli_ach PROPERTIES PASS_REGULAR_EXPRESSION "mesh: 466936 cells")

    add_executable(test_print_ach tests/test_print_ach.cpp)
    target_link_libraries(test_print_ach PRIVATE grdecl_core)
    target_compile_definitions(test_print_ach PRIVATE GRDECL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    set_target_properties(test_print_ach PROPERTIES AUTOMOC OFF)
    add_test(NAME print_ach COMMAND test_print_ach)
endif()
