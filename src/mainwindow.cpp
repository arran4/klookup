#include "providerdefaults.h"
#include "providereligibility.h"
#include "mainwindow.h"
#include "appicon.h"
#include "clipboardinput.h"
#include "globalshortcuts.h"
#include "resultdetailwindow.h"
#include "searchwindow.h"
#include "providerpackage.h"
#include "providerhostservice.h"
#include "jsprovider.h"
#include "providerapiv1.h"
#include <QTabBar>
#include <QToolBar>
#include <KShortcutsDialog>
#include <QMessageBox>
#include <QTimer>
#include "searchtab.h"
#include "resultactions.h"
#include <QMimeData>
#include "dbusadaptor.h"
#include "settingsdialog.h"
#include "providerauthmanager.h"
#include "sourceurl.h"
#include <QDesktopServices>
#include <QVBoxLayout>
#include <QWidget>
#include <QDBusConnection>
#include <QPluginLoader>
#include <QDir>
#include <QCoreApplication>
#include <KActionCollection>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(KLOOKUP_PLUGINS, "klookup.plugins", QtWarningMsg)
#include <KStandardAction>
#include <KLocalizedString>
#include <QKeySequence>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QCloseEvent>
#include <QHideEvent>
#include <QShowEvent>
#include <QLabel>
#include <QEvent>
#include <QClipboard>
#include <QApplication>
#include <QGuiApplication>
#include <KNotification>
#include <QSettings>
#ifdef KLOOKUP_HAS_QML_MANGABAKA
#include <QQuickWidget>
#endif
#include <KSharedConfig>
#include <KConfigGroup>

#ifndef Q_OS_WASM
#include <KWallet>
#endif

MainWindow::MainWindow(QWidget *parent)
    : KXmlGuiWindow(parent)
    , m_tabWidget(new QTabWidget(this))
    , m_dashboard(new SearchDashboard(this))
    , m_trayIcon(new QSystemTrayIcon(this))
{
    QApplication::setWindowIcon(applicationIcon());
    // Plasma can use a dark panel even when the full-colour launcher tile is visible.
    // Recolour the dedicated symbolic tray silhouette from the Qt palette.
    m_trayIcon->setIcon(trayIconForPalette(QApplication::palette()));
    connect(qApp, &QGuiApplication::paletteChanged, this, [this](const QPalette &palette) {
        m_trayIcon->setIcon(trayIconForPalette(palette));
    });
    m_tabWidget->setTabsClosable(true);
    connect(m_tabWidget, &QTabWidget::tabCloseRequested, this, &MainWindow::closeSearchTab);

    m_tabWidget->addTab(m_dashboard, QStringLiteral("Dashboard"));
    m_tabWidget->tabBar()->setTabButton(0, QTabBar::RightSide, nullptr);
    m_tabWidget->tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tabWidget->tabBar(), &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        int index = m_tabWidget->tabBar()->tabAt(pos);
        if (index > 0) {
            QMenu menu(this);
            auto *newWindowAction = menu.addAction(QIcon::fromTheme(QStringLiteral("window-new")), QStringLiteral("Pop Out to New Window"));
            menu.addSeparator();
            auto *closeAction = menu.addAction(QIcon::fromTheme(QStringLiteral("tab-close")), QStringLiteral("Close Tab"));
            connect(newWindowAction, &QAction::triggered, this, [this, index] {
                popOutSearchTab(qobject_cast<SearchTab *>(m_tabWidget->widget(index)));
            });
            connect(closeAction, &QAction::triggered, this, [this, index] { closeSearchTab(index); });
            menu.exec(m_tabWidget->tabBar()->mapToGlobal(pos));
        }
    });

    setCentralWidget(m_tabWidget);
    setWindowTitle(QStringLiteral("KLookup"));
    setAttribute(Qt::WA_DeleteOnClose, false);
    resize(800, 600);

#ifdef KLOOKUP_HAS_QML_MANGABAKA
    // The first SearchTab contains a QQuickWidget even before a result is
    // selected. Qt may recreate an already shown native QWidget window when
    // reparenting its first RHI-backed child (notably on Wayland). Establish
    // the same composition requirements before the main window is shown.
    // Keep this empty, hidden anchor for the lifetime of the window; it has
    // no QML source, search model, visible geometry or focus participation.
    auto *compositionAnchor = new QQuickWidget(this);
    compositionAnchor->setObjectName(QStringLiteral("qmlWindowCompositionAnchor"));
    compositionAnchor->setFocusPolicy(Qt::NoFocus);
    compositionAnchor->hide();
#endif

    setupActions();
    setupLookupToolbar();
    setupTrayIcon();

    // Perform config migration before plugins are loaded so provider states are restored properly
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    KConfigGroup genGroup(config, QStringLiteral("General"));

    if (!genGroup.readEntry("MigratedToKConfig", false)) {
        QSettings settings(QStringLiteral("KDE"), QStringLiteral("klookup"));

        if (!genGroup.hasKey("MinimizeToTray") && settings.contains(QStringLiteral("MinimizeToTray"))) genGroup.writeEntry("MinimizeToTray", settings.value(QStringLiteral("MinimizeToTray"), true).toBool());
        if (!genGroup.hasKey("MonitorClipboard") && settings.contains(QStringLiteral("MonitorClipboard"))) genGroup.writeEntry("MonitorClipboard", settings.value(QStringLiteral("MonitorClipboard"), false).toBool());
        if (!genGroup.hasKey("AutoSearchClipboard") && settings.contains(QStringLiteral("AutoSearchClipboard"))) genGroup.writeEntry("AutoSearchClipboard", settings.value(QStringLiteral("AutoSearchClipboard"), false).toBool());
        if (!genGroup.hasKey("ClipboardOnlyWhenFocused") && settings.contains(QStringLiteral("ClipboardOnlyWhenFocused"))) genGroup.writeEntry("ClipboardOnlyWhenFocused", settings.value(QStringLiteral("ClipboardOnlyWhenFocused"), true).toBool());

        KConfigGroup historyGroup(config, QStringLiteral("History"));
        settings.beginGroup("History");
        if (!historyGroup.hasKey("SearchHistory") && settings.contains("SearchHistory")) historyGroup.writeEntry("SearchHistory", settings.value("SearchHistory").toStringList());
        settings.endGroup();

        KConfigGroup providersGroup(config, QStringLiteral("Providers"));
        for (const QString &key : settings.allKeys()) {
            if (key.endsWith(QStringLiteral("_Enabled"))) {
                if (!providersGroup.hasKey(key) && settings.contains(key)) providersGroup.writeEntry(key, settings.value(key, true).toBool());
            }
        }

        int size = settings.beginReadArray("OpenTabs");
        KConfigGroup tabGroup(config, QStringLiteral("OpenTabs"));
        if (!tabGroup.hasKey("Count")) {
            bool destinationHasTabs = false;
            int maxTab = -1;
            for (const QString &key : tabGroup.keyList()) {
                if (key.startsWith(QStringLiteral("Tab"))) {
                    bool ok;
                    int tabNum = key.mid(3).toInt(&ok);
                    if (ok && tabNum >= 0) {
                        destinationHasTabs = true;
                        if (tabNum > maxTab) {
                            maxTab = tabNum;
                        }
                    }
                }
            }
            if (!destinationHasTabs && size > 0) {
                for (int i = 0; i < size; ++i) {
                    settings.setArrayIndex(i);
                    QString query = settings.value("query").toString();
                    tabGroup.writeEntry(QStringLiteral("Tab%1").arg(i), query);
                }
                tabGroup.writeEntry("Count", size);
            } else if (destinationHasTabs) {
                tabGroup.writeEntry("Count", maxTab + 1);
            }
        }
        settings.endArray();

        genGroup.writeEntry("MigratedToKConfig", true);
        config->sync();
    }

    ClipboardPolicy::migrate(genGroup);
    config->sync();

    m_authManager = new ProviderAuthManager(this, this);
    m_recent = new RecentActivity(config, this);
    m_dashboard->setRecentActivity(m_recent);
    connect(m_dashboard, &SearchDashboard::recentActivated, this, [this](const RecentItem &item) {
        const auto url = validatedSourceUrl(item.url.toString(QUrl::FullyEncoded));
        if (item.kind == RecentItem::Kind::Viewed && !url.isEmpty())
            QDesktopServices::openUrl(url);
        else
            performSearch(item.query.isEmpty() ? item.title : item.query);
    });
    loadPlugins();

    connect(m_dashboard, &SearchDashboard::searchScopedRequested, this, [this](const QString &query, const QueryScope &scope) {
        performSearchScoped(query, scope, false, true);
    });
    connect(m_dashboard, &SearchDashboard::searchInNewWindowScopedRequested, this, [this](const QString &query, const QueryScope &scope) {
        openSearchInNewWindow(query, scope);
    });
    m_autoLookupDebounceTimer = new QTimer(this);
    m_autoLookupDebounceTimer->setSingleShot(true);
    connect(m_autoLookupDebounceTimer, &QTimer::timeout, this, &MainWindow::dispatchPendingAutoLookup);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &MainWindow::onClipboardChanged);
    connect(QGuiApplication::clipboard(), &QClipboard::selectionChanged, this, &MainWindow::onSelectionChanged);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &MainWindow::saveSettings);

    new DBusAdaptor(this);
    QDBusConnection::sessionBus().registerService(QStringLiteral("org.kde.klookup"));
    QDBusConnection::sessionBus().registerObject(QStringLiteral("/"), this);

    setXMLFile(QStringLiteral("klookupui.rc"));
    setupGUI();
    actionCollection()->readSettings();
    loadSettings();
    KConfigGroup uiGroup(config, QStringLiteral("Interface"));
    m_lookupToolbar->setVisible(uiGroup.readEntry("ShowLookupToolbar", false));
    m_clipboardReady = true;
}

MainWindow::~MainWindow()
{
    for (SearchProvider *adapter : m_scriptedAdapters) {
        delete adapter;
    }
    m_scriptedAdapters.clear();

    // Provider roots are owned by QPluginLoader.  Do not delete them or unload
    // their libraries here: active search-tab clones can still be QObject
    // children while this destructor is running.  Qt unloads the libraries at
    // application shutdown after the object hierarchy is gone.
}

void MainWindow::setupActions()
{
    KStandardAction::preferences(this, &MainWindow::showSettingsDialog, actionCollection());
    KStandardAction::keyBindings(this, &MainWindow::configureShortcuts, actionCollection());
    auto *show = actionCollection()->addAction(QStringLiteral("show_search"));
    show->setText(i18n("Show/focus KLookup search"));
    show->setIcon(QIcon::fromTheme(QStringLiteral("edit-find")));
    show->setProperty("klookupSuggestedGlobalShortcut", QStringLiteral("Meta+Alt+K"));
    show->setToolTip(i18n("Show or focus KLookup search (suggested global shortcut: Meta+Alt+K; unassigned by default)"));
    show->setWhatsThis(i18n("Opt-in global shortcut. Assign a key such as Meta+Alt+K in Configure Shortcuts to claim it."));
    auto *clipboard = actionCollection()->addAction(QStringLiteral("search_clipboard"));
    clipboard->setText(i18n("Search clipboard now"));
    clipboard->setIcon(QIcon::fromTheme(QStringLiteral("edit-paste")));
    clipboard->setProperty("klookupSuggestedGlobalShortcut", QStringLiteral("Meta+Alt+C"));
    clipboard->setToolTip(i18n("Explicitly look up current plain clipboard text, including URLs (suggested global shortcut: Meta+Alt+C; unassigned by default)"));
    clipboard->setWhatsThis(i18n("Opt-in global shortcut. Assign a key such as Meta+Alt+C in Configure Shortcuts to claim it."));
    for (auto *action : {show, clipboard}) {
        action->setProperty("componentName", QStringLiteral("org.kde.klookup"));
        action->setProperty("componentDisplayName", QStringLiteral("KLookup"));
    }
    connect(show, &QAction::triggered, this, &MainWindow::showSearchViaShortcut);
    connect(clipboard, &QAction::triggered, this, &MainWindow::searchClipboardNow);
    m_globalShortcuts = new GlobalShortcuts({show, clipboard}, this);

    m_pauseAutoLookupAction = actionCollection()->addAction(QStringLiteral("pause_auto_lookup"));
    m_pauseAutoLookupAction->setText(i18n("Pause Automatic Lookup"));
    m_pauseAutoLookupAction->setIcon(QIcon::fromTheme(QStringLiteral("media-playback-pause")));
    m_pauseAutoLookupAction->setCheckable(true);
    m_pauseAutoLookupAction->setChecked(false);
    connect(m_pauseAutoLookupAction, &QAction::toggled, this, &MainWindow::setAutoLookupPaused);

    m_temporaryAutoLookupAction = actionCollection()->addAction(QStringLiteral("temporary_auto_lookup"));
    m_temporaryAutoLookupAction->setText(i18n("Automatic Clipboard Lookup While Open"));
    m_temporaryAutoLookupAction->setIcon(QIcon::fromTheme(QStringLiteral("edit-find")));
    m_temporaryAutoLookupAction->setToolTip(i18n("Temporarily search eligible clipboard text using approved sources; stops when this window is hidden or closed"));
    m_temporaryAutoLookupAction->setCheckable(true);
    m_temporaryAutoLookupAction->setEnabled(false);
    m_temporaryAutoLookupAction->setShortcutContext(Qt::WindowShortcut);
    QWidget::addAction(m_temporaryAutoLookupAction);
    connect(m_temporaryAutoLookupAction, &QAction::toggled, this, &MainWindow::setTemporaryAutoLookup);

    // Local shortcuts are active only in the KLookup window. Global shortcuts
    // remain opt-in and must not claim keys through KGlobalAccel by default.
    const auto localAction = [this](const QString &id, const QString &title, const QKeySequence &key) {
        auto *action = actionCollection()->addAction(id);
        action->setText(title);
        actionCollection()->setDefaultShortcut(action, key);
        action->setShortcutContext(Qt::WindowShortcut);
        QWidget::addAction(action); // Keep the window-local shortcut active.
        return action;
    };
    auto *closeTab = localAction(QStringLiteral("close_current_tab"), i18n("Close Current Search Tab"),
                                 QKeySequence(Qt::CTRL | Qt::Key_W));
    closeTab->setEnabled(m_tabWidget->currentIndex() > 0);
    connect(m_tabWidget, &QTabWidget::currentChanged, closeTab,
            [closeTab](int index) { closeTab->setEnabled(index > 0); });
    connect(closeTab, &QAction::triggered, this, [this] { closeSearchTab(m_tabWidget->currentIndex()); });

    auto *newSearch = localAction(QStringLiteral("new_search"), i18n("New Search"),
                                  QKeySequence(Qt::CTRL | Qt::Key_T));
    connect(newSearch, &QAction::triggered, this, &MainWindow::showSearch);

    auto *focusSearch = localAction(QStringLiteral("focus_search"), i18n("Focus Search"),
                                    QKeySequence(Qt::CTRL | Qt::Key_L));
    connect(focusSearch, &QAction::triggered, this, &MainWindow::showSearch);

    auto *nextTab = localAction(QStringLiteral("next_tab"), i18n("Next Tab"),
                                QKeySequence(Qt::CTRL | Qt::Key_Tab));
    connect(nextTab, &QAction::triggered, this, [this] {
        if (m_tabWidget->count() > 1)
            m_tabWidget->setCurrentIndex((m_tabWidget->currentIndex() + 1) % m_tabWidget->count());
    });
    auto *previousTab = localAction(QStringLiteral("previous_tab"), i18n("Previous Tab"),
                                    QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab));
    connect(previousTab, &QAction::triggered, this, [this] {
        if (m_tabWidget->count() > 1)
            m_tabWidget->setCurrentIndex((m_tabWidget->currentIndex() + m_tabWidget->count() - 1) % m_tabWidget->count());
    });

    auto *popOutTab = actionCollection()->addAction(QStringLiteral("pop_out_search_tab"));
    popOutTab->setText(i18n("Pop Out Search Tab"));
    popOutTab->setIcon(QIcon::fromTheme(QStringLiteral("window-new")));
    actionCollection()->setDefaultShortcuts(popOutTab, {
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Return),
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Enter)
    });
    popOutTab->setShortcutContext(Qt::WindowShortcut);
    QWidget::addAction(popOutTab);
    popOutTab->setEnabled(m_tabWidget->currentIndex() > 0);
    connect(m_tabWidget, &QTabWidget::currentChanged, popOutTab,
            [popOutTab](int index) { popOutTab->setEnabled(index > 0); });
    connect(popOutTab, &QAction::triggered, this, [this] {
        if (auto *tab = qobject_cast<SearchTab *>(m_tabWidget->currentWidget()))
            popOutSearchTab(tab);
    });
    KStandardAction::quit(qApp, &QCoreApplication::quit, actionCollection());
}

void MainWindow::setupLookupToolbar()
{
    // A compact optional strip. Use exactly the same actions as the menu;
    // pressing a toolbar button must not introduce a separate privacy state.
    m_lookupToolbar = new QToolBar(i18n("Lookup Toolbar"), this);
    m_lookupToolbar->setObjectName(QStringLiteral("lookupToolbar"));
    m_lookupToolbar->setMovable(false);
    m_lookupToolbar->setFloatable(false);
    m_lookupToolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    addToolBar(Qt::TopToolBarArea, m_lookupToolbar);
    m_lookupToolbar->addAction(actionCollection()->action(QStringLiteral("search_clipboard")));
    m_lookupToolbar->addAction(m_pauseAutoLookupAction);
    m_lookupToolbar->addAction(m_temporaryAutoLookupAction);
    m_lookupToolbar->hide();

    auto *visibility = m_lookupToolbar->toggleViewAction();
    visibility->setText(i18n("Show Lookup Toolbar"));
    actionCollection()->addAction(QStringLiteral("show_lookup_toolbar"), visibility);
    // Use triggered, not visibilityChanged/toggled. Hiding or closing the
    // containing window is not a preference change.
    connect(visibility, &QAction::triggered, this, [](bool visible) {
        KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Interface"));
        group.writeEntry("ShowLookupToolbar", visible);
        group.sync();
    });
}

void MainWindow::closeSearchTab(int index)
{
    if (index <= 0 || index >= m_tabWidget->count()) return; // Dashboard stays open.
    QWidget *widget = m_tabWidget->widget(index);
    if (widget == m_reusableAutoTab.data())
        m_reusableAutoTab.clear();
    m_tabWidget->removeTab(index);
    widget->deleteLater();
}

void MainWindow::setupTrayIcon()
{
    QMenu *trayMenu = new QMenu(this);

    QAction *restoreAction = trayMenu->addAction(QIcon::fromTheme(QStringLiteral("window-restore")), QStringLiteral("Restore"));
    connect(restoreAction, &QAction::triggered, this, &MainWindow::restoreFromTray);
    if (m_pauseAutoLookupAction)
        trayMenu->addAction(m_pauseAutoLookupAction);

    trayMenu->addAction(actionCollection()->action(KStandardAction::name(KStandardAction::KeyBindings)));
    trayMenu->addAction(actionCollection()->action(KStandardAction::name(KStandardAction::Preferences)));
    trayMenu->addSeparator();
    trayMenu->addAction(actionCollection()->action(KStandardAction::name(KStandardAction::Quit)));

    m_trayIcon->setContextMenu(trayMenu);
    m_trayIcon->show();

    connect(m_trayIcon, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            if (isVisible()) {
                KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
                KConfigGroup genGroup(config, QStringLiteral("General"));
                if (genGroup.readEntry(QStringLiteral("ClearTabsOnClose"), false)) {
                    clearSearchTabs();
                }
                hide();
            } else {
                restoreFromTray();
            }
        }
    });
}

void MainWindow::configureShortcuts()
{
    m_globalShortcuts->refresh();
    const bool globalAvailable = m_globalShortcuts->status() != GlobalShortcuts::Status::Unavailable;
    KShortcutsDialog dialog(globalAvailable ? KShortcutsEditor::AllActions
                                            : (KShortcutsEditor::WidgetAction | KShortcutsEditor::WindowAction | KShortcutsEditor::ApplicationAction),
                            KShortcutsEditor::LetterShortcutsDisallowed, this);
    dialog.addCollection(actionCollection(), QStringLiteral("KLookup"));
    if (auto *layout = qobject_cast<QVBoxLayout *>(dialog.layout())) {
        auto *hint = new QLabel(&dialog);
        hint->setObjectName(QStringLiteral("globalShortcutSuggestions"));
        hint->setWordWrap(true);
        hint->setText(globalAvailable
            ? i18n("Global shortcuts are opt-in and unassigned by default. Suggested global keys: Show/focus KLookup search (Meta+Alt+K), Search clipboard now (Meta+Alt+C).")
            : i18n("KDE global shortcuts are unavailable in this session; window-local shortcuts remain configurable. Suggested global keys when available: Meta+Alt+K (focus search), Meta+Alt+C (search clipboard)."));
        layout->insertWidget(0, hint);
    }
    dialog.configure(true);
}

void MainWindow::showSearch()
{
    m_tabWidget->setCurrentIndex(0);
    showNormal();
    raise();
    activateWindow();
    m_dashboard->focusQuery();
}

void MainWindow::showSearchViaShortcut()
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
    const auto policy = ClipboardPolicy::read(group);
    showSearch();
    if (policy.trigger == ClipboardPolicy::Trigger::GlobalShortcut || policy.readExistingOnOpen) {
        QTimer::singleShot(0, this, &MainWindow::notifyClipboardShortcutUsed);
    } else if (!m_dashboard->hasUserEditedQuery()) {
        m_dashboard->clearQuery();
    }
}

void MainWindow::searchClipboardNow()
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
    const auto policy = ClipboardPolicy::read(group);
    const auto *clipboard = QGuiApplication::clipboard();
    const QClipboard::Mode mode =
        (policy.inputSource == ClipboardPolicy::InputSource::PrimarySelection && clipboard->supportsSelection())
            ? QClipboard::Selection
            : QClipboard::Clipboard;
    const QString query = ClipboardInput::explicitQuery(clipboard->mimeData(mode));
    // Reserve this text before activation so focus-trigger policy cannot add a
    // duplicate automatic tab for the same explicit invocation.
    if (!query.isEmpty()) {
        m_lastAutoSearchClipboardText = query;
        m_lastCapturedClipboardText = query;
    }
    showNormal();
    raise();
    activateWindow();
    if (!query.isEmpty() && policy.explicitCaptureImmediateSearch) {
        performSearch(query);
    } else {
        m_tabWidget->setCurrentIndex(0);
        if (!query.isEmpty()) {
            m_dashboard->prepareCapturedQuery(query, true, true);
        } else {
            m_dashboard->focusQuery();
        }
    }
}

void MainWindow::setAutoLookupPaused(bool paused)
{
    m_autoLookupPaused = paused;
    if (paused) {
        setTemporaryAutoLookup(false);
        cancelPendingAutoLookup();
    }
    if (m_pauseAutoLookupAction && m_pauseAutoLookupAction->isChecked() != paused) {
        m_pauseAutoLookupAction->setChecked(paused);
    }
}

void MainWindow::cancelPendingAutoLookup()
{
    if (m_autoLookupDebounceTimer)
        m_autoLookupDebounceTimer->stop();
    m_pendingAutoLookupText.clear();
}

ClipboardPolicy::Policy MainWindow::effectiveClipboardPolicy() const
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
    auto policy = ClipboardPolicy::read(group);
    if (m_temporaryAutoLookup) {
        policy.capture = ClipboardPolicy::Capture::Visible;
        policy.trigger = ClipboardPolicy::Trigger::ClipboardChanged;
        policy.autoLookupEnabled = true;
        policy.autoHistoryMode = ClipboardPolicy::AutoHistoryMode::Never;
    }
    return policy;
}

void MainWindow::setTemporaryAutoLookup(bool enabled)
{
    enabled = enabled && m_clipboardReady && isVisible() && !isMinimized();
    if (enabled != m_temporaryAutoLookup) {
        cancelPendingAutoLookup();
        m_temporaryAutoLookup = enabled;
        if (enabled) {
            // This explicit, session-only override supersedes a temporary pause.
            setAutoLookupPaused(false);
            m_lastCapturedClipboardText.clear();
            m_lastAutoSearchClipboardText.clear();
        }
    }
    if (m_temporaryAutoLookupAction && m_temporaryAutoLookupAction->isChecked() != enabled)
        m_temporaryAutoLookupAction->setChecked(enabled);
    if (enabled)
        handleClipboardEvent(ClipboardPolicy::Event::ClipboardChanged);
}

