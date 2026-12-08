cmake_minimum_required(VERSION 3.16)
project(noname
    DESCRIPTION "Your immersive music player theater"
    LANGUAGES CXX
)

# the project name is...
add_compile_definitions(PROJECT_NAME="${PROJECT_NAME}")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

find_package(Qt6 6.10 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 ShaderTools QmlIntegration LinguistTools Concurrent)

find_package(SoundIo REQUIRED)

find_package(FFmpeg REQUIRED)

find_package(TagLib REQUIRED)

find_package(rapidfuzz REQUIRED)

find_package(ICU REQUIRED COMPONENTS i18n uc)

find_package(libjxl REQUIRED)

find_package(OpenMP)

find_package(CLI11 REQUIRED)

add_subdirectory(submodules/syrinc)

# compile qCDebug to nothing outside Debug builds (like Qt's own QT_NO_DEBUG).
# At directory-level: every static lib compiles its own qCDebug calls.
add_compile_definitions($<$<NOT:$<CONFIG:Debug>>:QT_NO_DEBUG_OUTPUT>)

qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)
qt_policy(SET QTP0005 NEW)

qt_standard_project_setup(
    REQUIRES 6.10
    I18N_SOURCE_LANGUAGE en
    I18N_TRANSLATED_LANGUAGES es
)

# Helper to reduce repetitive file(GLOB_RECURSE ...) boilerplate
function(module_sources out_var)
    set(files "")
    foreach(pattern IN LISTS ARGN)
        file(GLOB_RECURSE matched
            RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
            CONFIGURE_DEPENDS
            "${pattern}"
        )
        list(APPEND files ${matched})
    endforeach()
    set(${out_var} ${files} PARENT_SCOPE)
endfunction()


### Base build file listing


## C++ sources
module_sources(MEDIATYPES_SOURCES       "src/datamodels/mediatypes/*.cpp")
module_sources(MEDIASEQUENCES_SOURCES   "src/datamodels/sequences/*.cpp")
module_sources(LYRICSMANIFEST_SOURCES   "src/presenters/lyrics/*.cpp")
module_sources(PLAYERPRESENTER_SOURCES  "src/presenters/playerpresenter/*.cpp")
module_sources(PLAYQUEUE_SOURCES        "src/presenters/playqueue/*.cpp")
module_sources(WINDOWGEOMETRY_SOURCES   "src/presenters/windowgeometry/*.cpp")
module_sources(LOCALLIBRARY_SOURCES     "src/presenters/locallibrary/*.cpp")
module_sources(AUDIOENGINE_SOURCES      "src/audioengine/*.cpp" "src/audioengine/*.hpp")
module_sources(COVERS_SOURCES           "src/covers/*.cpp")
module_sources(DEBUGTOOLS_SOURCES       "src/debug/*.cpp")
module_sources(CONFIGURATION_SOURCES    "src/configuration/*.cpp")
module_sources(DISKIO_SOURCES           "src/diskio/*.cpp")
module_sources(SONGFACTORY_SOURCES      "src/ingest/songfactory/*.cpp")
module_sources(MEDIAFILTER_SOURCES      "src/transforms/filter/*.cpp")
module_sources(MEDIASORT_SOURCES        "src/transforms/sort/*.cpp")
module_sources(MEDIASHUFFLE_SOURCES     "src/transforms/shuffle/*.cpp")
module_sources(TAGLIBLOGHOOK_SOURCES    "src/main/loghooks/taglib/*.cpp")
module_sources(FFMPEGLOGHOOK_SOURCES    "src/main/loghooks/ffmpeg/*.cpp")

## QML files

module_sources(PLAYER_QMLS        "src/qml/theater/*.qml")
module_sources(BROWSER_QMLS       "src/qml/browser/*.qml")
module_sources(UIPRIMITIVES_QMLS  "src/qml/primitives/*.qml")
module_sources(EFFECTS_QMLS       "src/qml/effects/*.qml")
module_sources(LISTINGS_QMLS      "src/qml/listings/*.qml")
module_sources(MAINWINDOW_QMLS    "src/qml/mainwindow/*.qml")

