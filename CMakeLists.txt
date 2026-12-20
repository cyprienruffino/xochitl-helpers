# For AppLoad apps, which add this repo as a git submodule (xochitl-helpers/):
#
#   add_subdirectory(xochitl-helpers)
#   target_link_libraries(entry PRIVATE XochitlHelpers::backend)
#
# gives the backend its headers (#include "pen_strokes.h"...). The QML
# components go in the app's application.qrc, beside its own ui/ files:
#
#   <file alias="ui/NativeInk.qml">xochitl-helpers/qml/NativeInk.qml</file>
#
# (The xovi extension, in extension/, is built by package.nix instead.)
cmake_minimum_required(VERSION 3.16)
project(xochitl-helpers LANGUAGES NONE)

add_library(xochitl-helpers-backend INTERFACE)
add_library(XochitlHelpers::backend ALIAS xochitl-helpers-backend)
target_include_directories(xochitl-helpers-backend INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/backend)
