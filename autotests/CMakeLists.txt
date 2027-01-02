set(latte_autotest_targets)

set(LATTE_AUTOTEST_TIMEOUT 120 CACHE STRING "Maximum runtime in seconds for each Latte autotest")

function(latte_add_test _test_name)
    add_test(NAME ${_test_name} COMMAND ${_test_name})
    set_property(TEST ${_test_name} PROPERTY TIMEOUT ${LATTE_AUTOTEST_TIMEOUT})
    # Force English so i18n()-dependent assertions are stable regardless of
    # the session locale (e.g. zh_CN would translate model header strings).
    set_property(TEST ${_test_name} APPEND PROPERTY ENVIRONMENT "LC_ALL=C.UTF-8")
    set_property(TEST ${_test_name} APPEND PROPERTY ENVIRONMENT "LANG=C.UTF-8")
    set_property(TEST ${_test_name} APPEND PROPERTY ENVIRONMENT "LANGUAGE=en_US")
    list(APPEND latte_autotest_targets ${_test_name})
    set(latte_autotest_targets ${latte_autotest_targets} PARENT_SCOPE)
endfunction()

function(latte_add_offscreen_test _test_name)
    latte_add_test(${_test_name})
    set(latte_autotest_targets ${latte_autotest_targets} PARENT_SCOPE)
    set_property(TEST ${_test_name} APPEND PROPERTY ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

set(dataunittest_SRCS
    dataunittest.cpp
    ../app/data/activitydata.cpp
    ../app/data/appletdata.cpp
    ../app/data/errordata.cpp
    ../app/data/errorinformationdata.cpp
    ../app/data/genericbasictable.cpp
    ../app/data/genericdata.cpp
    ../app/data/generictable.cpp
    ../app/data/layoutdata.cpp
    ../app/data/layoutcolordata.cpp
    ../app/data/layouticondata.cpp
    ../app/data/layoutstable.cpp
    ../app/data/preferencesdata.cpp
    ../app/data/screendata.cpp
    ../app/data/uniqueidinfo.cpp
    ../app/data/viewdata.cpp
    ../app/data/viewstable.cpp
    ../app/tools/commontools.cpp
)

add_executable(dataunittest EXCLUDE_FROM_ALL ${dataunittest_SRCS})

target_include_directories(dataunittest PRIVATE
    ${CMAKE_BINARY_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/data
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/tools
)

target_link_libraries(dataunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    KF6::ConfigCore
    Plasma::Plasma
)

latte_add_test(dataunittest)

set(modelunittest_SRCS
    modelunittest.cpp
    ../app/settings/exporttemplatedialog/appletsmodel.cpp
    ../app/settings/screensdialog/screensmodel.cpp
    ../app/data/activitydata.cpp
    ../app/data/appletdata.cpp
    ../app/data/errordata.cpp
    ../app/data/errorinformationdata.cpp
    ../app/data/genericdata.cpp
    ../app/data/generictable.cpp
    ../app/data/layoutdata.cpp
    ../app/data/screendata.cpp
    ../app/data/uniqueidinfo.cpp
    ../app/data/viewdata.cpp
    ../app/data/viewstable.cpp
    ../app/tools/commontools.cpp
)

add_executable(modelunittest EXCLUDE_FROM_ALL ${modelunittest_SRCS})

target_include_directories(modelunittest PRIVATE
    ${CMAKE_BINARY_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/data
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/exporttemplatedialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/screensdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/tools
)

target_link_libraries(modelunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    KF6::ConfigCore
    KF6::I18n
    Plasma::Plasma
)

latte_add_test(modelunittest)

set(coreunittest_SRCS
    coreunittest.cpp
    ../declarativeimports/core/environment.cpp
    ../declarativeimports/core/extras.cpp
    ../declarativeimports/core/quickwindowsystem.cpp
    ../declarativeimports/core/tools.cpp
)

add_executable(coreunittest EXCLUDE_FROM_ALL ${coreunittest_SRCS})

target_include_directories(coreunittest PRIVATE
    ${CMAKE_BINARY_DIR}/declarativeimports/core
    ${CMAKE_CURRENT_SOURCE_DIR}/../declarativeimports/core
)

target_link_libraries(coreunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Test
    KF6::ConfigCore
    KF6::CoreAddons
    KF6::IconThemes
    Plasma::Plasma
)

latte_add_offscreen_test(coreunittest)

set(corecomponentstest_SRCS
    corecomponentstest.cpp
    ../app/apptypes.cpp
    ../app/plasma/extended/backgroundcache.cpp
    ../app/plasma/extended/backgroundtracker.cpp
    ../app/plasma/extended/screenpool.cpp
    ../app/primaryoutputwatcher.cpp
    ../app/screenpool.cpp
    ../app/data/activitydata.cpp
    ../app/data/appletdata.cpp
    ../app/data/errordata.cpp
    ../app/data/errorinformationdata.cpp
    ../app/data/genericbasictable.cpp
    ../app/data/genericdata.cpp
    ../app/data/generictable.cpp
    ../app/data/layoutdata.cpp
    ../app/data/layoutcolordata.cpp
    ../app/data/layouticondata.cpp
    ../app/data/layoutstable.cpp
    ../app/data/preferencesdata.cpp
    ../app/data/screendata.cpp
    ../app/data/uniqueidinfo.cpp
    ../app/data/viewdata.cpp
    ../app/data/viewstable.cpp
    ../app/tools/commontools.cpp
)

ecm_add_qtwayland_client_protocol(corecomponentstest_SRCS
    PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/kde-primary-output-v1.xml
    BASENAME kde-primary-output-v1
)

ecm_add_qtwayland_client_protocol(corecomponentstest_SRCS
    PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/kde-output-order-v1.xml
    BASENAME kde-output-order-v1
)

add_executable(corecomponentstest EXCLUDE_FROM_ALL ${corecomponentstest_SRCS})

target_include_directories(corecomponentstest PRIVATE
    ${CMAKE_BINARY_DIR}/app
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/data
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/plasma/extended
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/tools
)

target_link_libraries(corecomponentstest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    KF6::ConfigCore
    KF6::CoreAddons
    KF6::I18n
    Plasma::Plasma
    ${LATTE_WAYLANDCLIENT_TARGET}
    Wayland::Client
)

latte_add_offscreen_test(corecomponentstest)

set(qmlsmoketest_SRCS
    qmlsmoketest.cpp
)

add_executable(qmlsmoketest EXCLUDE_FROM_ALL ${qmlsmoketest_SRCS})
add_dependencies(qmlsmoketest lattecoreplugin)

target_compile_definitions(qmlsmoketest PRIVATE
    LATTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    LATTE_CORE_QMLDIR="${CMAKE_BINARY_DIR}/qml/org/kde/latte/core/qmldir"
    LATTE_CORE_PLUGIN="$<TARGET_FILE:lattecoreplugin>"
    LATTE_PARABOLIC_EVENTS_AREA_QML="${CMAKE_SOURCE_DIR}/declarativeimports/abilities/items/basicitem/ParabolicEventsArea.qml"
    LATTE_LAUNCHER_ANIMATION_QML="${CMAKE_SOURCE_DIR}/plasmoid/package/contents/ui/task/animations/LauncherAnimation.qml"
    LATTE_SHOW_WINDOW_ANIMATION_QML="${CMAKE_SOURCE_DIR}/plasmoid/package/contents/ui/task/animations/ShowWindowAnimation.qml"
    LATTE_PARABOLIC_ITEM_QML="${CMAKE_SOURCE_DIR}/declarativeimports/abilities/items/basicitem/ParabolicItem.qml"
    LATTE_HIDDEN_SPACER_QML="${CMAKE_SOURCE_DIR}/declarativeimports/abilities/items/basicitem/HiddenSpacer.qml"
    LATTE_PARABOLICAREA_QML="${CMAKE_SOURCE_DIR}/containment/package/contents/ui/applet/ParabolicArea.qml"
    LATTE_COMPACT_APPLET_QML="${CMAKE_SOURCE_DIR}/shell/package/contents/applet/CompactApplet.qml"
    LATTE_INFO_VIEW_QML="${CMAKE_SOURCE_DIR}/shell/package/contents/views/InfoView.qml"
    LATTE_APPLET_ALTERNATIVES_QML="${CMAKE_SOURCE_DIR}/shell/package/contents/explorer/AppletAlternatives.qml"
    LATTE_LAUNCHERS_QML="${CMAKE_SOURCE_DIR}/plasmoid/package/contents/ui/abilities/Launchers.qml"
    LATTE_PULSEAUDIO_QML="${CMAKE_SOURCE_DIR}/plasmoid/package/contents/ui/PulseAudio.qml"
    LATTE_TASKMOUSEAREA_QML="${CMAKE_SOURCE_DIR}/plasmoid/package/contents/ui/task/TaskMouseArea.qml"
    LATTE_TASKSCONFIG_QML="${CMAKE_SOURCE_DIR}/shell/package/contents/configuration/pages/TasksConfig.qml"
    LATTE_CONFIG_INTERACTION_QML="${CMAKE_SOURCE_DIR}/plasmoid/package/contents/ui/config/ConfigInteraction.qml"
    LATTE_TYPES_H="${CMAKE_SOURCE_DIR}/plasmoid/plugin/types.h"
)

target_link_libraries(qmlsmoketest
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Test
    KF6::I18nQml
)

latte_add_offscreen_test(qmlsmoketest)

set(sourcecontracttest_SRCS
    sourcecontracttest.cpp
)

add_executable(sourcecontracttest EXCLUDE_FROM_ALL ${sourcecontracttest_SRCS})

target_compile_definitions(sourcecontracttest PRIVATE
    LATTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_link_libraries(sourcecontracttest
    Qt6::Core
    Qt6::Test
)

latte_add_offscreen_test(sourcecontracttest)

set(packagingcontracttest_SRCS
    packagingcontracttest.cpp
)

add_executable(packagingcontracttest EXCLUDE_FROM_ALL ${packagingcontracttest_SRCS})

target_compile_definitions(packagingcontracttest PRIVATE
    LATTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_link_libraries(packagingcontracttest
    Qt6::Core
    Qt6::Test
)

latte_add_offscreen_test(packagingcontracttest)

set(typesunittest_SRCS
    typesunittest.cpp
    ../containment/plugin/types.cpp
    ../plasmoid/plugin/types.cpp
)

add_executable(typesunittest EXCLUDE_FROM_ALL ${typesunittest_SRCS})

target_include_directories(typesunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(typesunittest
    Qt6::Core
    Qt6::Qml
    Qt6::Test
)

latte_add_test(typesunittest)

find_package(PlasmaActivitiesStats REQUIRED)

set(taskpluginunittest_SRCS
    taskpluginunittest.cpp
    ../plasmoid/plugin/contextmenuactionsbackend.cpp
)

add_executable(taskpluginunittest EXCLUDE_FROM_ALL ${taskpluginunittest_SRCS})

target_include_directories(taskpluginunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../plasmoid/plugin
)

target_link_libraries(taskpluginunittest
    PW::LibTaskManager
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    Qt6::Widgets
    KF6::I18n
    KF6::KIOCore
    KF6::KIOFileWidgets
    KF6::KIOWidgets
    Plasma::ActivitiesStats
    Plasma::Plasma
)

latte_add_test(taskpluginunittest)

set(packageunittest_SRCS
    packageunittest.cpp
    ../app/package/lattepackage.cpp
)

add_executable(packageunittest EXCLUDE_FROM_ALL ${packageunittest_SRCS})
add_dependencies(packageunittest latte_packagestructure_indicator)

target_compile_definitions(packageunittest PRIVATE
    LATTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_include_directories(packageunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/package
)

target_link_libraries(packageunittest
    Qt6::Core
    Qt6::Test
    KF6::I18n
    KF6::Package
)

latte_add_test(packageunittest)
set_tests_properties(packageunittest PROPERTIES ENVIRONMENT "QT_PLUGIN_PATH=${CMAKE_BINARY_DIR}/bin")

set(indicatorunittest_SRCS
    indicatorunittest.cpp
    ../app/indicator/factory.cpp
)

add_executable(indicatorunittest EXCLUDE_FROM_ALL ${indicatorunittest_SRCS})

target_include_directories(indicatorunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/indicator
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/layouts
)

target_link_libraries(indicatorunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    Qt6::Widgets
    KF6::Archive
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::ConfigQml
    KF6::CoreAddons
    KF6::I18n
    KF6::Notifications
    KF6::XmlGui
)

latte_add_offscreen_test(indicatorunittest)

set(layoutunittest_SRCS
    layoutunittest.cpp
    ../app/layout/abstractlayout.cpp
)

add_executable(layoutunittest EXCLUDE_FROM_ALL ${layoutunittest_SRCS})

target_include_directories(layoutunittest PRIVATE
    ${CMAKE_BINARY_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/layout
)

target_link_libraries(layoutunittest
    Qt6::Core
    Qt6::Test
    KF6::ConfigCore
    Plasma::Plasma
)

latte_add_test(layoutunittest)

set(launcherunittest_SRCS
    launcherunittest.cpp
    ../app/layouts/syncedlaunchers.cpp
)

add_executable(launcherunittest EXCLUDE_FROM_ALL ${launcherunittest_SRCS})

target_include_directories(launcherunittest PRIVATE
    ${CMAKE_BINARY_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/layouts
)

target_link_libraries(launcherunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Test
    KF6::ConfigCore
    Plasma::Plasma
)

latte_add_offscreen_test(launcherunittest)

set(genericsettingstest_SRCS
    genericsettingstest.cpp
    ../app/settings/generic/genericdialog.cpp
    ../app/settings/generic/generichandler.cpp
)

add_executable(genericsettingstest EXCLUDE_FROM_ALL ${genericsettingstest_SRCS})

target_include_directories(genericsettingstest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/generic
)

target_link_libraries(genericsettingstest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    Qt6::Widgets
    KF6::I18n
    KF6::XmlGui
)

latte_add_offscreen_test(genericsettingstest)

set(schemecolorsunittest_SRCS
    schemecolorsunittest.cpp
    ../app/settings/detailsdialog/schemesmodel.cpp
    ../app/wm/schemecolors.cpp
)

add_executable(schemecolorsunittest EXCLUDE_FROM_ALL ${schemecolorsunittest_SRCS})

target_include_directories(schemecolorsunittest PRIVATE
    ${CMAKE_BINARY_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/layouts
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/detailsdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/wm
)

target_link_libraries(schemecolorsunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::CoreAddons
    KF6::I18n
    Plasma::Plasma
)

latte_add_test(schemecolorsunittest)

set(wmunittest_SRCS
    wmunittest.cpp
    ../app/wm/tasktools.cpp
    ../app/wm/windowinfowrap.cpp
)

add_executable(wmunittest EXCLUDE_FROM_ALL ${wmunittest_SRCS})

target_include_directories(wmunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/wm
)

target_link_libraries(wmunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    KF6::CoreAddons
    KF6::ConfigCore
    KF6::Service
    KF6::WindowSystem
    Plasma::Activities
)

latte_add_offscreen_test(wmunittest)

set(toolsunittest_SRCS
    toolsunittest.cpp
    ../app/data/activitydata.cpp
    ../app/data/appletdata.cpp
    ../app/data/errordata.cpp
    ../app/data/errorinformationdata.cpp
    ../app/data/genericbasictable.cpp
    ../app/data/genericdata.cpp
    ../app/data/generictable.cpp
    ../app/data/layoutdata.cpp
    ../app/data/layoutcolordata.cpp
    ../app/data/layouticondata.cpp
    ../app/data/layoutstable.cpp
    ../app/data/preferencesdata.cpp
    ../app/data/screendata.cpp
    ../app/data/uniqueidinfo.cpp
    ../app/data/viewdata.cpp
    ../app/data/viewstable.cpp
    ../app/settings/actionsdialog/actionlistwidgetitem.cpp
    ../app/settings/exporttemplatedialog/delegates/normalcheckboxdelegate.cpp
    ../app/settings/detailsdialog/delegates/schemecmbitemdelegate.cpp
    ../app/settings/detailsdialog/schemescombobox.cpp
    ../app/settings/generic/generictools.cpp
    ../app/settings/generic/genericviewtools.cpp
    ../app/settings/generic/layoutscombobox.cpp
    ../app/settings/generic/persistentmenu.cpp
    ../app/settings/settingsdialog/delegates/activitiesdelegate.cpp
    ../app/settings/settingsdialog/delegates/backgrounddelegate.cpp
    ../app/settings/settingsdialog/delegates/checkboxdelegate.cpp
    ../app/settings/settingsdialog/delegates/layoutcmbitemdelegate.cpp
    ../app/settings/settingsdialog/delegates/layoutnamedelegate.cpp
    ../app/settings/screensdialog/delegates/checkboxdelegate.cpp
    ../app/settings/viewsdialog/delegates/custommenuitemwidget.cpp
    ../app/settings/viewsdialog/delegates/namedelegate.cpp
    ../app/settings/viewsdialog/delegates/singleoptiondelegate.cpp
    ../app/settings/viewsdialog/delegates/singletextdelegate.cpp
    ../app/tools/commontools.cpp
)

add_executable(toolsunittest EXCLUDE_FROM_ALL ${toolsunittest_SRCS})

target_include_directories(toolsunittest PRIVATE
    ${CMAKE_BINARY_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/data
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/actionsdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/exporttemplatedialog/delegates
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/detailsdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/detailsdialog/delegates
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/generic
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/settingsdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/settingsdialog/delegates
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/screensdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/screensdialog/delegates
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/viewsdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/viewsdialog/delegates
)

target_link_libraries(toolsunittest
    Qt6::Core
    Qt6::Gui
    #! toolsunittest compiles configview.h which includes QQuickView; the
    #! Qt6::Quick dependency keeps the QtQuick include dir in the compile
    #! command. Distros that keep Qt headers outside the default include
    #! path (Debian's arch-triplet layout) fail to build without it.
    Qt6::Quick
    Qt6::Test
    Qt6::Widgets
    KF6::I18n
    KF6::XmlGui
    ${LATTE_SVG_TARGET}
    Plasma::Activities
    Plasma::Plasma
)

latte_add_offscreen_test(toolsunittest)

# PersistentMenu alone: the popup of the Layouts editor's activity cell. The click-release
# contract is tested on the real Qt popup, so the test links the widgets module only.
set(persistentmenutest_SRCS
    persistentmenutest.cpp
    ../app/settings/generic/persistentmenu.cpp
)

add_executable(persistentmenutest EXCLUDE_FROM_ALL ${persistentmenutest_SRCS})

target_include_directories(persistentmenutest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/generic
)

target_link_libraries(persistentmenutest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    Qt6::Widgets
)

latte_add_offscreen_test(persistentmenutest)


set(knscompatunittest_SRCS
    knscompatunittest.cpp
    ../app/knscompat.cpp
)

add_executable(knscompatunittest EXCLUDE_FROM_ALL ${knscompatunittest_SRCS})

target_include_directories(knscompatunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
)

target_link_libraries(knscompatunittest
    Qt6::Core
    Qt6::Test
)

latte_add_test(knscompatunittest)

set(interfacesunittest_SRCS
    interfacesunittest.cpp
    ../app/declarativeimports/interfaces.cpp
)

add_executable(interfacesunittest EXCLUDE_FROM_ALL ${interfacesunittest_SRCS})

target_include_directories(interfacesunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/declarativeimports
)

target_link_libraries(interfacesunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Test
    Plasma::PlasmaQuick
)

latte_add_test(interfacesunittest)


set(viewpartunittest_SRCS
    viewpartunittest.cpp
    ../app/view/tasksmodel.cpp
    ../app/view/indicator/indicatorinfo.cpp
    ../app/view/indicator/indicatorresources.cpp
    indicatoruipathstub.cpp
)

add_executable(viewpartunittest EXCLUDE_FROM_ALL ${viewpartunittest_SRCS})

target_include_directories(viewpartunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/view
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/view/indicator
)

target_link_libraries(viewpartunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    ${LATTE_SVG_TARGET}
    KF6::ConfigCore
    KF6::ConfigGui
    Plasma::Plasma
    Plasma::PlasmaQuick
)

latte_add_test(viewpartunittest)

set(panelshadowunittest_SRCS
    panelshadowunittest.cpp
    ../app/view/panelshadows.cpp
)

add_executable(panelshadowunittest EXCLUDE_FROM_ALL ${panelshadowunittest_SRCS})

target_include_directories(panelshadowunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/view
)

target_link_libraries(panelshadowunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    ${LATTE_SVG_TARGET}
    KF6::WindowSystem
    Plasma::Plasma
)

latte_add_offscreen_test(panelshadowunittest)

set(contextmenuunittest_SRCS
    contextmenuunittest.cpp
    ../containmentactions/contextmenu/layoutmenuitemwidget.cpp
    ../app/settings/generic/generictools.cpp
)

add_executable(contextmenuunittest EXCLUDE_FROM_ALL ${contextmenuunittest_SRCS})

target_include_directories(contextmenuunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../containmentactions/contextmenu
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/generic
)

target_link_libraries(contextmenuunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    Qt6::Widgets
)

latte_add_offscreen_test(contextmenuunittest)

set(shortcutunittest_SRCS
    shortcutunittest.cpp
    ../app/shortcuts/modifiertracker.cpp
    ../app/shortcuts/shortcutstracker.cpp
    ../app/tools/commontools.cpp
)

add_executable(shortcutunittest EXCLUDE_FROM_ALL ${shortcutunittest_SRCS})

target_include_directories(shortcutunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/shortcuts
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
)

target_link_libraries(shortcutunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    KF6::ConfigCore
    KF6::CoreAddons
    KF6::GlobalAccel
    KF6::GuiAddons
)

latte_add_test(shortcutunittest)

set(declarativecoreunittest_SRCS
    declarativecoreunittest.cpp
    ../declarativeimports/core/dialog.cpp
    ../declarativeimports/core/iconitem.cpp
)

add_executable(declarativecoreunittest EXCLUDE_FROM_ALL ${declarativecoreunittest_SRCS})

target_include_directories(declarativecoreunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../declarativeimports/core
    ${CMAKE_BINARY_DIR}/declarativeimports/core
)

target_link_libraries(declarativecoreunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Test
    ${LATTE_SVG_TARGET}
    KF6::GuiAddons
    KF6::IconThemes
    Plasma::Plasma
    Plasma::PlasmaQuick
)

latte_add_offscreen_test(declarativecoreunittest)

set(containmentlayoutunittest_SRCS
    containmentlayoutunittest.cpp
    ../containment/plugin/layoutmanager.cpp
)

add_executable(containmentlayoutunittest EXCLUDE_FROM_ALL ${containmentlayoutunittest_SRCS})

target_include_directories(containmentlayoutunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../containment/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_BINARY_DIR}/containment
)

target_link_libraries(containmentlayoutunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Test
    KF6::ConfigCore
    KF6::IconThemes
    Plasma::Plasma
    Plasma::PlasmaQuick
)

latte_add_offscreen_test(containmentlayoutunittest)


set(pluginregistrationunittest_SRCS
    pluginregistrationunittest.cpp
)

add_executable(pluginregistrationunittest EXCLUDE_FROM_ALL ${pluginregistrationunittest_SRCS})
add_dependencies(pluginregistrationunittest lattecontainmentplugin)

target_include_directories(pluginregistrationunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../containment/plugin
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_BINARY_DIR}/containment
)

target_compile_definitions(pluginregistrationunittest PRIVATE
    LATTE_CONTAINMENT_QMLDIR="${CMAKE_BINARY_DIR}/qml/org/kde/latte/private/containment/qmldir"
    LATTE_CONTAINMENT_PLUGIN="$<TARGET_FILE:lattecontainmentplugin>"
)

target_link_libraries(pluginregistrationunittest
    Qt6::Core
    Qt6::Qml
    Qt6::Quick
    Qt6::Test
)

latte_add_test(pluginregistrationunittest)


set(plasmaextendedunittest_SRCS
    plasmaextendedunittest.cpp
    ../app/plasma/extended/panelbackground.cpp
    panelthemeshadowstub.cpp
)

add_executable(plasmaextendedunittest EXCLUDE_FROM_ALL ${plasmaextendedunittest_SRCS})

target_include_directories(plasmaextendedunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/plasma/extended
)

target_link_libraries(plasmaextendedunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    ${LATTE_SVG_TARGET}
    Plasma::Plasma
)

latte_add_test(plasmaextendedunittest)



set(taskspluginunittest_SRCS
    taskspluginunittest.cpp
    ../plasmoid/plugin/contextmenuactionsbackend.cpp
    ../plasmoid/plugin/types.h
)

add_executable(taskspluginunittest EXCLUDE_FROM_ALL ${taskspluginunittest_SRCS})
add_dependencies(taskspluginunittest lattetasksplugin)

target_include_directories(taskspluginunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../plasmoid/plugin
)

target_compile_definitions(taskspluginunittest PRIVATE
    LATTE_TASKS_QMLDIR="${CMAKE_BINARY_DIR}/qml/org/kde/latte/private/tasks/qmldir"
    LATTE_TASKS_PLUGIN="$<TARGET_FILE:lattetasksplugin>"
)

target_link_libraries(taskspluginunittest
    PW::LibTaskManager
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Test
    KF6::KIOCore
    KF6::KIOGui
    KF6::KIOWidgets
    KF6::KIOFileWidgets
    Plasma::ActivitiesStats
    Plasma::PlasmaQuick
)

latte_add_test(taskspluginunittest)

add_executable(previewprocessfakehelper EXCLUDE_FROM_ALL
    previewprocessfakehelper.cpp
)
target_link_libraries(previewprocessfakehelper Qt6::Core)

# Helpers for scripts/test-input-routing-simulation.py; built on demand only so
# normal builds and packaging never compile them and missing wayland-scanner
# never breaks configure on any distribution.
find_program(LATTE_INPUTSIM_WAYLAND_SCANNER wayland-scanner)
find_library(LATTE_INPUTSIM_WAYLAND_CLIENT_LIB wayland-client)
find_path(LATTE_INPUTSIM_WAYLAND_INCLUDE_DIR wayland-client.h)
find_file(LATTE_INPUTSIM_FAKE_INPUT_XML fake-input.xml PATHS /usr/share/plasma-wayland-protocols)
if(LATTE_INPUTSIM_WAYLAND_SCANNER AND LATTE_INPUTSIM_WAYLAND_CLIENT_LIB
    AND LATTE_INPUTSIM_WAYLAND_INCLUDE_DIR AND LATTE_INPUTSIM_FAKE_INPUT_XML)
    set(_fake_input_hdr ${CMAKE_CURRENT_BINARY_DIR}/inputsim-gen/fake-input-client-protocol.h)
    set(_fake_input_src ${CMAKE_CURRENT_BINARY_DIR}/inputsim-gen/fake-input-protocol.c)
    add_custom_command(
        OUTPUT ${_fake_input_hdr}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/inputsim-gen
        COMMAND ${LATTE_INPUTSIM_WAYLAND_SCANNER} client-header
            ${LATTE_INPUTSIM_FAKE_INPUT_XML} ${_fake_input_hdr}
        DEPENDS ${LATTE_INPUTSIM_FAKE_INPUT_XML}
        VERBATIM)
    add_custom_command(
        OUTPUT ${_fake_input_src}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/inputsim-gen
        COMMAND ${LATTE_INPUTSIM_WAYLAND_SCANNER} private-code
            ${LATTE_INPUTSIM_FAKE_INPUT_XML} ${_fake_input_src}
        DEPENDS ${LATTE_INPUTSIM_FAKE_INPUT_XML} ${_fake_input_hdr}
        VERBATIM)
    add_executable(latteinputfakepointer EXCLUDE_FROM_ALL
        inputsimfakepointer.c ${_fake_input_src} ${_fake_input_hdr})
    set_target_properties(latteinputfakepointer PROPERTIES AUTOMOC OFF)
    target_include_directories(latteinputfakepointer PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}/inputsim-gen ${LATTE_INPUTSIM_WAYLAND_INCLUDE_DIR})
    target_link_libraries(latteinputfakepointer PRIVATE ${LATTE_INPUTSIM_WAYLAND_CLIENT_LIB} m)
    set_target_properties(latteinputfakepointer PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

add_executable(latteinputprobe EXCLUDE_FROM_ALL inputsimprobe.cpp)
target_link_libraries(latteinputprobe PRIVATE Qt6::Widgets)
set_target_properties(latteinputprobe PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

find_package(Threads REQUIRED)
add_library(latteinsposprobe MODULE EXCLUDE_FROM_ALL inputsimposprobe.cpp)
set_target_properties(latteinsposprobe PROPERTIES
    AUTOMOC ON PREFIX "" SUFFIX ".so"
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
target_link_libraries(latteinsposprobe PRIVATE
    Qt6::Core Qt6::Gui Qt6::Quick Qt6::DBus Threads::Threads)


add_executable(previewprocessunittest EXCLUDE_FROM_ALL
    previewprocessunittest.cpp
    ../plasmoid/plugin/previewprocess.cpp
    ../plasmoid/plugin/previewprocess.h
)
add_dependencies(previewprocessunittest previewprocessfakehelper)
target_include_directories(previewprocessunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../plasmoid/plugin
)
target_compile_definitions(previewprocessunittest PRIVATE
    LATTE_PREVIEW_FAKE_HELPER="$<TARGET_FILE:previewprocessfakehelper>"
)
target_link_libraries(previewprocessunittest
    Qt6::Core
    Qt6::Qml
    Qt6::Test
)
latte_add_test(previewprocessunittest)


set(containmentactionmenuunittest_SRCS
    containmentactionmenuunittest.cpp
    ../containmentactions/contextmenu/menu.cpp
    ../containmentactions/contextmenu/layoutmenuitemwidget.cpp
    ../app/settings/generic/generictools.cpp
)

add_executable(containmentactionmenuunittest EXCLUDE_FROM_ALL ${containmentactionmenuunittest_SRCS})

target_include_directories(containmentactionmenuunittest PRIVATE
    ${CMAKE_BINARY_DIR}/app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/data
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/generic
    ${CMAKE_CURRENT_SOURCE_DIR}/../containmentactions/contextmenu
)

target_link_libraries(containmentactionmenuunittest
    Qt6::Core
    Qt6::DBus
    Qt6::Gui
    Qt6::Test
    Qt6::Widgets
    KF6::I18n
    KF6::XmlGui
    Plasma::Plasma
)

latte_add_offscreen_test(containmentactionmenuunittest)


set(settingsviewunittest_SRCS
    settingsviewunittest.cpp
    ../app/settings/settingsdialog/layoutstableview.cpp
    ../app/settings/viewsdialog/viewstableview.cpp
)

add_executable(settingsviewunittest EXCLUDE_FROM_ALL ${settingsviewunittest_SRCS})

target_include_directories(settingsviewunittest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/settingsdialog
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/settings/viewsdialog
)

target_link_libraries(settingsviewunittest
    Qt6::Core
    Qt6::Gui
    Qt6::Test
    Qt6::Widgets
    KF6::I18n
)

latte_add_offscreen_test(settingsviewunittest)

set(positionergeometrytest_SRCS positionergeometrytest.cpp)
add_executable(positionergeometrytest EXCLUDE_FROM_ALL ${positionergeometrytest_SRCS})
target_include_directories(positionergeometrytest PRIVATE ${CMAKE_BINARY_DIR}/app ${CMAKE_CURRENT_SOURCE_DIR}/../app)
target_link_libraries(positionergeometrytest Qt6::Core Qt6::Gui Qt6::Test Plasma::Plasma)
latte_add_test(positionergeometrytest)

set(parabolicmathtest_SRCS parabolicmathtest.cpp)
add_executable(parabolicmathtest EXCLUDE_FROM_ALL ${parabolicmathtest_SRCS})
target_link_libraries(parabolicmathtest Qt6::Core Qt6::Test)
latte_add_test(parabolicmathtest)

set(parabolicstatetest_SRCS parabolicstatetest.cpp)
add_executable(parabolicstatetest EXCLUDE_FROM_ALL ${parabolicstatetest_SRCS})
target_link_libraries(parabolicstatetest Qt6::Core Qt6::Gui Qt6::Test)
latte_add_test(parabolicstatetest)

set(visibilitylogictest_SRCS visibilitylogictest.cpp)
add_executable(visibilitylogictest EXCLUDE_FROM_ALL ${visibilitylogictest_SRCS})
target_include_directories(visibilitylogictest PRIVATE ${CMAKE_BINARY_DIR}/app)
target_link_libraries(visibilitylogictest Qt6::Core Qt6::Gui Qt6::Test Plasma::Plasma)
latte_add_test(visibilitylogictest)

add_executable(blockhidingeventstest EXCLUDE_FROM_ALL blockhidingeventstest.cpp)
target_link_libraries(blockhidingeventstest Qt6::Core Qt6::Test)
latte_add_test(blockhidingeventstest)

add_executable(widgetcompatibilitytest EXCLUDE_FROM_ALL
    widgetcompatibilitytest.cpp
    ../app/layouts/widgetcompatibility.cpp
)
target_compile_definitions(widgetcompatibilitytest PRIVATE LATTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_include_directories(widgetcompatibilitytest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../app)
target_link_libraries(widgetcompatibilitytest Qt6::Core Qt6::Test KF6::ConfigCore Plasma::Plasma)
latte_add_offscreen_test(widgetcompatibilitytest)

set(storagelogictest_SRCS
    storagelogictest.cpp
    ../app/layouts/layoutfilelock.cpp
    ../app/layouts/layoutfilemove.cpp
)
add_executable(storagelogictest EXCLUDE_FROM_ALL ${storagelogictest_SRCS})
target_include_directories(storagelogictest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../app ${CMAKE_CURRENT_SOURCE_DIR}/../app/data ${CMAKE_CURRENT_SOURCE_DIR}/../app/layouts)
target_link_libraries(storagelogictest Qt6::Core Qt6::Test KF6::ConfigCore)
latte_add_test(storagelogictest)

set(qmlobjectsharedenginetest_SRCS qmlobjectsharedenginetest.cpp)
add_executable(qmlobjectsharedenginetest EXCLUDE_FROM_ALL ${qmlobjectsharedenginetest_SRCS})
target_link_libraries(qmlobjectsharedenginetest Qt6::Gui Qt6::Qml Qt6::Test Plasma::PlasmaQuick KF6::I18n)
# Same rule as the application: the libplasma 6.8 compat engine creates a
# KLocalizedQmlContext.
if(Plasma_VERSION VERSION_GREATER_EQUAL 6.8.0)
    target_link_libraries(qmlobjectsharedenginetest KF6::I18nQml)
endif()
latte_add_offscreen_test(qmlobjectsharedenginetest)

set(appletidsunittest_SRCS
    appletidsunittest.cpp
    ../app/layouts/appletids.cpp
)
add_executable(appletidsunittest EXCLUDE_FROM_ALL ${appletidsunittest_SRCS})
target_link_libraries(appletidsunittest Qt6::Core Qt6::Test KF6::ConfigCore)
latte_add_test(appletidsunittest)

set(importedcontainmentsunittest_SRCS
    importedcontainmentsunittest.cpp
    ../app/layouts/importedcontainments.cpp
)
add_executable(importedcontainmentsunittest EXCLUDE_FROM_ALL ${importedcontainmentsunittest_SRCS})
target_link_libraries(importedcontainmentsunittest Qt6::Gui Qt6::Test KF6::ConfigCore Plasma::Plasma)
latte_add_offscreen_test(importedcontainmentsunittest)

set(synchronizerlogictest_SRCS synchronizerlogictest.cpp)
add_executable(synchronizerlogictest EXCLUDE_FROM_ALL ${synchronizerlogictest_SRCS})
target_link_libraries(synchronizerlogictest Qt6::Core Qt6::Test)
latte_add_test(synchronizerlogictest)

add_executable(containmentscreenresolvertest EXCLUDE_FROM_ALL containmentscreenresolvertest.cpp)
target_link_libraries(containmentscreenresolvertest Qt6::Core Qt6::Test)
latte_add_test(containmentscreenresolvertest)

set(effectslogictest_SRCS effectslogictest.cpp)
add_executable(effectslogictest EXCLUDE_FROM_ALL ${effectslogictest_SRCS})
target_include_directories(effectslogictest PRIVATE ${CMAKE_BINARY_DIR}/app ${CMAKE_CURRENT_SOURCE_DIR}/../app)
target_link_libraries(effectslogictest Qt6::Core Qt6::Gui Qt6::Test Plasma::Plasma)
latte_add_test(effectslogictest)

set(importerlogictest_SRCS
    importerlogictest.cpp
    ../app/layouts/uniquelayoutname.cpp
    ../app/tools/commontools.cpp
)
add_executable(importerlogictest EXCLUDE_FROM_ALL ${importerlogictest_SRCS})
target_compile_definitions(importerlogictest PRIVATE LATTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_include_directories(importerlogictest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/layouts
    ${CMAKE_CURRENT_SOURCE_DIR}/../app/tools
)
target_link_libraries(importerlogictest Qt6::Core Qt6::Gui Qt6::Test KF6::ConfigCore)
latte_add_offscreen_test(importerlogictest)

# The production resolver is compiled directly, so the test runs the code the dock runs.
set(viewtemplatenamestest_SRCS
    viewtemplatenamestest.cpp
    ../app/templates/viewtemplatenames.cpp
)
add_executable(viewtemplatenamestest EXCLUDE_FROM_ALL ${viewtemplatenamestest_SRCS})
target_include_directories(viewtemplatenamestest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../app)
target_link_libraries(viewtemplatenamestest Qt6::Core Qt6::Test)
latte_add_test(viewtemplatenamestest)

set(autostartlogictest_SRCS
    autostartlogictest.cpp
    ../app/settings/autostart.cpp
)
add_executable(autostartlogictest EXCLUDE_FROM_ALL ${autostartlogictest_SRCS})
target_link_libraries(autostartlogictest Qt6::Core Qt6::Test KF6::ConfigCore)
latte_add_test(autostartlogictest)

find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session REQUIRED)
set(LATTE_DBUS_SESSION_CONFIG "" CACHE FILEPATH
    "Optional D-Bus session config used by tests with a private bus")
set(_latte_dbus_session_args)
if (LATTE_DBUS_SESSION_CONFIG)
    list(APPEND _latte_dbus_session_args "--config-file=${LATTE_DBUS_SESSION_CONFIG}")
endif()
add_executable(windowviewbackendtest EXCLUDE_FROM_ALL
    windowviewbackendtest.cpp
    ../plasmoid/plugin/windowviewbackend.cpp
    ../plasmoid/plugin/windowviewbackend.h
)
target_link_libraries(windowviewbackendtest Qt6::Core Qt6::DBus Qt6::Qml Qt6::Test)
# Keep the fake KWin service off the real desktop's session bus.
add_test(NAME windowviewbackendtest
    COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${_latte_dbus_session_args} -- ${CMAKE_COMMAND} -E env
        LATTE_PRIVATE_TEST_BUS=1 $<TARGET_FILE:windowviewbackendtest>)
set_property(TEST windowviewbackendtest PROPERTY TIMEOUT ${LATTE_AUTOTEST_TIMEOUT})
list(APPEND latte_autotest_targets windowviewbackendtest)

add_executable(shutdownmonitortest EXCLUDE_FROM_ALL
    shutdownmonitortest.cpp
    ../app/session/shutdownmonitor.cpp
    ../app/session/shutdownmonitor.h
)
target_include_directories(shutdownmonitortest PRIVATE ${CMAKE_SOURCE_DIR}/app)
target_link_libraries(shutdownmonitortest Qt6::Core Qt6::DBus Qt6::Test)
# The test claims org.kde.Shutdown and org.kde.ksmserver; keep it off the
# real desktop's session bus.
add_test(NAME shutdownmonitortest
    COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} ${_latte_dbus_session_args} -- ${CMAKE_COMMAND} -E env
        LATTE_PRIVATE_TEST_BUS=1 $<TARGET_FILE:shutdownmonitortest>)
set_property(TEST shutdownmonitortest PROPERTY TIMEOUT ${LATTE_AUTOTEST_TIMEOUT})
list(APPEND latte_autotest_targets shutdownmonitortest)

add_executable(borderlesspolicyreceiver EXCLUDE_FROM_ALL borderlesspolicyreceiver.cpp)
target_link_libraries(borderlesspolicyreceiver Qt6::Core Qt6::DBus)
add_executable(borderlesstestwindow EXCLUDE_FROM_ALL borderlesstestwindow.cpp)
target_link_libraries(borderlesstestwindow Qt6::Widgets)
find_program(KWIN_WAYLAND_EXECUTABLE kwin_wayland)
find_program(QDBUS_EXECUTABLE qdbus6)

add_executable(teardowntest EXCLUDE_FROM_ALL
    teardowntest.cpp
    ../app/session/teardown.h
)
target_include_directories(teardowntest PRIVATE ${CMAKE_SOURCE_DIR}/app)
target_link_libraries(teardowntest Qt6::Core Qt6::Test)
latte_add_test(teardowntest)

add_executable(plasmapaneltrackertest EXCLUDE_FROM_ALL plasmapaneltrackertest.cpp)
target_link_libraries(plasmapaneltrackertest Qt6::Core Qt6::Qml Qt6::Test)
target_compile_definitions(plasmapaneltrackertest PRIVATE PANEL_TRACKER_SCRIPT="${CMAKE_SOURCE_DIR}/app/wm/plasmapaneltracker.js")
latte_add_test(plasmapaneltrackertest)

add_executable(clonedviewpolicytest EXCLUDE_FROM_ALL clonedviewpolicytest.cpp)
target_link_libraries(clonedviewpolicytest Qt6::Core Qt6::Test)
latte_add_test(clonedviewpolicytest)

add_executable(handbooktest EXCLUDE_FROM_ALL handbooktest.cpp ../app/settings/handbook.cpp)
target_link_libraries(handbooktest Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Test KF6::I18n KF6::KIOGui KF6::XmlGui)
latte_add_test(handbooktest)

add_executable(helpmenuqmltest EXCLUDE_FROM_ALL helpmenuqmltest.cpp)
target_compile_definitions(helpmenuqmltest PRIVATE LATTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(helpmenuqmltest Qt6::Gui Qt6::Quick Qt6::Qml Qt6::Test)
latte_add_offscreen_test(helpmenuqmltest)

add_executable(indicatorconfiguimanagertest EXCLUDE_FROM_ALL indicatorconfiguimanagertest.cpp)
target_compile_definitions(indicatorconfiguimanagertest PRIVATE LATTE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(indicatorconfiguimanagertest Qt6::Gui Qt6::Quick Qt6::Qml Qt6::Test)
latte_add_offscreen_test(indicatorconfiguimanagertest)

# Some tests compile app sources directly, so they need the shared logging
# categories (latte_debug.h) just like the application targets.
foreach(_latte_test_target IN LISTS latte_autotest_targets)
    target_link_libraries(${_latte_test_target} latteLogging)
endforeach()

add_custom_target(latte-autotests
    DEPENDS ${latte_autotest_targets}
)
add_dependencies(latte-autotests borderlesspolicyreceiver borderlesstestwindow)

# Load the application-facing plugin from its real symbol-exporting executable.
# A standalone QML test executable cannot validate private.app's host contract.
add_test(NAME privateapphostsmoketest
    COMMAND ${CMAKE_COMMAND} -E env
        LATTE_PRIVATE_APP_HOST_SMOKE=1
        LATTE_DISABLE_USER_LOCAL_QML_IMPORTS=1
        QT_QPA_PLATFORM=offscreen
        QT_QUICK_BACKEND=software
        $<TARGET_FILE:latte-dock-ng>
)
set_property(TEST privateapphostsmoketest PROPERTY TIMEOUT 30)
if(LATTE_ENABLE_ASAN_UBSAN)
    # The private.app plugin and its exporting host intentionally compile the
    # same Interfaces QML meta-object from interfaces.cpp. ASan sees those
    # DSO copies as an ODR violation during dlopen; disable only that ASan
    # subcheck for this host smoke while retaining address, leak and UB checks.
    set_property(TEST privateapphostsmoketest APPEND PROPERTY ENVIRONMENT
        "ASAN_OPTIONS=detect_odr_violation=0")
endif()

# This parser test exercises the standalone baseline tool and its JSON/text
# fixtures; it does not need another compiled QtTest executable.
find_package(Python3 3.7 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    if(KWIN_WAYLAND_EXECUTABLE AND QDBUS_EXECUTABLE)
        add_test(NAME borderlessmaximizedtest
            COMMAND /bin/bash ${CMAKE_CURRENT_SOURCE_DIR}/run_borderless_maximized.sh
                ${DBUS_RUN_SESSION_EXECUTABLE} ${_latte_dbus_session_args} --
                ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_borderless_maximized.py
                --kwin ${KWIN_WAYLAND_EXECUTABLE}
                --qdbus ${QDBUS_EXECUTABLE}
                --receiver $<TARGET_FILE:borderlesspolicyreceiver>
                --window $<TARGET_FILE:borderlesstestwindow>
                --provider ${CMAKE_SOURCE_DIR}/app/kwin/latteborderless/contents/code/main.qml)
        set_property(TEST borderlessmaximizedtest PROPERTY TIMEOUT ${LATTE_AUTOTEST_TIMEOUT})
        list(APPEND latte_autotest_targets borderlessmaximizedtest)
    endif()
    add_test(NAME installscriptbehaviortest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/installscriptbehavior.py)
    set_property(TEST installscriptbehaviortest PROPERTY TIMEOUT 120)
    add_test(NAME qmllintbaselinetest
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_qmllint_baseline.py)
    set_property(TEST qmllintbaselinetest PROPERTY TIMEOUT 30)
    add_test(NAME qmllintfileinventorytest
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_qmllint_file_inventory.py)
    set_property(TEST qmllintfileinventorytest PROPERTY TIMEOUT 30)
    add_test(NAME qmllintbaselinecoveragetest
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_qmllint_baseline_coverage.py)
    set_property(TEST qmllintbaselinecoveragetest PROPERTY TIMEOUT 30)
    add_test(NAME handbookdocumenttest
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_handbook.py)
    set_property(TEST handbookdocumenttest PROPERTY TIMEOUT 30)
    add_test(NAME releaseversiontest
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_release_version.py)
    set_property(TEST releaseversiontest PROPERTY TIMEOUT 30)
    # Runs the real Mageia CI retry script around fake builds; needs bash, not Docker or a network.
    add_test(NAME mageiaretrytest
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_retry_mageia_mirror_build.py)
    set_property(TEST mageiaretrytest PROPERTY TIMEOUT 30)
    # Runs the real clazy gate against a fake clazy-standalone in a temporary checkout; needs no clazy or build.
    add_test(NAME clazyrunnertest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_clazy_runner.py)
    set_property(TEST clazyrunnertest PROPERTY TIMEOUT 60)
    # Runs the apt retry helper that build.yml writes for the KDE Neon steps against a fake apt-get and sleep; needs no apt or network.
    add_test(NAME neonaptretrytest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_neon_apt_retry.py)
    set_property(TEST neonaptretrytest PROPERTY TIMEOUT 60)
    # Parsers and safety guards of scripts/test-logout-simulation.py; needs no KWin, bus or dock build.
    add_test(NAME logoutsimulationtest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_logout_simulation.py)
    set_property(TEST logoutsimulationtest PROPERTY TIMEOUT 60)
    # Parsers and safety guards of scripts/test-lock-position-simulation.py; needs no KWin, bus or dock build.
    add_test(NAME lockpositionsimulationtest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_lock_position_simulation.py)
    set_property(TEST lockpositionsimulationtest PROPERTY TIMEOUT 60)
    # Parsers, classifiers and safety guards of scripts/test-input-routing-simulation.py; needs no KWin, bus or dock build.
    add_test(NAME inputroutingsimulationtest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_input_routing_simulation.py)
    set_property(TEST inputroutingsimulationtest PROPERTY TIMEOUT 60)
    # R5's KSycoca validity rule of the performance collector; needs no dock, process or desktop.
    add_test(NAME measurefamilyrulestest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_measure_process_family.py)
    set_property(TEST measurefamilyrulestest PROPERTY TIMEOUT 60)
    # The clang-tidy gate's renamed-check selection (LLVM 23 successor vs LLVM 18/22 predecessor);
    # needs no clang-tidy binary or compile database.
    add_test(NAME clangtidyrenamestest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_clang_tidy_renames.py)
    set_property(TEST clangtidyrenamestest PROPERTY TIMEOUT 60)
    # The KDE Neon bootstrap step of build.yml: both mirrors retried with an Ubuntu 26.04 native
    # fallback, and the apt retry policy written before the first index update. Needs no network or Docker.
    # Unit tests for .agents/skills/*/scripts helpers; pure Python stdlib plus local git/msgfmt.
    add_test(NAME skillscriptstest
        COMMAND ${Python3_EXECUTABLE} -B -I ${CMAKE_CURRENT_SOURCE_DIR}/test_skill_scripts.py)
    set_property(TEST skillscriptstest PROPERTY TIMEOUT 60)
    add_test(NAME neonrepositorytest
        COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/test_neon_repository_contract.py)
    set_property(TEST neonrepositorytest PROPERTY TIMEOUT 60)
else()
    message(STATUS "Python3 interpreter unavailable; Python-dependent tests are not registered")
endif()