# otherwise Qt gets grumpy
set_source_files_properties(
    "src/qml/primitives/Animations.qml"
    "src/qml/primitives/Keyboard.qml"
    "src/qml/primitives/Theme.qml"
    "src/qml/theater/delegates/Light.qml"
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE
)

## Shaders

module_sources(FRAGMENT_SHADERS "src/shaders/*.frag")

## Process hooks

## Some libraries do per process stuff.
add_library(taglibloghook STATIC ${TAGLIBLOGHOOK_SOURCES})
target_link_libraries(taglibloghook PRIVATE Qt6::Core)
target_include_directories(taglibloghook
    PRIVATE src/main/loghooks/taglib
    PUBLIC src/main/loghooks)

add_library(ffmpegloghook STATIC ${FFMPEGLOGHOOK_SOURCES})
target_link_libraries(ffmpegloghook PRIVATE Qt6::Core)
target_include_directories(ffmpegloghook
    PRIVATE src/main/loghooks/ffmpeg
    PUBLIC src/main/loghooks)

### C++ Modules

## --- Core domain and basic data structures

qt_add_qml_module(mediatypes
    STATIC
    URI Player.MediaTypes

    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/datamodels/mediatypes/mediatypes_qml.hpp"
        ${MEDIATYPES_SOURCES}

    # comment on how linking works: anything that does not explicitly import the "Player.MediaTypes"
    # URI by itself won't link mediatypesplugin (QML backing target) and thus won't link anything
    # related to QML itself as per official documentation, so there's no dependency violation here.
    # Instantiated as a module to ensure type registration works on QML side.

    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Player/MediaTypes"
)

target_link_libraries(mediatypes
    PUBLIC
        Qt6::Core
)

target_include_directories(mediatypes
    PUBLIC
        src/datamodels/mediatypes
)

# Concatenation and natural cumulation and flow of basic mediatypes
# qml naturally deals with sequences to keep track, hence qt_add_qml_module
qt_add_qml_module(mediasequences
    STATIC
    URI Player.MediaSequences
    DEPENDENCIES
        Player.MediaTypes
    SOURCES
        ${MEDIASEQUENCES_SOURCES}
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Player/MediaSequences"
)

target_link_libraries(mediasequences
    PUBLIC
        mediatypes

    PRIVATE
        Qt6::Core
        rolecompiler

        mediasort

        locallibrary_in # for the shortcut in mediafilter_in
)

target_include_directories(mediasequences
    PUBLIC
        src/datamodels/sequences # to make qmltyperegistrar happy
)

target_compile_definitions(mediasequences PRIVATE QT_NO_URL_CAST_FROM_STRING)

# --- Filters and transforms of media sequences

qt_add_qml_module (mediafilter
    STATIC
    URI Player.MediaFilter
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/virtual/mediafilter.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/mediafilterproxy.hpp"
        ${MEDIAFILTER_SOURCES}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/MediaFilter"
)

target_link_libraries(mediafilter
    PUBLIC
        mediafilter_in
        mediatypes

    PRIVATE
        locallibrary_in

        mediatransformslogging
        mediasequences
        mediasort

        Qt6::Core
        Qt6::QmlIntegration
)

target_include_directories(mediafilter
    PUBLIC
        src/transforms/filter
    PRIVATE
        src/interfaces/qmlproxies # registrar resolves proxy headers by bare name
)

add_library(mediafilter_in INTERFACE)
target_include_directories(mediafilter_in INTERFACE src/interfaces)
target_link_libraries(mediafilter_in INTERFACE Qt6::Core mediatypes)

