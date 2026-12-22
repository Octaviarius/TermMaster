project(App)

find_package(Qt6 REQUIRED COMPONENTS
    Widgets
)

qt_add_library(App STATIC
    inc/Termaster/App/App.h
    src/App.cpp
    src/ApplicationElevation.h
    src/ApplicationElevation.cpp
    src/Processing/WorkspaceProcessingEdit.h
    src/Processing/WorkspaceProcessingEdit.cpp
    src/Processing/TerminalProcessing.h
    src/Processing/TerminalProcessing.cpp
    src/Gui/Processing/ProcessorCatalogTree.h
    src/Gui/Processing/ProcessorCatalogTree.cpp
    src/Gui/Processing/ProcessorFavorites.h
    src/Gui/Processing/ProcessorFavorites.cpp
    src/Gui/Processing/ProcessorSelector.h
    src/Gui/Processing/ProcessorSelector.cpp
    src/Gui/Processing/LineflowEditorModel.h
    src/Gui/Processing/LineflowEditorModel.cpp
    src/Gui/Processing/LineflowCanvas.h
    src/Gui/Processing/LineflowCanvas.cpp
    src/Gui/Processing/LineflowEditorDialog.h
    src/Gui/Processing/SourceEditorDialog.cpp
    src/Gui/Processing/SourceEditorDialog.h
    src/Gui/Processing/LineflowEditorDialog.cpp
    src/Terminal/TerminalLineRecorder.h
    src/Terminal/TerminalLineRecorder.cpp
    src/Terminal/ProcessingRouter.h
    src/Terminal/ProcessingRouter.cpp
    src/Terminal/AdvancedSender.h
    src/Terminal/AdvancedSender.cpp
    src/Gui/Main/MainWindow.h
    src/Gui/Main/MainWindow.cpp
    src/Gui/Main/EditActions.h
    src/Gui/Main/EditActions.cpp
    src/Gui/Help/HelpController.h
    src/Gui/Help/HelpController.cpp
    src/Gui/Help/ThirdPartyDialog.h
    src/Gui/Help/ThirdPartyDialog.cpp
    src/Gui/Settings/LineflowSettingsEditor.h
    src/Gui/Settings/LineflowSettingsEditor.cpp
    src/Gui/Settings/ProcessorFavoritesEditor.h
    src/Gui/Settings/ProcessorFavoritesEditor.cpp
    src/Gui/Settings/InterfaceTheme.h
    src/Gui/Settings/InterfaceTheme.cpp
    src/Gui/Settings/SettingsPages.h
    src/Gui/Settings/SettingsPages.cpp
    src/Gui/Settings/SettingsTreeDelegate.h
    src/Gui/Settings/SettingsDialog.h
    src/Gui/Settings/SettingsDialog.cpp
    src/Gui/Settings/LoggingTagsEditor.h
    src/Gui/Settings/LoggingTagsEditor.cpp
    src/Gui/Main/MenuLayouts.h
    src/Gui/Main/MenuLayouts.cpp
    src/Gui/Settings/ActionLayoutPage.h
    src/Gui/Settings/ActionLayoutPage.cpp
    src/Gui/Settings/ActionLayoutEditor.h
    src/Gui/Settings/ActionLayoutEditor.cpp
    src/Gui/Settings/FavoritesEditor.h
    src/Gui/Settings/FavoritesEditor.cpp
    src/Gui/Settings/ShortcutEditor.h
    src/Gui/Settings/ShortcutEditor.cpp
    src/Gui/Session/SessionPicker.h
    src/Gui/Session/SessionPicker.cpp
    src/Gui/Terminal/CommandEditor.h
    src/Gui/Terminal/CommandEditor.cpp
    src/Gui/Terminal/ProcessingPropertyTable.h
    src/Gui/Terminal/ProcessingPropertyTable.cpp
    src/Gui/Terminal/TerminalProcessingPanel.h
    src/Gui/Terminal/TerminalProcessingPanel.cpp
    src/Gui/Terminal/TerminalController.h
    src/Gui/Terminal/TerminalController.cpp
    src/Gui/Terminal/DetachedTerminalWindow.h
    src/Gui/Terminal/DetachedTerminalWindow.cpp
    src/Gui/Terminal/TerminalTabGroup.h
    src/Gui/Terminal/TerminalTabGroup.cpp
    src/Gui/Terminal/TerminalWorkspace.h
    src/Gui/Terminal/TerminalWorkspace.cpp
    src/Gui/Workspace/WorkspacePage.h
    src/Gui/Workspace/WorkspacePage.cpp
)

target_compile_features(App PUBLIC cxx_std_20)
if(WIN32)
    target_link_libraries(App PRIVATE
        advapi32
        shell32
    )
endif()

include("${CMAKE_SOURCE_DIR}/cmake/ThirdParty.cmake")
termaster_add_third_party_resources(App)

target_link_libraries(App PUBLIC
    Qt6::Widgets
    Core
)

target_include_directories(App PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/inc"
)

qt_add_resources(App "appIcons"
    PREFIX "/Termaster/App"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../../assets"
    FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/IconOrange.png"
)

qt_add_resources(App "appSettingsSchema"
    PREFIX "/Termaster/App"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/Res"
    FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/SettingsSchema.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/SettingsLayout.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/InterfaceAppearance.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/ayu-dark.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/ayu-light.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/ayu-mirage.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/catppuccin-latte.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/catppuccin-mocha.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/dracula.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/github-dark.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/github-light.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/gruvbox-dark.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/gruvbox-light.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/nord.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/one-dark.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/one-light.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/rose-pine.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/rose-pine-dawn.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/rose-pine-moon.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/solarized-dark.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/solarized-light.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/tokyo-night.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Themes/tokyo-night-storm.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Lineflow.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Processors.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/ProcessorFavorites.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Plugins.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Shortcuts.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Logging.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/TerminalAppearance.yaml"
)

qt_add_resources(App "connectionStatusIcons"
    PREFIX "/Termaster/App/Status"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/Res/Status"
    FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Status/Administrator.svg"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Status/Closed.svg"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Status/Open.svg"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Status/Busy.svg"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Status/Failed.svg"
        "${CMAKE_CURRENT_SOURCE_DIR}/Res/Status/Retry.svg"
)

termaster_compile_help(
    TARGET TermasterHelp
    NAMESPACE org.termaster.manual
    OUTPUT_FILE "${CMAKE_BINARY_DIR}/help/Termaster.qch"
    MANIFESTS
        "${CMAKE_CURRENT_SOURCE_DIR}/Help/manifest.json"
        "${CMAKE_SOURCE_DIR}/src/Core/Help/manifest.json"
    SCHEMAS
        "settings=${CMAKE_CURRENT_SOURCE_DIR}/Res/SettingsSchema.yaml"
    NATIVE
)

add_dependencies(App TermasterHelp)
