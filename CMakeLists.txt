cmake_minimum_required(VERSION 3.16)
project(grdecl_viewer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# GUI не нужен для сборки ядра и DLL для Petrel: на Windows Qt/VTK не ставим.
option(GRDECL_BUILD_GUI "Build Qt6/VTK viewer" ON)

if(GRDECL_BUILD_GUI)
    set(CMAKE_AUTOMOC ON) # Автоматическая обработка сигналов/слотов Qt
    set(CMAKE_AUTORCC ON) # resources.qrc: шрифт Nunito Sans и стиль QSS
    find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)
    find_package(VTK REQUIRED COMPONENTS
        CommonCore
        CommonDataModel
        RenderingCore
        RenderingOpenGL2
        RenderingAnnotation
        InteractionStyle
        InteractionWidgets
        GUISupportQt
    )
endif()

enable_testing()

# Полигонизация по z-слоям распараллелена std::thread. На MSVC дополнительная
# библиотека не нужна, на Linux — это -pthread.
find_package(Threads REQUIRED)

# Ядро без Qt/VTK: парсер, геометрия, экспортёры.
add_subdirectory(libs/grdecl_core)
target_link_libraries(grdecl_core_objects PUBLIC Threads::Threads)
target_link_libraries(grdecl_core PUBLIC Threads::Threads)

# DLL с плоским C API для P/Invoke из Ocean-плагина Petrel (только Windows).
if(WIN32)
    add_library(grdecl_core_shared SHARED
        $<TARGET_OBJECTS:grdecl_core_objects>
        libs/grdecl_core/src/c_api/grdecl_c_api.cpp
    )
    target_include_directories(grdecl_core_shared PUBLIC
        ${CMAKE_SOURCE_DIR}/libs/grdecl_core/include
    )
    target_compile_features(grdecl_core_shared PUBLIC cxx_std_17)
    target_compile_definitions(grdecl_core_shared PRIVATE GRDECL_CORE_SHARED)
    target_link_libraries(grdecl_core_shared PUBLIC Threads::Threads)
    set_target_properties(grdecl_core_shared PROPERTIES
        OUTPUT_NAME grdecl_core
        AUTOMOC OFF
    )
endif()

# GUI на Qt6 + VTK.
if(GRDECL_BUILD_GUI)
    add_executable(grdecl_viewer
        apps/qt_viewer/main.cpp
        apps/qt_viewer/src/main_window/main_window.cpp
        apps/qt_viewer/resources/resources.qrc
    )

    target_include_directories(grdecl_viewer PRIVATE
        ${CMAKE_SOURCE_DIR}/apps/qt_viewer/src
    )

    target_link_libraries(grdecl_viewer PRIVATE
        grdecl_core
        Qt6::Widgets
        Qt6::Concurrent
        ${VTK_LIBRARIES}
    )

    # Это нужно для того, чтобы VTK понимал Qt (в новых версиях VTK)
    vtk_module_autoinit(
        TARGETS grdecl_viewer
        MODULES ${VTK_LIBRARIES}
    )

    # Установка в плоский каталог: рядом с exe лежат Qt/VTK DLL после
    # windeployqt. Используется installer/GrdeclViewer.iss и portable ZIP.
    install(TARGETS grdecl_viewer
        RUNTIME DESTINATION .
        BUNDLE DESTINATION .
    )
    install(FILES
        ${CMAKE_SOURCE_DIR}/README.md
        ${CMAKE_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
        DESTINATION .
    )
    install(FILES
        ${CMAKE_SOURCE_DIR}/apps/qt_viewer/resources/licenses/NunitoSans-OFL.txt
        DESTINATION licenses
    )
endif()

# Консольная проверка ядра без GUI.
add_executable(grdecl_cli apps/cli/grdecl_cli.cpp)
target_link_libraries(grdecl_cli PRIVATE grdecl_core)
set_target_properties(grdecl_cli PROPERTIES AUTOMOC OFF)

# Замер времени по стадиям + контрольная сумма результата (детерминизм).
add_executable(grdecl_bench apps/cli/grdecl_bench.cpp)
target_link_libraries(grdecl_bench PRIVATE grdecl_core)
set_target_properties(grdecl_bench PROPERTIES AUTOMOC OFF)

# Пакетный экспорт печатной модели в STL/OBJ/PLY без Petrel и GUI.
add_executable(grdecl_export apps/cli/grdecl_export.cpp)
target_link_libraries(grdecl_export PRIVATE grdecl_core)
set_target_properties(grdecl_export PROPERTIES AUTOMOC OFF)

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

add_executable(test_editor tests/test_editor.cpp)
target_link_libraries(test_editor PRIVATE grdecl_core)
set_target_properties(test_editor PROPERTIES AUTOMOC OFF)

add_executable(test_c_api tests/test_c_api.cpp)
target_link_libraries(test_c_api PRIVATE grdecl_core)
set_target_properties(test_c_api PROPERTIES AUTOMOC OFF)

add_test(NAME zcorn COMMAND test_zcorn)
add_test(NAME parser COMMAND test_parser)
add_test(NAME print COMMAND test_print)
add_test(NAME editor COMMAND test_editor)
add_test(NAME c_api COMMAND test_c_api)

if(EXISTS "${CMAKE_SOURCE_DIR}/ach/ach.GRDECL")
    add_test(NAME cli_ach COMMAND grdecl_cli "${CMAKE_SOURCE_DIR}/ach/ach.GRDECL")
    set_tests_properties(cli_ach PROPERTIES PASS_REGULAR_EXPRESSION "mesh: 466936 cells")

    add_executable(test_print_ach tests/test_print_ach.cpp)
    target_link_libraries(test_print_ach PRIVATE grdecl_core)
    target_compile_definitions(test_print_ach PRIVATE GRDECL_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    set_target_properties(test_print_ach PROPERTIES AUTOMOC OFF)
    add_test(NAME print_ach COMMAND test_print_ach)

    add_test(NAME export_ach COMMAND grdecl_export
        "${CMAKE_SOURCE_DIR}/ach/ach.GRDECL"
        "${CMAKE_CURRENT_BINARY_DIR}/ach_export.stl")
    set_tests_properties(export_ach PROPERTIES
        PASS_REGULAR_EXPRESSION "saved 211664 triangles")
endif()