void MainWindow::hideEvent(QHideEvent *event)
{
    setTemporaryAutoLookup(false);
    if (m_temporaryAutoLookupAction)
        m_temporaryAutoLookupAction->setEnabled(false);
    KXmlGuiWindow::hideEvent(event);
}

void MainWindow::showEvent(QShowEvent *event)
{
    KXmlGuiWindow::showEvent(event);
    if (m_temporaryAutoLookupAction)
        m_temporaryAutoLookupAction->setEnabled(!isMinimized());
}

bool MainWindow::isAutoLookupPaused() const
{
    return m_autoLookupPaused;
}

void MainWindow::showSettingsDialog()
{
    openProviderSettings({}, {});
}

void MainWindow::openProviderSettings(const QString &providerId, const QString &target)
{
    SettingsDialog dialog(m_providers, this, m_authManager, m_packages);
    if (!providerId.isEmpty() || !target.isEmpty())
        dialog.focusProvider(providerId, target);
    connect(&dialog, &SettingsDialog::settingsApplied, m_recent, &RecentActivity::reloadPolicy);
    bool reloadPackages = false;
    QStringList changedPackages;
    connect(&dialog, &SettingsDialog::packageChangesApplied, this, [&](const QStringList &ids) {
        reloadPackages = true;
        changedPackages.append(ids);
        changedPackages.removeDuplicates();
    });
    dialog.exec();
    if (reloadPackages) loadPlugins(m_customPackagePaths, m_customPluginPaths, changedPackages);
    else refreshDashboardScopes();

    m_recent->reloadPolicy();
    // We re-check clipboard monitoring if settings change
}

bool MainWindow::hasVisibleKLookupWindow() const
{
    if (isVisible() && !isMinimized())
        return true;
    for (const auto &win : m_searchWindows) {
        if (win && win->isVisible() && !win->isMinimized())
            return true;
    }
    return false;
}

void MainWindow::onClipboardChanged()
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
    const auto policy = ClipboardPolicy::read(group);
    if (policy.inputSource != ClipboardPolicy::InputSource::Clipboard)
        return;
    handleClipboardEvent(ClipboardPolicy::Event::ClipboardChanged);
}

void MainWindow::onSelectionChanged()
{
    const auto *clipboard = QGuiApplication::clipboard();
    if (!clipboard || !clipboard->supportsSelection())
        return;
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
    const auto policy = ClipboardPolicy::read(group);
    if (policy.inputSource != ClipboardPolicy::InputSource::PrimarySelection)
        return;
    handleClipboardEvent(ClipboardPolicy::Event::ClipboardChanged);
}

void MainWindow::dispatchPendingAutoLookup()
{
    const QString text = m_pendingAutoLookupText;
    m_pendingAutoLookupText.clear();
    if (text.isEmpty() || !m_clipboardReady || m_autoLookupPaused)
        return;
    const auto policy = effectiveClipboardPolicy();
    const bool hasVisibleWindow = m_temporaryAutoLookup ? (isVisible() && !isMinimized()) : hasVisibleKLookupWindow();
    const bool focused = isActiveWindow();
    if (!policy.permitsCapture(hasVisibleWindow, focused) || !policy.permitsAutomaticLookup(hasVisibleWindow, focused))
        return;
    processClipboardText(text, true);
}

void MainWindow::handleClipboardEvent(ClipboardPolicy::Event event)
{
    if (!m_clipboardReady || m_autoLookupPaused)
        return;
    const auto policy = effectiveClipboardPolicy();
    const bool hasVisibleWindow = m_temporaryAutoLookup ? (isVisible() && !isMinimized()) : hasVisibleKLookupWindow();
    if (m_temporaryAutoLookup && event != ClipboardPolicy::Event::ClipboardChanged)
        return;
    if (!policy.permitsCapture(hasVisibleWindow, isActiveWindow())) {
        if (m_autoLookupDebounceTimer)
            m_autoLookupDebounceTimer->stop();
        m_pendingAutoLookupText.clear();
        return;
    }
    const auto *clipboard = QGuiApplication::clipboard();
    if (m_temporaryAutoLookup && policy.inputSource == ClipboardPolicy::InputSource::PrimarySelection &&
        !clipboard->supportsSelection()) {
        cancelPendingAutoLookup();
        return;
    }
    const QClipboard::Mode mode =
        (policy.inputSource == ClipboardPolicy::InputSource::PrimarySelection && clipboard->supportsSelection())
            ? QClipboard::Selection
            : QClipboard::Clipboard;
    const auto *mime = clipboard->mimeData(mode);
    if (!mime || mime->hasFormat(QString::fromLatin1(SourceUrlClipboardMime))) {
        if (m_autoLookupDebounceTimer)
            m_autoLookupDebounceTimer->stop();
        m_pendingAutoLookupText.clear();
        return;
    }
    const auto decision = ClipboardInput::evaluateAutomaticCapture(mime, {policy.autoMaxChars, policy.autoMaxWords});
    if (!decision.eligibleForManualPopulation) {
        if (m_autoLookupDebounceTimer)
            m_autoLookupDebounceTimer->stop();
        m_pendingAutoLookupText.clear();
        return;
    }
    const bool changed = decision.text != m_lastCapturedClipboardText;
    m_lastCapturedClipboardText = decision.text;
    const bool wantsAutoTrigger = policy.searchesOn(event) ||
                                  (policy.autoLookupEnabled && event == ClipboardPolicy::Event::ClipboardChanged);
    const bool wantsAutoLookup = decision.eligibleForAutomaticLookup && wantsAutoTrigger &&
                                 policy.permitsAutomaticLookup(hasVisibleWindow, isActiveWindow());
    if (wantsAutoLookup) {
        if (event == ClipboardPolicy::Event::ClipboardChanged && policy.autoDebounceMs > 0 && m_autoLookupDebounceTimer) {
            m_pendingAutoLookupText = decision.text;
            m_autoLookupDebounceTimer->start(policy.autoDebounceMs);
            return;
        }
        if (m_autoLookupDebounceTimer)
            m_autoLookupDebounceTimer->stop();
        m_pendingAutoLookupText.clear();
        processClipboardText(decision.text, true);
    } else if (m_temporaryAutoLookup) {
        cancelPendingAutoLookup();
    } else if (changed) {
        if (m_autoLookupDebounceTimer)
            m_autoLookupDebounceTimer->stop();
        m_pendingAutoLookupText.clear();
        processClipboardText(decision.text, false);
    }
}

void MainWindow::restoreFromTray()
{
    const bool opening = !isVisible();
    showNormal();
    raise();
    activateWindow();
    if (opening) {
        KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
        const auto policy = ClipboardPolicy::read(group);
        if (policy.readExistingOnOpen || policy.trigger == ClipboardPolicy::Trigger::TrayOpened)
            handleClipboardEvent(ClipboardPolicy::Event::TrayOpened);
    }
}

void MainWindow::notifyClipboardShortcutUsed()
{
    handleClipboardEvent(ClipboardPolicy::Event::GlobalShortcut);
}

void MainWindow::changeEvent(QEvent *event)
{
    KXmlGuiWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        if (isMinimized())
            setTemporaryAutoLookup(false);
        if (m_temporaryAutoLookupAction)
            m_temporaryAutoLookupAction->setEnabled(isVisible() && !isMinimized());
    }
    if (event->type() == QEvent::ActivationChange) {
        const bool focused = isActiveWindow();
        const bool gained = focused && !m_hadFocus;
        m_hadFocus = focused;
        if (gained) handleClipboardEvent(ClipboardPolicy::Event::FocusGained);
    }
}

void MainWindow::processClipboardText(const QString &rawText, bool autoSearch)
{
    const auto input = ClipboardInput::classifyText(rawText);
    if (!input.permitsAutomaticCapture()) return;
    const QString text = input.text;
    if (autoSearch) {
        KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
        const auto policy = ClipboardPolicy::read(group);
        const auto decision = ClipboardInput::evaluateAutomaticCaptureText(rawText, {policy.autoMaxChars, policy.autoMaxWords});
        if (!decision.eligibleForAutomaticLookup)
            return;
        if (decision.text == m_lastAutoSearchClipboardText) {
            return;
        }
        m_lastAutoSearchClipboardText = decision.text;

        if (!m_temporaryAutoLookup && clipboardSearchNotificationsEnabled()) {
            emitClipboardNotification(decision.text);
        }

        if (!m_temporaryAutoLookup)
            m_recent->recordCapture(decision.text);
        performSearchInternal(decision.text, true, true);
    } else {
        m_recent->recordCapture(text);
        // Just prepopulate without clobbering manual edits or switching tabs/focus.
        m_lastAutoSearchClipboardText.clear();
        m_dashboard->prepareCapturedQuery(text, false, false);
    }
}