qt_add_qml_module (mediasort
    STATIC
    URI Player.MediaSort
    SOURCES
        ${MEDIASORT_SOURCES}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/MediaSort"
)

target_link_libraries(mediasort
    PUBLIC
        mediatypes

    PRIVATE
        Qt6::Core
        Qt6::QmlIntegration
)

target_include_directories(mediasort
    PUBLIC
        src/transforms/sort
)

qt_add_qml_module (mediashuffle
    STATIC
    URI Player.MediaShuffle
    SOURCES
        ${MEDIASHUFFLE_SOURCES}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/MediaShuffle"
)

target_link_libraries(mediashuffle
    PUBLIC
        mediatypes

    PRIVATE
        Qt6::Core
        Qt6::QmlIntegration
)

target_include_directories(mediashuffle
    PUBLIC
        src/transforms/shuffle
)

add_library (mediatransformslogging STATIC src/transforms/logging/loggingcategory.cpp)
target_link_libraries (mediatransformslogging PRIVATE Qt6::Core)
target_include_directories (mediatransformslogging PUBLIC src/transforms/logging)

# --- Pure I/O Tooling

# Basic misc disk operations - operates with text files and defining standard path schemes

add_library(diskio STATIC
    ${DISKIO_SOURCES}
)

target_link_libraries(diskio
    PRIVATE
        Qt6::Core
)

target_include_directories(diskio
    PUBLIC
        src/diskio
)

# Configuration, caching and all settings the player needs to remember from boot time
add_library(configuration STATIC
    ${CONFIGURATION_SOURCES}
)

target_link_libraries(configuration
    PUBLIC
        configuration_in

    PRIVATE
        Qt6::Core

        diskio
)

target_include_directories(configuration
    PUBLIC
        src/configuration
)


add_library(configuration_in INTERFACE)
target_include_directories(configuration_in INTERFACE src/interfaces)
target_link_libraries(configuration_in INTERFACE Qt6::Core)

# --- Data ingest - data and metadata preprocessing

# The Song factory - enables extracting metadata, media and covers from tracks themselves
# performs direct I/O with audio files

add_library(songfactory STATIC
    ${SONGFACTORY_SOURCES}
)

target_link_libraries(songfactory
    PRIVATE
        FFmpeg::avcodec
        FFmpeg::avformat
        FFmpeg::avutil
        FFmpeg::swscale
        TagLib::tag

        mediatypes
        taglibloghook
)

target_include_directories(songfactory
    PUBLIC
        src/ingest/songfactory
)


# --- Tooling - serialization and boilerplate reduction

# The debugging tools - mostly type serialization to console

add_library(debugtools STATIC
    ${DEBUGTOOLS_SOURCES}
)

target_link_libraries(debugtools
    PRIVATE
        mediatypes
        mediasequences
)

target_include_directories(debugtools
    PUBLIC
        src/debug
)


# List model role compiler - easy declaration of qml roles with header only files

add_library(rolecompiler INTERFACE)

target_include_directories(rolecompiler
    INTERFACE
        src/datamodels/rolecompiler

)

# Statically bake ever changing strings

add_library(constexprstrings INTERFACE)

target_include_directories(constexprstrings
    INTERFACE
        src/datamodels/constexprstrings
)


## --- Sound I/O

add_library(audioengine STATIC
    ${AUDIOENGINE_SOURCES}
)

target_link_libraries(audioengine
    PUBLIC
        audioengine_in # its interface

    PRIVATE
        SoundIo::SoundIo
        FFmpeg::avcodec
        FFmpeg::avformat
        FFmpeg::avutil
        FFmpeg::swresample

        ffmpegloghook
)

target_include_directories(audioengine
    PUBLIC
        src/audioengine
)

if(OpenMP_FOUND)
    target_link_libraries(audioengine PRIVATE OpenMP::OpenMP_CXX)
endif()


