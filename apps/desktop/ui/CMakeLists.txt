set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
if(APPLE)
    set(platform_sheets InstallGuide.qml)
endif()
qt_add_qml_module(aureon_ui STATIC
    URI Aureon
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/Aureon"
    SOURCES DisplayLayout.hpp DisplayLayout.cpp Types.hpp Surfaces.cpp Surfaces.hpp
    QML_FILES
        ${platform_sheets}
        Appearance.qml PageTab.qml Tutorial.qml Hint.qml BudgetControl.qml VideoLibrary.qml VideoMatches.qml
        Main.qml ToolFinder.qml WindowMenu.qml LivePanel.qml PanelWindow.qml PanelGrip.qml ColorFootage.qml Theme.qml Glyph.qml Tool.qml LabelText.qml
        StoryRoom.qml CreationGuide.qml ActivityRing.qml FilmTarget.qml GenerationQuote.qml SoundRoom.qml WriterPicker.qml AuthorDialogs.qml
        SetupNote.qml SetupOption.qml VideoSetup.qml PlanSetup.qml SetupDefaults.qml PromptHelper.qml
        Workbench.qml YouTubeSheet.qml ThumbnailSheet.qml FilmCheck.qml GraphicsRoom.qml GraphicMaker.qml GraphicEditor.qml GraphicBox.qml GraphicTracks.qml GraphicBar.qml GraphicWork.qml PaletteDot.qml MixFields.qml ClipAudio.qml ShotInputs.qml Mixer.qml Meter.qml Scopes.qml Adjust.qml
        AssetsRoom.qml ShotsRoom.qml PanelTab.qml ResizeBar.qml Tick.qml Still.qml DirectionBox.qml ShapeTake.qml TweakTake.qml TakeActions.qml ProductionDialogs.qml Accounts.qml ModelPicker.qml ModelChoice.qml RoomHeader.qml Choice.qml TextBox.qml Refs.qml
        Home.qml Editor.qml Bin.qml Viewer.qml Timeline.qml TrackOptions.qml ClipBar.qml ClipProgress.qml Guide.qml Inspector.qml TranscriptPanel.qml
        FadeCurveEditor.qml TransitionsTray.qml ExtendClip.qml FixShot.qml
        PrecisionTrim.qml MarkerDesk.qml RhythmDesk.qml
        Dialogs.qml EditDialogs.qml CutTools.qml ScoreSheet.qml NarratorSheet.qml SharedSheet.qml Sheet.qml ClipSheet.qml Field.qml DictateButton.qml Handoff.qml MotionDesk.qml MotionControls.qml
)
target_include_directories(aureon_ui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(aureon_ui PUBLIC aureon_session Qt6::Quick Qt6::QuickControls2 Qt6::Svg)
set_source_files_properties("${LOGO}" PROPERTIES QT_RESOURCE_ALIAS "logo.png")
set_source_files_properties("${POSTER}" PROPERTIES GENERATED TRUE QT_RESOURCE_ALIAS "poster.jpg")
qt_add_resources(aureon_ui branded PREFIX "/brand" FILES "${LOGO}" "${POSTER}")
add_dependencies(aureon_ui sample_movie)
