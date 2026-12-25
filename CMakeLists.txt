cmake_minimum_required(VERSION 3.20)
project(pet-player VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

include(GNUInstallDirs)
include(CTest)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
find_package(ZLIB REQUIRED)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(MPV QUIET IMPORTED_TARGET mpv)
endif()
if(NOT MPV_FOUND)
    find_path(MPV_INCLUDE_DIR mpv/client.h REQUIRED)
    find_library(MPV_LIBRARY NAMES mpv REQUIRED)
    add_library(MPV_FALLBACK INTERFACE)
    target_include_directories(MPV_FALLBACK INTERFACE ${MPV_INCLUDE_DIR})
    target_link_libraries(MPV_FALLBACK INTERFACE ${MPV_LIBRARY})
    set(MPV_TARGET MPV_FALLBACK)
else()
    set(MPV_TARGET PkgConfig::MPV)
endif()
find_package(X11 REQUIRED)

set(PET_PLAYER_CORE_SOURCES
    src/MpvController.cpp
    src/TitleBar.cpp
    src/ControlBar.cpp
    src/SeekBar.cpp
    src/VideoWidget.cpp
    src/ControlPanelF7.cpp
    src/PlaylistWindowF8.cpp
    src/PreferencesDialogF5.cpp
    src/ContextMenu.cpp
    src/Dialogs.cpp
    src/MainWindow.cpp
    src/M3uParser.cpp
    src/SubtitleFetcher.cpp
    # Headers listed explicitly so AUTOMOC processes all Q_OBJECT declarations cleanly
    src/MpvController.h
    src/TitleBar.h
    src/ControlBar.h
    src/SeekBar.h
    src/VideoWidget.h
    src/IdlePlaceholder.h
    src/ControlPanelF7.h
    src/PlaylistWindowF8.h
    src/PreferencesDialogF5.h
    src/ContextMenu.h
    src/Dialogs.h
    src/MainWindow.h
    src/M3uParser.h
    src/SubtitleFetcher.h
    src/Theme.h
)

add_library(pet_player_core STATIC ${PET_PLAYER_CORE_SOURCES})
target_include_directories(pet_player_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(pet_player_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    ZLIB::ZLIB
    ${MPV_TARGET}
    X11::X11
)
target_compile_options(pet_player_core PRIVATE -Wall -Wextra -Wno-unused-parameter)

add_executable(pet-player src/main.cpp)
target_link_libraries(pet-player PRIVATE pet_player_core)
target_compile_options(pet-player PRIVATE -Wall -Wextra -Wno-unused-parameter)

# Install rules (respects DESTDIR and CMAKE_INSTALL_PREFIX)
install(TARGETS pet-player
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(FILES packaging/io.github.alemran0.PetPlayer.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)

install(FILES packaging/io.github.alemran0.PetPlayer.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
)

install(FILES resources/icons/io.github.alemran0.PetPlayer.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

foreach(ICON_SIZE 64 128 256 512)
    install(FILES resources/icons/hicolor/${ICON_SIZE}x${ICON_SIZE}/apps/io.github.alemran0.PetPlayer.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${ICON_SIZE}x${ICON_SIZE}/apps
    )
endforeach()

# Automated tests
if(BUILD_TESTING)
    add_executable(test_pet_player tests/cpp/test_pet_player.cpp)
    target_link_libraries(test_pet_player PRIVATE pet_player_core)
    target_compile_options(test_pet_player PRIVATE -Wall -Wextra -Wno-unused-parameter)
    add_test(NAME pet_player_cpp_tests COMMAND test_pet_player)
    set_tests_properties(pet_player_cpp_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