void MainWindow::restoreVerifiedLocalStatus(SearchProvider *provider)
{
    if (!provider)
        return;
    const QString id = provider->id();
    if (m_verifiedBuiltinNativeLocalIds.contains(id) &&
        !provider->classification().facets.contains(QStringLiteral("requirement:network"))) {
        m_verifiedLocalProviderIds.insert(id);
        ProviderClassification cls = provider->classification();
        cls.addHostVirtualFacet(QString::fromLatin1(ProviderClassification::LocalVirtualFacet));
        provider->setClassification(cls);
    }
}

QString MainWindow::providerIdentityTokenForProvider(const SearchProvider *provider)
{
    if (!provider)
        return {};
    const QString token = provider->property(ClipboardPolicy::ProviderIdentityTokenProperty).toString();
    if (!token.isEmpty())
        return token;
    return ClipboardPolicy::providerIdentityToken(provider->id());
}

void MainWindow::loadPlugins(const QStringList &customPackagePaths, const QStringList &customPluginPaths,
                             const QStringList &packageIdsToInvalidate)
{
    // Retire operations held by open tabs/windows before replacing templates.
    // An explicit discovery retry invalidates all packages; a Settings apply
    // retires only the providers whose approval or enablement actually changed.
    for (auto *adapter : m_scriptedAdapters) {
        if (packageIdsToInvalidate.isEmpty() || packageIdsToInvalidate.contains(adapter->id()))
            emit packageReloaded(adapter->id());
    }
    // 1. Restore any native providers that were previously overridden
    for (auto it = m_fallbackProviders.cbegin(); it != m_fallbackProviders.cend(); ++it) {
        for (int i = 0; i < m_providers.size(); ++i) {
            if (m_providers[i]->id() == it.key()) {
                m_providers[i] = it.value();
                it.value()->setProperty(ClipboardPolicy::ProviderIdentityTokenProperty,
                                        ClipboardPolicy::providerIdentityToken(it.value()->id()));
                restoreVerifiedLocalStatus(it.value());
                break;
            }
        }
    }
    m_fallbackProviders.clear();

    // Remove and delete any previously instantiated scripted adapters
    for (SearchProvider *adapter : m_scriptedAdapters) {
        m_providers.removeAll(adapter);
        delete adapter;
    }
    m_scriptedAdapters.clear();

    QSet<QString> loadedProviderIds;
    for (SearchProvider *p : m_providers) {
        loadedProviderIds.insert(p->id());
    }

    // 2. Discover C++ shared library plugins if not yet loaded
    if (m_providerLoaders.isEmpty()) {
        m_verifiedLocalProviderIds.clear();
        struct PluginPathEntry {
            QString path;
            bool isCustom = false;
        };
        QList<PluginPathEntry> pluginPaths;
        for (const QString &customPath : customPluginPaths) {
            pluginPaths.append({customPath, true});
        }
        for (const QString &builtinPath : {
                 QCoreApplication::applicationDirPath() + QStringLiteral("/../lib64/plugins/klookup"),
                 QCoreApplication::applicationDirPath() + QStringLiteral("/../lib/plugins/klookup"),
                 QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/klookup"),
                 QCoreApplication::applicationDirPath() + QStringLiteral("/providers"),
             }) {
            pluginPaths.append({builtinPath, false});
        }

        qCDebug(KLOOKUP_PLUGINS) << "Starting provider plugin discovery.";

        for (const QString &libPath : QCoreApplication::libraryPaths()) {
            pluginPaths.append({libPath + QStringLiteral("/klookup/providers"), false});
            pluginPaths.append({libPath + QStringLiteral("/klookup"), false});
        }

        for (const auto &entry : pluginPaths) {
            const QString &path = entry.path;
            QDir dir(path);
            if (!dir.exists()) {
                qCDebug(KLOOKUP_PLUGINS) << "Checked plugin directory (does not exist):" << path;
                continue;
            }

            qCDebug(KLOOKUP_PLUGINS) << "Checked plugin directory (exists):" << path;

            const auto entryList = dir.entryList(QDir::Files);
            for (const QString &fileName : entryList) {
                if (!fileName.endsWith(QStringLiteral(".so")) && !fileName.endsWith(QStringLiteral(".dll")) && !fileName.endsWith(QStringLiteral(".dylib"))) {
                    continue;
                }

                qCDebug(KLOOKUP_PLUGINS) << "Evaluating candidate plugin library:" << fileName;

                auto *loader = new QPluginLoader(dir.absoluteFilePath(fileName), this);
                QObject *plugin = loader->instance();
                if (plugin) {
                    SearchProvider *provider = qobject_cast<SearchProvider*>(plugin);
                    if (provider) {
                        // TVMaze is shipped exclusively as an ECMAScript provider.
                        // Ignore an obsolete native module left by an older installation.
                        if (provider->id() == QLatin1String("tvmaze") || provider->id() == QLatin1String("lyrics_ovh") || provider->id() == QLatin1String("openlibrary") || provider->id() == QLatin1String("anilist")) {
                            qCWarning(KLOOKUP_PLUGINS) << "Ignoring obsolete migrated native plugin:" << fileName;
                            loader->unload();
                            delete loader;
                            continue;
                        }
                        if (!loadedProviderIds.contains(provider->id())) {
                            loadedProviderIds.insert(provider->id());
                            qCDebug(KLOOKUP_PLUGINS) << "Successfully loaded provider:" << provider->id() << "Display name:" << provider->name();

                            provider->setProperty(ClipboardPolicy::ProviderIdentityTokenProperty,
                                                  ClipboardPolicy::providerIdentityToken(provider->id()));
                            // Only built-in offline local plugins (non-custom, no network requirement)
                            // may ever receive the host-controlled `scope:local` virtual facet.
                            if (!entry.isCustom &&
                                provider->id() == QLatin1String("localdocs") &&
                                !provider->classification().facets.contains(QStringLiteral("requirement:network"))) {
                                m_verifiedBuiltinNativeLocalIds.insert(provider->id());
                                restoreVerifiedLocalStatus(provider);
                            }

                            loadWalletCredentials(provider);
                            m_providers.append(provider);
                            m_providerLoaders.append(loader);
                        } else {
                            qCDebug(KLOOKUP_PLUGINS) << "Skipped duplicate provider ID:" << provider->id() << "from file:" << fileName;
                            loader->unload();
                            delete loader;
                        }
                    } else {
                        qCDebug(KLOOKUP_PLUGINS) << "Plugin loaded but casting to SearchProvider failed for file:" << fileName;
                        loader->unload();
                        delete loader;
                    }
                } else {
                    qCDebug(KLOOKUP_PLUGINS) << "QPluginLoader load failed for file:" << fileName << "Error:" << loader->errorString();
                    delete loader;
                }
            }
        }
    }

    // 3. Discover and instantiate scripted provider packages (configured user directories, XDG, and custom paths)
    m_customPackagePaths = customPackagePaths;
    m_customPluginPaths = customPluginPaths;
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    const auto configuredDirs = ProviderPackageDiscovery::readConfiguredDirectories(
        KConfigGroup(config, QStringLiteral("ProviderDirectories")));
    const auto packages = ProviderPackageDiscovery::discoverPackages(
        configuredDirs, customPackagePaths, &m_shadowedPackages);
    m_packages.clear();
    qCDebug(KLOOKUP_PLUGINS) << "Discovered scripted packages count:" << packages.size()
                             << "shadowed:" << m_shadowedPackages.size();

    KConfigGroup providersGroup(config, QStringLiteral("Providers"));

    for (auto pkg : packages) {
        pkg.setTrusted(pkg.approved(providersGroup));
        if (pkg.isTrusted() && !providersGroup.hasKey(pkg.id() + QStringLiteral("_Approval")))
            pkg.saveApproval(providersGroup, true);
        const bool isEnabled = ProviderEligibility::resolve(providersGroup, KConfigGroup(config, QStringLiteral("ProviderGroups")), pkg.id(), pkg.manifest().classification).enabled;
        pkg.setEnabled(isEnabled);
        providersGroup.writeEntry(pkg.id() + QStringLiteral("_LastPath"), pkg.packageDir());
        providersGroup.writeEntry(pkg.id() + QStringLiteral("_LastProvenance"), pkg.provenance());
        ProviderPackageStatus record{pkg, QStringLiteral("Ready")};
        if (!pkg.isValid()) record.status = pkg.validationError();
        else if (pkg.runtime() != QLatin1String("javascript")) record.status = QStringLiteral("Unsupported runtime: %1").arg(pkg.runtime());
        else if (!isEnabled) record.status = ProviderDefaults::reason(pkg.id()).isEmpty() ? QStringLiteral("Disabled") : ProviderDefaults::reason(pkg.id());
        else if (!pkg.isTrusted()) record.status = QStringLiteral("Approval required");
        m_packages.append(record);
        if (!pkg.isValid() || pkg.runtime() != QLatin1String("javascript") || !pkg.isTrusted() || !isEnabled) continue;

        QString loadError;
        auto *adapter = createScriptedAdapter(pkg, this, &loadError);
        if (!adapter) { m_packages.last().status = QStringLiteral("Load failed: %1").arg(loadError); continue; }
        adapter->setProperty(ClipboardPolicy::ProviderIdentityTokenProperty,
                             ClipboardPolicy::providerIdentityToken(pkg.id(), QString::fromLatin1(pkg.approvalFingerprint())));
        m_scriptedAdapters.append(adapter);

        // Precedence: trusted scripted provider overrides native provider with same ID
        int existingIdx = -1;
        for (int i = 0; i < m_providers.size(); ++i) {
            if (m_providers[i]->id() == pkg.id()) {
                existingIdx = i;
                break;
            }
        }

        if (existingIdx != -1) {
            SearchProvider *nativeProvider = m_providers[existingIdx];
            m_fallbackProviders.insert(pkg.id(), nativeProvider);
            m_verifiedLocalProviderIds.remove(pkg.id());
            m_providers[existingIdx] = adapter;
            qCDebug(KLOOKUP_PLUGINS) << "Scripted provider" << pkg.id() << "overrides native provider with same ID.";
        } else {
            loadedProviderIds.insert(pkg.id());
            m_providers.append(adapter);
            qCDebug(KLOOKUP_PLUGINS) << "Loaded scripted provider:" << pkg.id();
        }
    }

    for (const auto &key : providersGroup.keyList()) {
        if (!key.endsWith(QStringLiteral("_LastPath"))) continue;
        const QString id = key.chopped(9);
        bool found = false;
        for (const auto &record : m_packages) if (record.package.id() == id) found = true;
        if (found) continue;
        const QString oldPath = providersGroup.readEntry(key, QString());
        const QString source = providersGroup.readEntry(id + QStringLiteral("_LastProvenance"), QStringLiteral("custom"));
        const auto type = source == QLatin1String("system") ? ProviderPackage::LocationType::System :
                          source == QLatin1String("user") ? ProviderPackage::LocationType::User : ProviderPackage::LocationType::Custom;
        auto missing = ProviderPackage::fromDirectory(oldPath, type);
        missing.setEnabled(ProviderEligibility::resolve(providersGroup, KConfigGroup(config, QStringLiteral("ProviderGroups")), id, missing.manifest().classification).enabled);
        m_packages.append({missing, QStringLiteral("Package missing from discovery; reinstall or retry")});
    }
    providersGroup.sync();

    for (SearchProvider *provider : m_providers) {
        restoreProviderState(provider);
    }
    refreshDashboardScopes();

    qCDebug(KLOOKUP_PLUGINS) << "Plugin discovery finished. Total loaded providers:" << m_providers.size();
}

