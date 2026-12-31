cmake_minimum_required(VERSION 3.16)
project(places_launcher VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Concurrent Svg)

set(SOURCES
    src/main.cpp
    src/core/Settings.cpp
    src/core/Net.cpp
    src/core/Minecraft.cpp
    src/core/Java.cpp
    src/core/Auth.cpp
    src/core/Modrinth.cpp
    src/core/Zip.cpp
    src/ui/Theme.cpp
    src/ui/MainWindow.cpp
    src/ui/HomePage.cpp
    src/ui/DownloadPage.cpp
    src/ui/ModpackPage.cpp
    src/ui/AccountPage.cpp
    src/ui/SkinPage.cpp
    src/ui/SettingsPage.cpp
    resources/resources.qrc
)

set(HEADERS
    src/core/Models.h
    src/core/Settings.h
    src/core/Net.h
    src/core/Minecraft.h
    src/core/Java.h
    src/core/Auth.h
    src/core/Modrinth.h
    src/core/Zip.h
    src/ui/Theme.h
    src/ui/MainWindow.h
    src/ui/Pages.h
)

if(WIN32)
    list(APPEND SOURCES resources/app.rc)
endif()

add_executable(places-launcher WIN32 MACOSX_BUNDLE ${SOURCES} ${HEADERS})
target_include_directories(places-launcher PRIVATE src)
target_link_libraries(places-launcher PRIVATE Qt6::Widgets Qt6::Network Qt6::Concurrent Qt6::Svg)

if(APPLE)
    set_target_properties(places-launcher PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "places 启动器"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.moustache.places"
        MACOSX_BUNDLE_BUNDLE_VERSION "1.0.0"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0.0"
        MACOSX_BUNDLE_ICON_FILE "icon.icns")
endif()

install(TARGETS places-launcher
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin)