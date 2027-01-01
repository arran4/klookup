add_library(klookup_core STATIC
    languagepreferences.cpp
    flowlayout.cpp
    resultmetadata.cpp
    resultactions.cpp
    sourcelink.cpp
    resultcontent.cpp
    localdocscanner.cpp
    providerapiv1.cpp
    providerdiagnostics.cpp
    providerpackage.cpp
    providerhostservice.cpp
    jsprovider.cpp
    providerclassification.cpp
    providerdefaults.cpp
    providereligibility.cpp
    searchprovider.cpp
    searchdashboard.cpp
    recentactivity.cpp
    mainwindow.cpp
    searchtab.cpp
    searchwindow.cpp
    resultdetailwindow.cpp
    dbusadaptor.cpp
    settingsdialog.cpp
    appicon.cpp
    clipboardinput.cpp
    clipboardpolicy.cpp
    credentialstore.cpp
    providerauthsession.cpp
    oauthreplyhandler.cpp
    oauthcodeflow.cpp
    providerauthmanager.cpp
    providerauthentication.cpp
    globalshortcuts.cpp
    autostartmanager.cpp
    presentationpolicy.cpp
    providermappers.cpp
    structuredpresentationmodel.cpp
    providerpresentationwidget.cpp
    mangabakaexperimentalmodel.cpp
    mangabakaexperimentalwidget.cpp
)

if(KLOOKUP_HAS_QML_MANGABAKA)
    qt_add_resources(klookup_core "klookup_mangabaka_qml" PREFIX "/klookup/qml"
        BASE qml
        OUTPUT_TARGETS klookup_mangabaka_qml_resource_targets
        FILES
            qml/MangaBakaExperimentalView.qml
            qml/MangaDexView.qml
            qml/MangaUpdatesView.qml
            qml/AnimeDetailView.qml
            qml/ScreenMediaView.qml
            qml/TvMazeView.qml
            qml/BookDetailView.qml
            qml/GitHubRepoView.qml
            qml/SpotifyView.qml
            qml/DealPricingView.qml
            qml/SongSuggestionView.qml
            qml/components/qmldir
            qml/components/DetailScrollPage.qml
            qml/components/ThemedButton.qml
            qml/components/SectionCard.qml
            qml/components/ArtworkFrame.qml
            qml/components/BadgeFlow.qml
            qml/components/RatingRow.qml
            qml/components/KeyValueGrid.qml
            qml/components/TagChipFlow.qml
            qml/components/ExternalLinksCard.qml
    )
    foreach(resource_target IN LISTS klookup_mangabaka_qml_resource_targets)
        set_target_properties(${resource_target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endforeach()
    target_compile_definitions(klookup_core PUBLIC KLOOKUP_HAS_QML_MANGABAKA=1 KLOOKUP_HAS_QML=1)
endif()

set_source_files_properties(../icons/scalable/apps/org.kde.klookup.svg PROPERTIES QT_RESOURCE_ALIAS org.kde.klookup.svg)
set_source_files_properties(../icons/256x256/apps/org.kde.klookup.png PROPERTIES QT_RESOURCE_ALIAS org.kde.klookup.png)
set_source_files_properties(../icons/symbolic/apps/org.kde.klookup-symbolic.svg PROPERTIES QT_RESOURCE_ALIAS org.kde.klookup-symbolic.svg)
set_source_files_properties(../icons/symbolic/apps/org.kde.klookup-symbolic.png PROPERTIES QT_RESOURCE_ALIAS org.kde.klookup-symbolic.png)
qt_add_resources(klookup_core "klookup_icons" PREFIX "/icons" OUTPUT_TARGETS klookup_icon_resource_targets FILES
    ../icons/scalable/apps/org.kde.klookup.svg
    ../icons/256x256/apps/org.kde.klookup.png
    ../icons/symbolic/apps/org.kde.klookup-symbolic.svg
    ../icons/symbolic/apps/org.kde.klookup-symbolic.png
)

# Qt puts static-library resources in separate object targets. They also reach
# provider modules and must be PIC, including under address/undefined sanitizers.
foreach(resource_target IN LISTS klookup_icon_resource_targets)
    set_target_properties(${resource_target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endforeach()

set_target_properties(klookup_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_definitions(klookup_core PRIVATE KLOOKUP_PACKAGE_INSTALL_DIR="${KDE_INSTALL_FULL_DATADIR}/klookup/providers.d")

find_package(Threads REQUIRED)

target_link_libraries(klookup_core PUBLIC
    Threads::Threads
    ZLIB::ZLIB
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::DBus
    Qt6::Qml
    $<$<BOOL:${KLOOKUP_HAS_QML_MANGABAKA}>:Qt6::Quick>
    $<$<BOOL:${KLOOKUP_HAS_QML_MANGABAKA}>:Qt6::QuickWidgets>
    KF6::GlobalAccel
    KF6::CoreAddons
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::I18n
    KF6::DBusAddons
    KF6::WidgetsAddons
    KF6::XmlGui
    KF6::Wallet
    KF6::Notifications
)

add_executable(klookup
    main.cpp
)
# Single source of truth for the About dialog and command-line version.
target_compile_definitions(klookup PRIVATE KLOOKUP_VERSION_STRING=\"${KLOOKUP_VERSION_STRING}\")

qt_add_resources(klookup "klookup_resources" PREFIX "/kxmlgui5/klookup" FILES klookupui.rc)

target_link_libraries(klookup
    klookup_core
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    Qt6::DBus
    KF6::GlobalAccel
    KF6::CoreAddons
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::I18n
    KF6::DBusAddons
    KF6::WidgetsAddons
    KF6::XmlGui
    KF6::Wallet
    KF6::Notifications
)

configure_file(org.kde.klookup.service.in org.kde.klookup.service @ONLY)

install(TARGETS klookup ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(PROGRAMS org.kde.klookup.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES klookupui.rc DESTINATION ${KDE_INSTALL_KXMLGUIDIR}/klookup)
install(FILES org.kde.klookup.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.klookup.service DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR})


add_executable(klookup-provider-check providercheckmain.cpp)
target_link_libraries(klookup-provider-check klookup_core)
install(TARGETS klookup-provider-check ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