void MainWindow::rescanProviders()
{
    loadPlugins(m_customPackagePaths, m_customPluginPaths);
}

void MainWindow::refreshDashboardScopes()
{
    if (!m_dashboard)
        return;
    QList<QPair<QString, ProviderClassification>> scopes;
    for (SearchProvider *provider : std::as_const(m_providers)) {
        if (provider && provider->isEnabled())
            scopes.append({provider->id(), provider->classification()});
    }
    m_dashboard->setAvailableScopes(scopes);
}

SearchProvider *MainWindow::provider(const QString &id) const
{
    for (SearchProvider *p : m_providers) {
        if (p->id() == id) {
            return p;
        }
    }
    return nullptr;
}

SearchProvider *MainWindow::fallbackProvider(const QString &id) const
{
    return m_fallbackProviders.value(id, nullptr);
}

bool MainWindow::switchToFallback(const QString &id)
{
    SearchProvider *fallback = m_fallbackProviders.value(id, nullptr);
    if (!fallback) {
        return false;
    }
    for (int i = 0; i < m_providers.size(); ++i) {
        if (m_providers[i]->id() == id) {
            SearchProvider *current = m_providers[i];
            m_providers[i] = fallback;
            m_scriptedAdapters.removeAll(current);
            if (current != fallback) {
                delete current;
            }
            m_fallbackProviders.remove(id);
            fallback->setProperty(ClipboardPolicy::ProviderIdentityTokenProperty,
                                  ClipboardPolicy::providerIdentityToken(fallback->id()));
            restoreVerifiedLocalStatus(fallback);
            qCDebug(KLOOKUP_PLUGINS) << "Switched provider" << id << "back to native fallback.";
            return true;
        }
    }
    return false;
}

void MainWindow::setNetworkAccessManagerFactory(std::function<QNetworkAccessManager *(QObject *)> factory)
{
    m_namFactory = std::move(factory);
}

void MainWindow::setPackageTrusted(const QString &id, bool trusted)
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Providers"));
    for (const auto &record : m_packages) {
        if (record.package.id() == id) {
            const auto current = ProviderPackage::fromDirectory(record.package.packageDir(), record.package.locationType(), record.package.symlinkPolicy());
            // Never approve contents the caller has not reviewed.
            if (!trusted || (current.isValid() && current.approvalFingerprint() == record.package.approvalFingerprint()))
                record.package.saveApproval(group, trusted);
            return;
        }
    }
}

bool MainWindow::isPackageTrusted(const QString &id) const
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Providers"));
    for (const auto &record : m_packages) if (record.package.id() == id) return record.package.approved(group);
    return false;
}

void MainWindow::restoreProviderState(SearchProvider* provider)
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    KConfigGroup providersGroup(config, QStringLiteral("Providers"));
    provider->setEnabled(ProviderEligibility::resolve(providersGroup, KConfigGroup(config, QStringLiteral("ProviderGroups")), provider->id(), provider->classification()).enabled);
}
void MainWindow::performSearch(const QString &query)
{
    performSearchInternal(query, false, true);
}
void MainWindow::performSearchInternal(const QString &query, bool clipboard, bool recordActivity)
{
    if (clipboard) {
        performAutomaticLookup(query, QueryScope::all());
        return;
    }
    performSearchScoped(query, QueryScope::all(), false, recordActivity);
}

QueryScope MainWindow::automaticLookupScopeForPolicy(const ClipboardPolicy::Policy &policy) const
{
    QSet<QString> allowed;
    for (SearchProvider *providerTemplate : std::as_const(m_providers)) {
        if (!providerTemplate || !providerTemplate->isEnabled())
            continue;
        const QString id = providerTemplate->id();
        if (m_verifiedLocalProviderIds.contains(id)) {
            allowed.insert(id);
            continue;
        }
        const QString identityToken = providerIdentityTokenForProvider(providerTemplate);
        if (policy.permitsAutoOnlineProvider(id, identityToken, providerTemplate->classification().facets))
            allowed.insert(id);
    }
    return QueryScope::only(allowed);
}

