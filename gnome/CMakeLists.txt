# GNOME support for the Outline VPN: the libnm editor plugin, the editor for
# GTK3 (nm-connection-editor, GNOME Settings up to 41) and GTK4 (GNOME
# Settings 42 and later), and the auth dialog. See docs/gnome.md.
cmake_minimum_required(VERSION 3.22)
project(network-manager-outline-gnome LANGUAGES C)

include(GNUInstallDirs)
include(CTest)
find_package(PkgConfig REQUIRED)

pkg_check_modules(LIBNM REQUIRED IMPORTED_TARGET libnm>=1.36)
pkg_check_modules(GTK3 IMPORTED_TARGET gtk+-3.0 libnma>=1.8)
pkg_check_modules(GTK4 IMPORTED_TARGET gtk4 libnma-gtk4>=1.10)

option(WITH_GTK3 "GTK3 editor and the auth dialog" ${GTK3_FOUND})
option(WITH_GTK4 "GTK4 editor" ${GTK4_FOUND})
if(WITH_GTK3 AND NOT GTK3_FOUND)
    message(FATAL_ERROR "WITH_GTK3 needs gtk+-3.0 and libnma (libgtk-3-dev, libnma-dev)")
endif()
if(WITH_GTK4 AND NOT GTK4_FOUND)
    message(FATAL_ERROR "WITH_GTK4 needs gtk4 and libnma-gtk4 (libgtk-4-dev, libnma-gtk4-dev)")
endif()
message(STATUS "GTK3 editor and auth dialog: ${WITH_GTK3}; GTK4 editor: ${WITH_GTK4}")

# Where libnm looks for VPN editor plugins (the .name file names it by full path).
set(NM_PLUGIN_DIR ${CMAKE_INSTALL_FULL_LIBDIR}/NetworkManager CACHE PATH "VPN editor plugin directory")

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_VISIBILITY_PRESET hidden)
add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
# All libraries in one directory, as installed: the plugin loads the editors
# from its own directory, which the tests rely on.
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_library(outline-utils STATIC src/outline-utils.c)
set_target_properties(outline-utils PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(outline-utils PUBLIC src)
target_link_libraries(outline-utils PUBLIC PkgConfig::LIBNM)

# The libnm plugin, without GTK: also used by nmcli (import, export).
add_library(nm-vpn-plugin-outline MODULE src/nm-outline-editor-plugin.c)
target_link_libraries(nm-vpn-plugin-outline PRIVATE outline-utils ${CMAKE_DL_LIBS})
target_link_options(nm-vpn-plugin-outline PRIVATE -Wl,--no-undefined)
# Components: "libnm" (the plugin, packaged with the service) and "gnome"
# (GTK: editors, auth dialog).
install(TARGETS nm-vpn-plugin-outline DESTINATION ${NM_PLUGIN_DIR} COMPONENT libnm)

if(WITH_GTK3)
    add_library(nm-vpn-plugin-outline-editor MODULE src/nm-outline-editor.c)
    target_link_libraries(nm-vpn-plugin-outline-editor PRIVATE outline-utils PkgConfig::GTK3)
    target_link_options(nm-vpn-plugin-outline-editor PRIVATE -Wl,--no-undefined)
    install(TARGETS nm-vpn-plugin-outline-editor DESTINATION ${NM_PLUGIN_DIR} COMPONENT gnome)

    add_executable(nm-outline-auth-dialog auth-dialog/main.c)
    target_link_libraries(nm-outline-auth-dialog PRIVATE outline-utils PkgConfig::GTK3)
    install(TARGETS nm-outline-auth-dialog DESTINATION ${CMAKE_INSTALL_LIBEXECDIR} COMPONENT gnome)
endif()

if(WITH_GTK4)
    add_library(nm-gtk4-vpn-plugin-outline-editor MODULE src/nm-outline-editor.c)
    target_link_libraries(nm-gtk4-vpn-plugin-outline-editor PRIVATE outline-utils PkgConfig::GTK4)
    target_link_options(nm-gtk4-vpn-plugin-outline-editor PRIVATE -Wl,--no-undefined)
    install(TARGETS nm-gtk4-vpn-plugin-outline-editor DESTINATION ${NM_PLUGIN_DIR} COMPONENT gnome)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