add_library(audioengine_in INTERFACE)
target_include_directories(audioengine_in INTERFACE src/interfaces)
target_link_libraries(audioengine_in INTERFACE Qt6::Core mediatypes constexprstrings)



## --- Local live storage modules - alive in memory ready to consume

# All of your collection of tracks this player has currently knowledge of
qt_add_qml_module(locallibrary
    STATIC
    URI Player.LocalLibrary

    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/locallibraryproxy.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/playlistslistproxy.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/shortcutslistproxy.hpp"
        ${LOCALLIBRARY_SOURCES}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/LocalLibrary"
)

target_link_libraries (locallibrary
    PUBLIC
        locallibrary_in
        playlistslist_in
        shortcutslist_in

        mediasequences

    PRIVATE
        diskio
        configuration_in
        mediasort
        rolecompiler
        songfactory # local library interface, needs to load the tracks metadata

        rapidfuzz::rapidfuzz

        # nfkd and translit for search
        ICU::i18n
        ICU::uc
)

target_include_directories(locallibrary
    PUBLIC
        src/presenters/locallibrary
    PRIVATE
        src/interfaces/qmlproxies # registrar resolves proxy headers by bare name
)

add_library(locallibrary_in INTERFACE)
target_include_directories(locallibrary_in INTERFACE src/interfaces)
target_link_libraries(locallibrary_in INTERFACE Qt6::Core mediatypes constexprstrings)

add_library(playlistslist_in INTERFACE)
target_include_directories(playlistslist_in INTERFACE src/interfaces)
target_link_libraries(playlistslist_in INTERFACE Qt6::Core mediatypes constexprstrings)

add_library(shortcutslist_in INTERFACE)
target_include_directories(shortcutslist_in INTERFACE src/interfaces)
target_link_libraries(shortcutslist_in INTERFACE Qt6::Core mediatypes constexprstrings)


# Covers - where your vision lives, use the interface to register your cover on memory cache to display on any QML
add_library(covers STATIC
    ${COVERS_SOURCES}
)

target_link_libraries(covers
    PUBLIC
        Qt6::Quick

        coverstorage_in

    PRIVATE
        Qt6::Gui
        Qt6::Concurrent

        diskio
        mediatypes
        configuration_in

        libjxl::libjxl

        FFmpeg::avcodec
        FFmpeg::avformat
        FFmpeg::avutil
        FFmpeg::swscale

        ffmpegloghook
)

target_include_directories(covers
    PUBLIC
        src/covers
)

target_compile_definitions(covers
    PRIVATE QT_NO_URL_CAST_FROM_STRING
)

add_library(coverstorage_in INTERFACE)
target_include_directories(coverstorage_in INTERFACE src/interfaces)
target_link_libraries(coverstorage_in INTERFACE Qt6::Core Qt6::Gui)


## --- Context presenters: everything the GUI can control and needs to watch on real time

# Lyrics manifest - access the lyrics from your playing song anywhere

qt_add_qml_module(lyricsmanifest
    STATIC
    URI Player.LyricsManifest
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/lyricsmanifestproxy.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/lyrictypesproxy.hpp"
        ${LYRICSMANIFEST_SOURCES}
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Player/LyricsManifest"
)

target_link_libraries(lyricsmanifest
    PUBLIC
        lyricsmanifest_in

    PRIVATE
        Qt6::Core

        audioengine_in # track position, ask for current track if requested

        mediatypes
        rolecompiler

        # from syrinc
        lrc-core
        audio
)

target_include_directories(lyricsmanifest
    PUBLIC
        src/presenters/lyrics
    PRIVATE
        src/interfaces/qmlproxies # registrar resolves proxy headers by bare name
)

add_library(lyricsmanifest_in INTERFACE)
target_include_directories(lyricsmanifest_in INTERFACE src/interfaces)
target_link_libraries(lyricsmanifest_in INTERFACE Qt6::Core constexprstrings)


# What has played, what is playing and what is to be played