void MainWindow::performAutomaticLookup(const QString &query, const QueryScope &scope)
{
    const auto policy = effectiveClipboardPolicy();
    const QueryScope policyScope = automaticLookupScopeForPolicy(policy);
    QueryScope effectiveScope = policyScope;
    if (scope.restricted) {
        QSet<QString> intersected = policyScope.sourceIds;
        intersected.intersect(scope.sourceIds);
        effectiveScope = QueryScope::only(intersected);
    }
    if (policy.autoHistoryMode == ClipboardPolicy::AutoHistoryMode::Always && m_recent) {
        m_recent->recordSearch(query, true);
    }

    SearchTab *tab = m_reusableAutoTab.data();
    const int existingIndex = tab ? m_tabWidget->indexOf(tab) : -1;
    if (!tab || existingIndex <= 0 || !tab->isAutomaticResultsTab() || tab->isPromotedFromAutomatic()) {
        tab = new SearchTab(query, this);
        tab->setAutomaticResultsMode(true);
        tab->setProperty("automaticClipboardQuery", true);
        connectSearchTab(tab);
        connect(tab, &SearchTab::promotedFromAutomatic, this, [this, tab](const QString &promotedQuery, const QString &) {
            KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
            const auto currentPolicy = ClipboardPolicy::read(group);
            if (currentPolicy.autoHistoryMode == ClipboardPolicy::AutoHistoryMode::OnInteraction && m_recent) {
                m_recent->recordSearch(promotedQuery, false);
            }
            if (const int idx = m_tabWidget->indexOf(tab); idx > 0)
                m_tabWidget->setTabToolTip(idx, QString());
            if (m_reusableAutoTab.data() == tab)
                m_reusableAutoTab.clear();
        });
        m_reusableAutoTab = tab;
        const int prevIndex = m_tabWidget->currentIndex();
        const int idx = m_tabWidget->addTab(tab, query);
        m_tabWidget->setTabToolTip(idx, i18n("Automatic results tab — interact or click Pin to keep"));
        if (prevIndex >= 0 && prevIndex < m_tabWidget->count())
            m_tabWidget->setCurrentIndex(prevIndex);
    } else {
        tab->resetForAutomaticQuery(query);
        tab->setSourceChoices(searchSourceChoices());
        m_tabWidget->setTabText(existingIndex, query);
        m_tabWidget->setTabToolTip(existingIndex, i18n("Automatic results tab — interact or click Pin to keep"));
    }

    if (effectiveScope.restricted)
        tab->applySourceEligibility(effectiveScope.sourceIds);

    for (SearchProvider *providerTemplate : m_providers) {
        if (!providerTemplate->isEnabled()) continue;
        if (!effectiveScope.includes(providerTemplate->id())) continue;

        tab->startProvider(providerTemplate->cloneForSearch(tab), m_authManager->sessionFor(providerTemplate));
    }
}

void MainWindow::performSearchScoped(const QString &query, const QueryScope &scope, bool clipboard, bool recordActivity)
{
    if (clipboard) {
        performAutomaticLookup(query, scope);
        return;
    }
    if (recordActivity)
        m_recent->recordSearch(query, clipboard);
    SearchTab *tab = new SearchTab(query, this);
    tab->setProperty("automaticClipboardQuery", clipboard);
    connectSearchTab(tab);
    if (scope.restricted)
        tab->applySourceEligibility(scope.sourceIds);
    int index = m_tabWidget->addTab(tab, query);
    m_tabWidget->setCurrentIndex(index);

    for (SearchProvider *providerTemplate : m_providers) {
        if (!providerTemplate->isEnabled()) continue;
        if (!scope.includes(providerTemplate->id())) continue;

        tab->startProvider(providerTemplate->cloneForSearch(tab), m_authManager->sessionFor(providerTemplate));
    }
}

bool MainWindow::queryClose()
{
    setTemporaryAutoLookup(false);
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    KConfigGroup genGroup(config, QStringLiteral("General"));
    bool minimizeToTray = genGroup.readEntry(QStringLiteral("MinimizeToTray"), true);
    bool clearTabsOnClose = genGroup.readEntry(QStringLiteral("ClearTabsOnClose"), false);

    if (clearTabsOnClose) {
        clearSearchTabs();
    }

    if (minimizeToTray && m_trayIcon->isVisible() && !qApp->isSavingSession()) {
        hide();
        return false;
    }
    // A normal close and session shutdown can destroy the window before the
    // application emits aboutToQuit.  Save while all session widgets are live;
    // aboutToQuit provides the same guarantee for explicit Quit actions.
    saveSettings();
    for (auto win : QList<QPointer<SearchWindow>>(m_searchWindows)) {
        if (win) win->close();
    }
    for (auto win : QList<QPointer<ResultDetailWindow>>(m_detailWindows)) {
        if (win) win->close();
    }
    return true;
}

void MainWindow::clearSearchTabs()
{
    m_reusableAutoTab.clear();
    while (m_tabWidget->count() > 1) {
        QWidget *widget = m_tabWidget->widget(1);
        m_tabWidget->removeTab(1);
        delete widget;
    }
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    KConfigGroup tabGroup(config, QStringLiteral("OpenTabs"));
    tabGroup.deleteGroup();
    tabGroup.writeEntry("Count", 0);
    config->sync();
}

void MainWindow::connectSearchTab(SearchTab *tab)
{
    connect(tab, &SearchTab::resultViewed, m_recent, &RecentActivity::recordViewed);
    connect(tab, &SearchTab::popOutRequested, this, [this, tab] { popOutSearchTab(tab); });
    connect(tab, &SearchTab::settingsRequested, this, &MainWindow::openProviderSettings);
    connect(tab, &SearchTab::detailWindowCreated, this, [this](ResultDetailWindow *win) {
        if (win) {
            m_detailWindows.append(win);
            connect(win, &ResultDetailWindow::windowClosing, this, [this, win] {
                m_detailWindows.removeAll(win);
            });
        }
    });
    // Install provider eligibility on both ordinary and independent tabs.
    configureSourceSelection(tab);
}

void MainWindow::trackSearchWindow(SearchWindow *window)
{
    m_searchWindows.append(window);
    if (auto *action = window->findChild<QAction *>(QStringLiteral("returnSearchToMainWindow")))
        connect(this, &QObject::destroyed, action, [action] { action->setEnabled(false); });
    connect(window, &SearchWindow::windowClosing, this, [this, window] { m_searchWindows.removeAll(window); });
    connect(window, &SearchWindow::returnToMainRequested, this, [this](SearchWindow *source) { returnSearchToMain(source); });
}

SearchWindow *MainWindow::openSearchInNewWindow(const QString &query, const QueryScope &scope)
{
    auto *window = new SearchWindow(query, m_providers, m_authManager, nullptr, scope);
    trackSearchWindow(window);
    connectSearchTab(window->searchTab());
    if (scope.restricted && window->searchTab())
        window->searchTab()->applySourceEligibility(scope.sourceIds);
    window->show(); window->raise(); window->activateWindow();
    return window;
}

SearchWindow *MainWindow::popOutSearchTab(SearchTab *tab)
{
    const int index = tab ? m_tabWidget->indexOf(tab) : -1;
    if (index <= 0) return nullptr;
    // Attaching the existing widget transfers every provider, pending request,
    // loaded result/detail and continuation with it; no search is dispatched.
    auto *window = new SearchWindow(tab);
    if (window->searchTab() != tab || window->centralWidget() != tab) {
        m_tabWidget->insertTab(index, tab, tab->query());
        delete window;
        return nullptr;
    }
    const int remainingIndex = m_tabWidget->indexOf(tab);
    if (remainingIndex >= 0) m_tabWidget->removeTab(remainingIndex);
    trackSearchWindow(window);
    window->show(); window->raise(); window->activateWindow();
    return window;
}

bool MainWindow::returnSearchToMain(SearchWindow *window)
{
    if (!window || !m_searchWindows.contains(window) || !window->searchTab()) return false;
    auto *tab = window->takeSearchTab();
    const int index = m_tabWidget->addTab(tab, tab->query());
    m_tabWidget->setCurrentIndex(index);
    tab->show();
    window->close(); // The returned tab is already owned by the main tab widget.
    show(); raise(); activateWindow();
    return true;
}

ResultDetailWindow *MainWindow::openResultDetailsInNewWindow(const SearchResult &result,
                                                            const QString &providerName,
                                                            const ResultMetadata &metadata,
                                                            const QString &contentHtml)
{
    auto *detail = new ResultDetailWindow(result, providerName, metadata, contentHtml);
    m_detailWindows.append(detail);
    connect(detail, &ResultDetailWindow::windowClosing, this, [this, detail] {
        m_detailWindows.removeAll(detail);
    });
    detail->show();
    detail->raise();
    detail->activateWindow();
    return detail;
}

