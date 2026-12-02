cmake_minimum_required(VERSION 3.21)

project(DunDun VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick Qml)

qt_standard_project_setup()

qt_add_executable(DunDun WIN32
    src/main.cpp
)

qt_add_qml_module(DunDun
    URI DunDun
    VERSION 1.0
    QML_FILES
        qml/Main.qml
)

target_link_libraries(DunDun PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Qml
)

if (MSVC)
    target_compile_options(DunDun PRIVATE /utf-8)
endif()

set_target_properties(DunDun PROPERTIES
    WIN32_EXECUTABLE TRUE
)