qt_add_qml_module(playqueue
    STATIC
    URI Player.PlayQueue
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/playqueueproxy.hpp"
        ${PLAYQUEUE_SOURCES}
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Player/PlayQueue"
)

target_link_libraries(playqueue
    PUBLIC
        playqueue_in

    PRIVATE
        audioengine_in # coordinates the progression and flow of the batch that's currently playing, controls what will play
        configuration_in

        mediasequences
        mediafilter
        mediashuffle
        songfactory # qml can drop tracks to the play queue graphically, needs to read them

        rolecompiler
)

target_include_directories(playqueue
    PUBLIC
        src/presenters/playqueue
    PRIVATE
        src/interfaces/qmlproxies # registrar resolves proxy headers by bare name
)

add_library(playqueue_in INTERFACE)
target_include_directories(playqueue_in INTERFACE src/interfaces)
target_link_libraries(playqueue_in INTERFACE Qt6::Core)


# Playback presentation - playback control through simple button and indicator bindings

qt_add_qml_module(playerpresenter
    STATIC
    URI Player.Presenter
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/playerpresenterproxy.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/virtual/playbackenums.hpp"
        ${PLAYERPRESENTER_SOURCES}
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Player/Presenter"
)

target_link_libraries(playerpresenter
    PUBLIC
        playerpresenter_in

    PRIVATE
        audioengine_in # only has control over what is currently playing, hands switches and playlist/queue progression to playqueue
        playqueue_in

        covers # temporary, for quick integration with lightness extraction

        configuration_in # load last volume from its save file
        mediatypes
)

target_include_directories(playerpresenter
    PUBLIC
        src/presenters/playerpresenter
    PRIVATE
        src/interfaces/qmlproxies # registrar resolves proxy headers by bare name
)


add_library(playerpresenter_in INTERFACE)
target_include_directories(playerpresenter_in INTERFACE src/interfaces)
target_link_libraries(playerpresenter_in INTERFACE Qt6::Core constexprstrings)



### The Graphical Interface

# Effects - any module depends on these to look nice

qt_add_qml_module(playereffects
    STATIC
    URI Player.Effects
    QML_FILES
        ${EFFECTS_QMLS}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/Effects"
)

qt_add_shaders(playereffects "_shaders"
    BATCHABLE
    PRECOMPILE
    OPTIMIZED
    GLSL "300 es,150"
    PREFIX "/shaders"
    BASE "src/shaders"
    FILES
        ${FRAGMENT_SHADERS}
)

include(BlueNoise)
set(BLUE_NOISE_TEXTURES_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/assets/textures/bluenoise")
blue_noise_texture(background_noise
    SIZE 256
    GENERATION_FORMAT gray8
    EXPORT_FORMAT rgba8
    EMBED_IN playereffects
)

# Primitives - basis of the style of the graphical view

qt_add_qml_module(uiprimitives
    STATIC
    URI Player.Primitives
    QML_FILES
        ${UIPRIMITIVES_QMLS}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/Primitives"
)

target_link_libraries(uiprimitives
    PUBLIC
        Qt6::Core
        Qt6::Quick
        Qt6::Qml
)

target_include_directories(uiprimitives
    PUBLIC
        src/presenters/basicdefinitions
)

# Media sequences - playlists, queues and shorcuts representations

# Listings - turning a song to logical pixels - basic tooling to display media metadata

qt_add_qml_module(listings
    STATIC
    URI Player.Listings
    QML_FILES
        ${LISTINGS_QMLS}
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Player/Listings"
)

target_link_libraries(listings
    PUBLIC
        playereffects
        uiprimitives
)


# The Player module
qt_add_qml_module(theater
    STATIC
    URI Player.Theater
    QML_FILES
        ${PLAYER_QMLS}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/Theater"
)

target_link_libraries(theater
    PUBLIC
        playerpresenter_in
        uiprimitives

    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::ShaderTools

        mediatypes
)

# The Start Page - your entry to the experience
qt_add_qml_module(browser
    STATIC
    URI Player.Browser
    QML_FILES
        ${BROWSER_QMLS}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/Browser"
)

target_link_libraries(browser
    PUBLIC
        listings
        locallibrary_in
        uiprimitives

        mediatypes
        mediatypesplugin

    PRIVATE
        Qt6::Quick
        Qt6::QuickControls2

        # qml modules
        playerpresenter
        playqueue
        uiprimitives
)

### General excecutable linking definitions

set(PLAYER_INCLUDE_DIRECTORIES
    src/presenters
)


### Executable building - composition root

# Actual main executable - the Player

qt_add_executable(${PROJECT_NAME}
    src/main/main.cpp
)

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        audioengine # to safely tear it down
        locallibrary # your entire collection
        lyricsmanifest
        playerpresenter
        playqueue
        configuration
        mediatypes
        mediafilter
        mediashuffle
        mediasort
        rolecompiler

        covers # every executable that features its own cover storage will feature this

        mainwindow # window decorations and such

        songfactory # MUST be able to shut down its thread pool if something goes wrong

        debugtools # printing
        constexprstrings # string baking

        # per process log hooks
        taglibloghook
        ffmpegloghook
)