QList<SearchWindow *> MainWindow::searchWindows() const
{
    const_cast<MainWindow *>(this)->m_searchWindows.removeIf([](const QPointer<SearchWindow> &win) {
        return !win;
    });
    QList<SearchWindow *> result;
    for (const auto &win : m_searchWindows) {
        if (win) {
            result.append(win.data());
        }
    }
    return result;
}

QList<ResultDetailWindow *> MainWindow::detailWindows() const
{
    const_cast<MainWindow *>(this)->m_detailWindows.removeIf([](const QPointer<ResultDetailWindow> &win) {
        return !win;
    });
    QList<ResultDetailWindow *> result;
    for (const auto &win : m_detailWindows) {
        if (win) {
            result.append(win.data());
        }
    }
    return result;
}

void MainWindow::loadSettings()
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));

    KConfigGroup tabGroup(config, QStringLiteral("OpenTabs"));
    int size = tabGroup.readEntry("Count", 0);
    for (int i = 0; i < size; ++i) {
        QString query = tabGroup.readEntry(QStringLiteral("Tab%1").arg(i), QString());
        if (!query.isEmpty()) {
            performSearchInternal(query, false, false);
        }
    }

    KConfigGroup historyGroup(config, QStringLiteral("History"));
    m_dashboard->loadHistory(historyGroup.readEntry("SearchHistory", QStringList()));
}

void MainWindow::saveSettings()
{
    if (m_settingsSaved) {
        return;
    }

    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));

    KConfigGroup tabGroup(config, QStringLiteral("OpenTabs"));
    tabGroup.deleteGroup();

    int writeIndex = 0;
    for (int i = 1; i < m_tabWidget->count(); ++i) {
        // Automatic clipboard queries are session-only. Otherwise the tab session
        // would persist captured text even with recent-clipboard storage disabled.
        if (m_tabWidget->widget(i)->property("automaticClipboardQuery").toBool())
            continue;
        QString query = m_tabWidget->tabText(i);
        tabGroup.writeEntry(QStringLiteral("Tab%1").arg(writeIndex++), query);
    }
    tabGroup.writeEntry("Count", writeIndex);

    KConfigGroup historyGroup(config, QStringLiteral("History"));
    historyGroup.writeEntry("SearchHistory", m_dashboard->saveHistory());

    config->sync();
    m_settingsSaved = true;
}

bool MainWindow::clipboardSearchNotificationsEnabled() const
{
    // Explicitly suppressed by default as per issue #39 policy.
    // If we want it configurable later, we add the config check here.
    return false;
}

void MainWindow::emitClipboardNotification(const QString &text)
{
    KNotification *notification = new KNotification(QStringLiteral("ClipboardSearch"), KNotification::CloseOnTimeout, this);
    notification->setComponentName(QStringLiteral("org.kde.klookup"));
    notification->setText(QStringLiteral("Searching for: ") + text);
    notification->sendEvent();
}

void MainWindow::loadWalletCredentials(SearchProvider *provider)
{
    // Register authentication state only. Opening even an unlocked KWallet can
    // ask for permission; restoring secrets is an explicit Settings action.
    m_authManager->sessionFor(provider);
}

bool MainWindow::isWalletOpen() const
{
#ifndef Q_OS_WASM
    return KWallet::Wallet::isOpen(KWallet::Wallet::LocalWallet());
#else
    return false;
#endif
}

void MainWindow::readWalletPasswordAndSet(SearchProvider *provider)
{
    Q_UNUSED(provider);
    // Kept as a compatibility/testing seam. Never open wallets during lookup.
}

ProviderApiV1::ProviderV1ToLegacyAdapter *MainWindow::createScriptedAdapter(ProviderPackage pkg, QObject *parent, QString *error)
{
    pkg.setEnabled(true); // This instance is authorized for a deliberately selected search.
    auto namFactory = m_namFactory;
    CredentialStore *store = m_authManager ? m_authManager->credentialStore() : nullptr;
    ProviderApiV1::ProviderV1ToLegacyAdapter::Factory factory = [pkg, namFactory, store, window = QPointer<MainWindow>(this)](QObject *parent) -> ProviderApiV1::ProviderV1 * {
        QNetworkAccessManager *nam = namFactory ? namFactory(parent) : nullptr;
        auto *hostService = new ProviderHost::ProviderHostService(pkg, parent, nam);
        CredentialStore *actualStore = store;
        if (!actualStore && window && window->authManager()) {
            actualStore = window->authManager()->credentialStore();
        }
        if (actualStore) {
            hostService->setCredentialStore(actualStore);
        }
        auto *provider = new JsProvider(pkg, parent, hostService);
        hostService->setParent(provider);
        if (window) connect(window, &MainWindow::packageReloaded, provider, [provider, pkg](const QString &id) {
            if (id == pkg.id()) provider->invalidate();
        });
        if (nam && nam->parent() == parent) nam->setParent(hostService);
        return provider;
    };


    auto *adapter = new ProviderApiV1::ProviderV1ToLegacyAdapter(factory, parent);
    auto *js = qobject_cast<JsProvider *>(adapter->underlyingProvider());
    if (!js || !js->isLoaded()) {
        if (error) *error = js ? js->loadError() : QStringLiteral("No instance");
        delete adapter; return nullptr;
    }
    adapter->setEnabled(true);
    return adapter;
}

QList<SearchSourceChoice> MainWindow::searchSourceChoices() const
{
    const auto config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    const KConfigGroup providers(config, QStringLiteral("Providers")), groups(config, QStringLiteral("ProviderGroups"));
    QMap<QString, SearchSourceChoice> choices;
    for (auto *provider : m_providers) {
        const auto decision = ProviderEligibility::resolve(providers, groups, provider->id(), provider->classification());
        const bool explicitOff = providers.hasKey(provider->id() + QStringLiteral("_Enabled")) && !providers.readEntry(provider->id() + QStringLiteral("_Enabled"), false);
        choices.insert(provider->id(), {provider->id(), provider->name(), decision.reason, decision.enabled, !explicitOff, provider->classification()});
    }
    for (const auto &record : m_packages) {
        const auto &package = record.package;
        const auto decision = ProviderEligibility::resolve(providers, groups, package.id(), package.manifest().classification);
        const bool available = package.isValid() && package.approved(providers);
        if (!available && choices.contains(package.id()) && provider(package.id()) &&
            !qobject_cast<ProviderApiV1::ProviderV1ToLegacyAdapter *>(provider(package.id()))) continue;
        const bool explicitOff = providers.hasKey(package.id() + QStringLiteral("_Enabled")) && !providers.readEntry(package.id() + QStringLiteral("_Enabled"), false);
        choices.insert(package.id(), {package.id(), package.name(), available ? decision.reason : record.status, decision.enabled && available, available && !explicitOff, package.manifest().classification});
    }
    return choices.values();
}

void MainWindow::configureSourceSelection(SearchTab *tab)
{
    tab->setSourceChoices(searchSourceChoices());
    connect(tab, &SearchTab::searchSelectedSourcesRequested, this, [this, tab](const QSet<QString> &sources) { searchSelectedSources(tab, sources); });
}

void MainWindow::searchSelectedSources(SearchTab *tab, const QSet<QString> &selected)
{
    const auto config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    const KConfigGroup providers(config, QStringLiteral("Providers")), groups(config, QStringLiteral("ProviderGroups"));
    QSet<QString> allowed;
    for (const auto &choice : searchSourceChoices()) if (selected.contains(choice.id) && choice.selectable) allowed.insert(choice.id);
    tab->applySourceEligibility(allowed);
    for (const auto &id : allowed) {
        if (tab->hasProvider(id)) continue;
        if (auto *source = provider(id)) {
            const auto decision = ProviderEligibility::resolve(providers, groups, id, source->classification(), true);
            if (!decision.enabled) continue;
            auto *copy = source->clone(tab); if (copy) copy->setEnabled(true);
            tab->startProvider(copy, m_authManager->sessionFor(source));
        } else {
            for (auto record : m_packages) if (record.package.id() == id && record.package.isValid() && record.package.approved(providers)) {
                record.package.setTrusted(true);
                if (auto *copy = createScriptedAdapter(record.package, tab)) tab->startProvider(copy);
            }
        }
    }
}
