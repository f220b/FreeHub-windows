cmake_minimum_required(VERSION 3.21)   # $<TARGET_RUNTIME_DLLS>
project(FreeHub VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2)   # 6.8: FluentWinUI3, setColorScheme
find_package(LibtorrentRasterbar CONFIG REQUIRED)                  # vcpkg, ports/libtorrent overlay
qt_standard_project_setup(REQUIRES 6.8)

# libmpv from shinchiro's mpv-dev archive, unpacked into MPV_DIR with an MSVC import library made from the DLL
# (the archive ships only MinGW's libmpv.dll.a). CI does both; see .github/workflows/windows.yml.
# ponytail: Windows only; add a pkg-config branch for brew's mpv when the Mac dev build is set up.
set(MPV_DIR "${CMAKE_SOURCE_DIR}/deps/mpv" CACHE PATH "Unpacked mpv-dev archive with mpv.lib")
add_library(mpv SHARED IMPORTED)
set_target_properties(mpv PROPERTIES
    IMPORTED_LOCATION "${MPV_DIR}/libmpv-2.dll"
    IMPORTED_IMPLIB "${MPV_DIR}/mpv.lib"
    INTERFACE_INCLUDE_DIRECTORIES "${MPV_DIR}/include")

qt_add_executable(FreeHub WIN32 src/main.cpp)
qt_add_qml_module(FreeHub URI FreeHub VERSION 1.0 QML_FILES qml/Main.qml)
target_link_libraries(FreeHub PRIVATE Qt6::Quick Qt6::QuickControls2)

enable_testing()
add_executable(freehub_tests tests/freehub_tests.cpp)
target_link_libraries(freehub_tests PRIVATE LibtorrentRasterbar::torrent-rasterbar mpv)
add_custom_command(TARGET freehub_tests POST_BUILD   # libmpv-2.dll next to the test, so ctest can run it
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:freehub_tests> $<TARGET_FILE_DIR:freehub_tests>
    COMMAND_EXPAND_LISTS)
add_test(NAME freehub_tests COMMAND freehub_tests)
