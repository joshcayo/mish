cmake_minimum_required(VERSION 3.21)

project(mish VERSION 0.2.0 LANGUAGES CXX)

if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick Qml Concurrent Network)
qt_standard_project_setup(REQUIRES 6.5)

find_package(SFML 3 COMPONENTS Audio System REQUIRED)

# TagLib: use its CMake package when available, otherwise find it by hand
# (the Ubuntu / MSYS2 packages do not always ship a config file).
find_package(TagLib QUIET)
if(NOT TagLib_FOUND)
    find_path(TAGLIB_INCLUDE_DIR NAMES taglib/tag.h)
    find_library(TAGLIB_LIBRARY NAMES tag taglib)
    if(NOT TAGLIB_INCLUDE_DIR OR NOT TAGLIB_LIBRARY)
        message(FATAL_ERROR "TagLib not found. Install TagLib (for example libtag1-dev) or set TAGLIB_INCLUDE_DIR / TAGLIB_LIBRARY.")
    endif()
    add_library(TagLib::tag UNKNOWN IMPORTED)
    set_target_properties(TagLib::tag PROPERTIES
        IMPORTED_LOCATION "${TAGLIB_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${TAGLIB_INCLUDE_DIR}")
endif()

set(MISH_SOURCES
    src/main.cpp
    src/core/artprovider.cpp
    src/core/audioplayer.cpp
    src/core/library.cpp
    src/core/lyricsengine.cpp
    src/core/visualizeritem.cpp
    src/core/discordrpc.cpp
    src/core/videopack.cpp
    src/core/specialmedia.cpp
    src/core/mp3fallback.cpp
)

set(MISH_QML_FILES
    src/qml/Main.qml
    src/qml/App.qml
    src/qml/Theme.qml
    src/qml/Icons.js
    src/qml/Icon.qml
    src/qml/IconButton.qml
    src/qml/Cover.qml
    src/qml/Backdrop.qml
    src/qml/PillButton.qml
    src/qml/AlbumCard.qml
    src/qml/ArtistCard.qml
    src/qml/SeekBar.qml
    src/qml/VolumeSlider.qml
    src/qml/EqSlider.qml
    src/qml/PlayPauseButton.qml
    src/qml/SidebarItem.qml
    src/qml/EqBars.qml
    src/qml/PlaylistRow.qml
    src/qml/SectionHeader.qml
    src/qml/SetupPage.qml
    src/qml/HomePage.qml
    src/qml/SongsPage.qml
    src/qml/AlbumsPage.qml
    src/qml/ArtistsPage.qml
    src/qml/AlbumDetailPage.qml
    src/qml/ArtistDetailPage.qml
    src/qml/SearchPage.qml
    src/qml/VisualizerPage.qml
    src/qml/SettingsPage.qml
    src/qml/PlayerBar.qml
    src/qml/NowPlayingOverlay.qml
    src/qml/QueuePanel.qml
    src/qml/Sidebar.qml
    src/qml/SpecialBackground.qml
    src/qml/ArtGradient.qml
    src/qml/LyricsPanel.qml
)

set_source_files_properties(src/qml/App.qml src/qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_executable(mish ${MISH_SOURCES})

target_include_directories(mish PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
)

qt_add_qml_module(mish
    URI Mish
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    QML_FILES ${MISH_QML_FILES}
)

file(GLOB MISH_ASSETS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    "assets/mishicon.png"
    "assets/homepagesayings.txt"
    "assets/fonts/Inter-*.ttf"
    "assets/fonts/DelaGothicOne-*.ttf"
    "assets/icons/*.svg"
    "assets/backgrounds/*.jpg"
    "assets/backgrounds/*.mishvid"
)
)
qt_add_resources(mish "mish_assets"
    PREFIX "/"
    BASE "assets"
    FILES ${MISH_ASSETS}
)

target_link_libraries(mish PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Qml
    Qt6::Concurrent
    Qt6::Network
    SFML::Audio
    SFML::System
    TagLib::tag
)

if(WIN32)
    target_link_libraries(mish PRIVATE winhttp)
elseif(UNIX AND NOT APPLE)
    find_package(CURL REQUIRED)
    target_link_libraries(mish PRIVATE CURL::libcurl)
endif()

set_target_properties(mish PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME "mish"
)

if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/resource.rc")
    target_sources(mish PRIVATE src/resource.rc)
endif()
