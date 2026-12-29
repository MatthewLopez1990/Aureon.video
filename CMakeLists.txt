cmake_minimum_required(VERSION 3.25)
project(Aureon VERSION 0.2.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED YES)
set(CMAKE_CXX_EXTENSIONS NO)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(CTest)
option(AUREON_SANITIZE "Run with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(AUREON_SANITIZE AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    add_compile_options(-fno-omit-frame-pointer -fsanitize=address,undefined)
    add_link_options(-fsanitize=address,undefined)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()
add_library(aureon_edit core/edit/Sequence.cpp core/edit/Commands.cpp core/edit/PrecisionTrim.cpp core/edit/RhythmCut.cpp core/edit/Graphics.cpp core/edit/Speech.cpp core/edit/Montage.cpp)
target_include_directories(aureon_edit PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
if(BUILD_TESTING)
    add_executable(edit_tests tests/EditTests.cpp)
    target_link_libraries(edit_tests PRIVATE aureon_edit)
    add_test(NAME edit_domain COMMAND edit_tests)
    add_executable(rhythm_cut_tests tests/RhythmCutTests.cpp)
    target_link_libraries(rhythm_cut_tests PRIVATE aureon_edit)
    add_test(NAME rhythm_editing COMMAND rhythm_cut_tests)
    add_executable(precision_trim_tests tests/PrecisionTrimTests.cpp)
    target_link_libraries(precision_trim_tests PRIVATE aureon_edit)
    add_test(NAME precision_trims COMMAND precision_trim_tests)
    add_executable(precision_tests tests/PrecisionTests.cpp)
    target_link_libraries(precision_tests PRIVATE aureon_edit)
    add_test(NAME precision_domain COMMAND precision_tests)
    add_executable(montage_tests tests/MontageTests.cpp)
    target_link_libraries(montage_tests PRIVATE aureon_edit)
    add_test(NAME montage_layout COMMAND montage_tests)
    add_executable(speech_tests tests/SpeechTests.cpp)
    target_link_libraries(speech_tests PRIVATE aureon_edit)
    add_test(NAME speech_domain COMMAND speech_tests)
endif()
option(AUREON_CORE_ONLY "Only compile the portable edit model and its tests" OFF)
if(AUREON_CORE_ONLY)
    return()
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Quick QuickControls2 Multimedia Concurrent Svg)
find_package(SQLite3 3.37 REQUIRED)
find_program(FFMPEG_PATH ffmpeg REQUIRED)
find_program(FFPROBE_PATH ffprobe REQUIRED)
qt_standard_project_setup(REQUIRES 6.8)
set(LOGO "${CMAKE_CURRENT_SOURCE_DIR}/apps/desktop/platform/aureon-logo.png")
set(SAMPLE_DIR "${CMAKE_CURRENT_BINARY_DIR}/fixtures")
set(SAMPLE "${SAMPLE_DIR}/Golden Hour.mov")
set(POSTER "${SAMPLE_DIR}/poster.jpg")
add_library(aureon_storage storage/Sqlite.cpp storage/Project.cpp storage/MediaFile.cpp storage/Graph.cpp storage/Documents.cpp)
target_link_libraries(aureon_storage PUBLIC aureon_edit Qt6::Core PRIVATE SQLite::SQLite3)

add_library(aureon_media media/StripCache.cpp media/Cache.cpp media/Composition.cpp media/Rhythm.cpp media/Separation.cpp media/Sound.cpp media/Orchestra.cpp media/Extension.cpp media/Seam.cpp media/Repair.cpp media/Stills.cpp media/Graphics.cpp media/SceneFile.cpp media/SceneText.cpp media/ScenePaint.cpp media/CompositeRender.cpp media/Process.cpp media/Format.cpp media/Original.cpp media/Preview.cpp media/Render.cpp)
target_link_libraries(aureon_media PUBLIC aureon_storage Qt6::Gui)
file(GLOB ORCHESTRA CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" assets/orchestra/*)
qt_add_resources(aureon_media orchestra PREFIX "/orchestra" BASE "assets/orchestra" OPTIONS -no-compress BIG_RESOURCES FILES ${ORCHESTRA})
target_compile_definitions(aureon_media PRIVATE FFMPEG_PATH="${FFMPEG_PATH}" FFPROBE_PATH="${FFPROBE_PATH}")

add_library(aureon_photography creative/SampleArt.cpp)
target_include_directories(aureon_photography PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(aureon_photography PUBLIC Qt6::Gui)
qt_add_resources(aureon_photography shots PREFIX "/films" BASE "assets/films" OPTIONS -no-compress
    FILES
        assets/films/rain-wide.webp assets/films/rain-follow.webp assets/films/rain-impact.webp
        assets/films/rain-deck.webp assets/films/rain-mallet.webp assets/films/rain-dusk.webp
        assets/films/rain-prop.webp assets/films/story-light.webp
        assets/films/noah-front.webp assets/films/noah-profile.webp assets/films/noah-back.webp
        assets/films/snow-wide.webp assets/films/snow-close.webp assets/films/snow-tracks.webp
        assets/films/fox-front.webp assets/films/fox-profile.webp assets/films/fox-back.webp
        assets/films/snow-branch.webp)
add_library(aureon_art creative/Artwork.cpp creative/LocalMedia.cpp creative/Storyboard.cpp creative/Winter.cpp
    creative/MotionArt.cpp creative/MotionRecipe.cpp creative/MotionPaint.cpp creative/MotionCut.cpp)
target_compile_definitions(aureon_art PRIVATE FFMPEG_PATH="${FFMPEG_PATH}")
target_link_libraries(aureon_art PUBLIC aureon_media aureon_photography)
add_library(aureon_creative creative/Portable.cpp creative/Example.cpp creative/Seed.cpp creative/Book.cpp creative/BookStore.cpp creative/Shape.cpp creative/Reference.cpp creative/Handoff.cpp)
target_compile_definitions(aureon_creative PRIVATE FFMPEG_PATH="${FFMPEG_PATH}")
target_link_libraries(aureon_creative PUBLIC aureon_art)
set(EXAMPLE_DIR "${SAMPLE_DIR}/Rain")
set(EXAMPLE_FILES Wide.mov Follow.mov Strike.mov Wide.jpg Follow.jpg Strike.jpg Wind.wav Footsteps.wav Impact.wav)
list(TRANSFORM EXAMPLE_FILES PREPEND "${EXAMPLE_DIR}/")
set(AUREON_PREBUILT_FIXTURES "" CACHE PATH "Optional host-generated fixtures for cross builds")
if(AUREON_PREBUILT_FIXTURES)
    foreach(file IN ITEMS "${SAMPLE}" "${POSTER}" ${EXAMPLE_FILES})
        file(RELATIVE_PATH relative "${SAMPLE_DIR}" "${file}")
        configure_file("${AUREON_PREBUILT_FIXTURES}/${relative}" "${file}" COPYONLY)
    endforeach()
    add_custom_target(sample_movie)
    add_custom_target(example_movie)
elseif(CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "Set AUREON_PREBUILT_FIXTURES to a native build's fixtures directory.")
else()
    add_executable(make_sample tests/fixtures/MakeSample.cpp tests/fixtures/Landscape.cpp)
    target_link_libraries(make_sample PRIVATE aureon_photography)
    qt_add_resources(make_sample balloon PREFIX "/films" BASE "assets/films" OPTIONS -no-compress
        FILES assets/films/golden-valley.webp assets/films/golden-balloon.webp)
    target_compile_definitions(make_sample PRIVATE FFMPEG_PATH="${FFMPEG_PATH}" SAMPLE_DIR="${SAMPLE_DIR}")
    add_custom_command(OUTPUT "${SAMPLE}" "${POSTER}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${SAMPLE_DIR}"
        COMMAND ${CMAKE_COMMAND} -E env QT_QPA_PLATFORM=offscreen
            $<TARGET_FILE:make_sample>
        DEPENDS make_sample VERBATIM)
    add_custom_target(sample_movie ALL DEPENDS "${SAMPLE}" "${POSTER}")
    add_executable(make_example tools/MakeExample.cpp)
    target_link_libraries(make_example PRIVATE aureon_art)
    target_compile_definitions(make_example PRIVATE EXAMPLE_DIR="${EXAMPLE_DIR}")
    add_custom_command(OUTPUT ${EXAMPLE_FILES} COMMAND $<TARGET_FILE:make_example> DEPENDS make_example VERBATIM)
    add_custom_target(example_movie ALL DEPENDS ${EXAMPLE_FILES})
endif()

add_library(aureon_jobs creative/Illustration.cpp creative/Assembly.cpp creative/Assistant.cpp creative/EditRequest.cpp creative/EditWords.cpp creative/Proposal.cpp providers/Subscriptions.cpp providers/Codex.cpp providers/Connections.cpp providers/Vault.cpp providers/Network.cpp providers/Remote.cpp providers/Jobs.cpp providers/FalCatalog.cpp providers/Routes.cpp creative/LocalProvider.cpp)
target_sources(aureon_jobs PRIVATE creative/FilmPlan.cpp creative/ShotWords.cpp creative/ClipReports.cpp creative/Director.cpp creative/Score.cpp creative/ShotFix.cpp creative/FilmCheck.cpp creative/Thumbnail.cpp creative/Listener.cpp creative/GraphicTemplates.cpp creative/GraphicDesign.cpp creative/GraphicLayers.cpp)
target_link_libraries(aureon_jobs PUBLIC aureon_creative Qt6::Network)

if(APPLE)
    target_link_libraries(aureon_jobs PRIVATE "-framework Security" "-framework CoreFoundation")
elseif(WIN32)
    target_link_libraries(aureon_jobs PRIVATE advapi32)
endif()
add_library(aureon_session
    apps/desktop/FineEdit.cpp apps/desktop/MotionStudio.cpp apps/desktop/GraphicDesk.cpp apps/desktop/GraphicDesigner.cpp apps/desktop/Finishing.cpp apps/desktop/Continuity.cpp apps/desktop/YouTube.cpp apps/desktop/Transport.cpp apps/desktop/PlaybackClock.cpp
    apps/desktop/Assistance.cpp apps/desktop/VideoMatch.cpp apps/desktop/QuickEdit.cpp apps/desktop/Scoring.cpp apps/desktop/Plans.cpp apps/desktop/Film.cpp apps/desktop/Generation.cpp apps/desktop/Connections.cpp
    apps/desktop/Studio.cpp apps/desktop/Tracks.cpp apps/desktop/Editing.cpp apps/desktop/Arrange.cpp apps/desktop/Extension.cpp apps/desktop/ShotFix.cpp apps/desktop/TakeShape.cpp apps/desktop/ClipWork.cpp apps/desktop/Tweak.cpp apps/desktop/Thumbnail.cpp apps/desktop/FilmCheck.cpp apps/desktop/Dialogue.cpp apps/desktop/Workspace.cpp
    apps/desktop/Production.cpp apps/desktop/Batch.cpp apps/desktop/Dictation.cpp apps/desktop/Updates.cpp apps/desktop/SelfUpdate.cpp)
target_link_libraries(aureon_session PUBLIC aureon_jobs Qt6::Multimedia Qt6::Concurrent)
qt_extract_metatypes(aureon_session)
add_subdirectory(apps/desktop/ui)
qt_add_resources(aureon_ui motion_swatches PREFIX "/motion" BASE "assets/motion" FILES
    assets/motion/first-light.json assets/motion/night-shift.json
    assets/motion/ridge.webp assets/motion/orbit.webp assets/motion/ocean.webp
    assets/motion/city.webp assets/motion/aurora.webp assets/motion/ribbon.webp)
add_library(aureon_window STATIC apps/desktop/Window.cpp)
target_link_libraries(aureon_window PUBLIC aureon_ui aureon_uiplugin)
qt_add_executable(Aureon MACOSX_BUNDLE apps/desktop/main.cpp)
target_link_libraries(Aureon PRIVATE aureon_window)
target_compile_definitions(Aureon PRIVATE AUREON_VERSION="${PROJECT_VERSION}")
set_target_properties(Aureon PROPERTIES OUTPUT_NAME "Aureon.video"
    MACOSX_BUNDLE_GUI_IDENTIFIER "video.aureon.editor"
    MACOSX_BUNDLE_BUNDLE_NAME "Aureon.video"
    MACOSX_BUNDLE_COPYRIGHT "Copyright © 2026 Matthew Lopez"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
add_dependencies(Aureon sample_movie example_movie)
if(WIN32)
    enable_language(RC)
    configure_file(apps/desktop/platform/Windows.rc.in Aureon.rc @ONLY)
    target_sources(Aureon PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/Aureon.rc")
    set_target_properties(Aureon PROPERTIES WIN32_EXECUTABLE TRUE)
elseif(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    set(APP_DIR "${CMAKE_INSTALL_LIBEXECDIR}/aureon-video")
    install(TARGETS Aureon RUNTIME DESTINATION "${APP_DIR}")
    install(FILES "${SAMPLE}" DESTINATION "${APP_DIR}/fixtures")
    install(FILES ${EXAMPLE_FILES} DESTINATION "${APP_DIR}/fixtures/Rain")
    install(FILES apps/desktop/platform/aureon-video.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(FILES apps/desktop/platform/aureon-video.png DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps")
endif()
if(APPLE)
    enable_language(OBJCXX)
    set_target_properties(aureon_session aureon_window PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
    target_sources(aureon_window PRIVATE apps/desktop/platform/MacMenu.mm)
    target_link_libraries(aureon_window PRIVATE "-framework AppKit")
    set_source_files_properties(apps/desktop/platform/MacMenu.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    set_target_properties(Aureon PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/apps/desktop/platform/Info.plist.in")
    target_sources(aureon_session PRIVATE apps/desktop/platform/FaceCheck.mm apps/desktop/platform/MacSpeech.mm apps/desktop/platform/FullSpeed.mm)
    set_source_files_properties(apps/desktop/platform/MacSpeech.mm apps/desktop/platform/FullSpeed.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(aureon_session PRIVATE "-framework Vision" "-framework CoreGraphics" "-framework Speech" "-framework AVFoundation" "-framework Foundation")
    qt_add_resources(Aureon walkthrough PREFIX "/install" BASE "docs/assets"
        FILES "docs/assets/install.gif")
    set_source_files_properties("${SAMPLE}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources/fixtures GENERATED TRUE)
    set_source_files_properties(${EXAMPLE_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/fixtures/Rain GENERATED TRUE)
    target_sources(Aureon PRIVATE "${SAMPLE}" ${EXAMPLE_FILES})

    find_program(SWIFTC swiftc REQUIRED)
    # The Swift tools are separate executables. They need the same slices as the Qt app.
    function(aureon_mac_helper name target)
        set(source "${CMAKE_CURRENT_SOURCE_DIR}/tools/${name}.swift")
        set(output "${CMAKE_CURRENT_BINARY_DIR}/${name}")
        if(CMAKE_OSX_ARCHITECTURES AND CMAKE_OSX_DEPLOYMENT_TARGET)
            set(parts "")
            foreach(arch IN LISTS CMAKE_OSX_ARCHITECTURES)
                set(part "${output}-${arch}")
                add_custom_command(OUTPUT "${part}"
                    COMMAND "${SWIFTC}" -O -parse-as-library -target "${arch}-apple-macosx${CMAKE_OSX_DEPLOYMENT_TARGET}"
                        -file-prefix-map "${CMAKE_CURRENT_SOURCE_DIR}=." "${source}" -o "${part}"
                    DEPENDS "${source}" VERBATIM)
                list(APPEND parts "${part}")
            endforeach()
            add_custom_command(OUTPUT "${output}"
                COMMAND /usr/bin/lipo -create ${parts} -output "${output}"
                DEPENDS ${parts} VERBATIM)
        else()
            add_custom_command(OUTPUT "${output}"
                COMMAND "${SWIFTC}" -O -parse-as-library "${source}" -o "${output}"
                DEPENDS "${source}" VERBATIM)
        endif()
        add_custom_target(${target} ALL DEPENDS "${output}")
        add_dependencies(Aureon ${target})
        set_source_files_properties("${output}" PROPERTIES MACOSX_PACKAGE_LOCATION MacOS GENERATED TRUE)
        target_sources(Aureon PRIVATE "${output}")
    endfunction()
    aureon_mac_helper(LocalWriter apple_writer)
    aureon_mac_helper(LocalIllustrator apple_illustrator)
    aureon_mac_helper(LocalListener apple_listener)
    find_program(ICONUTIL iconutil REQUIRED)
    add_executable(make_icon tools/MacIcon.cpp)
    target_link_libraries(make_icon PRIVATE Qt6::Gui)
    add_executable(install_artwork EXCLUDE_FROM_ALL tools/InstallArtwork.cpp)
    target_link_libraries(install_artwork PRIVATE Qt6::Gui)
    set(ICONSET "${CMAKE_CURRENT_BINARY_DIR}/Aureon.iconset")
    set(ICON "${CMAKE_CURRENT_BINARY_DIR}/Aureon.icns")
    add_custom_command(OUTPUT "${ICON}"
        COMMAND $<TARGET_FILE:make_icon> "${LOGO}" "${ICONSET}"
        COMMAND "${ICONUTIL}" -c icns "${ICONSET}" -o "${ICON}"
        DEPENDS make_icon "${LOGO}" VERBATIM)
    set_source_files_properties("${ICON}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(Aureon PRIVATE "${ICON}")
    set_target_properties(Aureon PROPERTIES MACOSX_BUNDLE_ICON_FILE "Aureon.icns")
endif()

if(BUILD_TESTING)
    include(tests/Tests.cmake)
endif()