qt_add_qml_module(mainwindow
    STATIC
    URI Player.App
    SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/windowgeometryproxy.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/listproxybase.hpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/interfaces/qmlproxies/objectproxybase.hpp"
        ${WINDOWGEOMETRY_SOURCES}
    QML_FILES
        ${MAINWINDOW_QMLS}
    OUTPUT_DIRECTORY
        "${CMAKE_CURRENT_BINARY_DIR}/Player/App"
)

target_link_libraries(mainwindow
    PRIVATE
        Qt6::Core
        Qt6::Quick
        Qt6::Qml

        configuration_in
)

target_include_directories(mainwindow
    PUBLIC
        src/presenters/windowgeometry
    PRIVATE
        src/interfaces/qmlproxies # registrar resolves proxy headers by bare name
)

qt_add_translations(${PROJECT_NAME}
    TS_FILE_BASE ${PROJECT_NAME}
    TS_OUTPUT_DIRECTORY src/translations
)

# Executable tests per module - filled with dummy data for easy development

if(PLAYER_BUILD_TESTS)
    add_executable(bluenoise_selftest src/tests/bluenoise_selftest.cpp)

    target_include_directories(bluenoise_selftest
        PRIVATE
            src/buildtime/bluenoise
    )

    qt_add_executable(backgroundgradinghelper
        src/tests/backgroundgradinghelper.cpp
    )

    target_link_libraries(backgroundgradinghelper
        PUBLIC
            theater
    )

    qt_add_executable(lightnesstest
        src/tests/lightness.cpp
    )

    target_link_libraries(lightnesstest
        PUBLIC
            covers
    )

    qt_add_executable(tooklabbw
        src/tests/tooklabbw.cpp
    )

    target_link_libraries(tooklabbw
        PRIVATE
            covers
            CLI11::CLI11
            Qt6::Concurrent
            FFmpeg::avutil # codecs.hpp / pixelformats.hpp expose AVPixelFormat; covers links FFmpeg PRIVATE
    )
endif()

if(ENABLE_QML_PROFILING)
    add_compile_definitions(QT_QML_DEBUG)
endif()


### Installation

# the player single binary

install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

# the desktop entry

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/main/entry.desktop.in"
    "${CMAKE_CURRENT_BINARY_DIR}/entry.desktop"
    @ONLY
)

install(FILES "${CMAKE_CURRENT_BINARY_DIR}/entry.desktop"
        DESTINATION "${CMAKE_INSTALL_FULL_DATADIR}/applications"
        RENAME "${PROJECT_NAME}.desktop"
)
