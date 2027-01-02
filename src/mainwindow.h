#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <KXmlGuiWindow>
#include <QTabWidget>
#include <QSet>
#include <functional>
#include "searchprovider.h"
#include "providerpackage.h"
#include "clipboardpolicy.h"
#include "searchdashboard.h"
#include "searchwindow.h"
#include "providereligibility.h"
#include "resultdetailwindow.h"
#include "searchtab.h"

class QSystemTrayIcon;
class QPluginLoader;
class ProviderAuthManager;
class GlobalShortcuts;
class RecentActivity;
class SearchTab;
class QNetworkAccessManager;
class QTimer;
class QAction;
class QToolBar;

class MainWindow : public KXmlGuiWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

public slots:
    void performSearch(const QString &query);
    void processClipboardText(const QString &text, bool autoSearch);

    void showSearch();
    void showSearchViaShortcut();
    void searchClipboardNow();
    void notifyClipboardShortcutUsed();
    void setAutoLookupPaused(bool paused);
    bool isAutoLookupPaused() const;
    void restoreFromTray();
    void clearSearchTabs();

    SearchWindow *openSearchInNewWindow(const QString &query, const QueryScope &scope = QueryScope::all());
    SearchWindow *popOutSearchTab(SearchTab *tab);
    bool returnSearchToMain(SearchWindow *window);
    ResultDetailWindow *openResultDetailsInNewWindow(const SearchResult &result,
                                                    const QString &providerName = QString(),
                                                    const ResultMetadata &metadata = ResultMetadata(),
                                                    const QString &contentHtml = QString());
    QList<SearchWindow *> searchWindows() const;
    QList<ResultDetailWindow *> detailWindows() const;

    void restoreProviderState(SearchProvider* provider);

    const QList<SearchProvider*> &providers() const { return m_providers; }
    SearchProvider *provider(const QString &id) const;
    SearchProvider *fallbackProvider(const QString &id) const;
    bool switchToFallback(const QString &id);
    void loadPlugins(const QStringList &customPackagePaths = {}, const QStringList &customPluginPaths = {},
                     const QStringList &packageIdsToInvalidate = {});
    void rescanProviders();
    void setNetworkAccessManagerFactory(std::function<QNetworkAccessManager *(QObject *)> factory);
    void setPackageTrusted(const QString &id, bool trusted);
    bool isPackageTrusted(const QString &id) const;
    const QList<ProviderPackageStatus> &packages() const { return m_packages; }
    const QList<ProviderPackage> &shadowedPackages() const { return m_shadowedPackages; }
    ProviderAuthManager *authManager() const { return m_authManager; }
    SearchTab *reusableAutoTab() const { return m_reusableAutoTab.data(); }
    bool isVerifiedLocalProvider(const QString &id) const { return m_verifiedLocalProviderIds.contains(id); }
    QueryScope automaticLookupScopeForPolicy(const ClipboardPolicy::Policy &policy) const;

signals:
    void packageReloaded(const QString &id);

protected:
    bool queryClose() override;
    void changeEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void onClipboardChanged();
    void onSelectionChanged();
    void showSettingsDialog();
    void openProviderSettings(const QString &providerId, const QString &target = {});
    void configureShortcuts();

private:
    void connectSearchTab(SearchTab *tab);
    void trackSearchWindow(SearchWindow *window);
    ProviderApiV1::ProviderV1ToLegacyAdapter *createScriptedAdapter(ProviderPackage package, QObject *parent, QString *error = nullptr);
    QList<SearchSourceChoice> searchSourceChoices() const;
    void configureSourceSelection(SearchTab *tab);
    void searchSelectedSources(SearchTab *tab, const QSet<QString> &selected);
    void performSearchInternal(const QString &query, bool clipboard, bool recordActivity);
    void performSearchScoped(const QString &query, const QueryScope &scope, bool clipboard, bool recordActivity);
    void performAutomaticLookup(const QString &query, const QueryScope &scope);
    void refreshDashboardScopes();
    void loadSettings();
    void saveSettings();
    void setupActions();
    void setupTrayIcon();
    void setupLookupToolbar();
    void closeSearchTab(int index);
    bool hasVisibleKLookupWindow() const;
    void handleClipboardEvent(ClipboardPolicy::Event event);
    void dispatchPendingAutoLookup();
    void setTemporaryAutoLookup(bool enabled);
    void cancelPendingAutoLookup();
    ClipboardPolicy::Policy effectiveClipboardPolicy() const;
    void restoreVerifiedLocalStatus(SearchProvider *provider);
    static QString providerIdentityTokenForProvider(const SearchProvider *provider);

    QTabWidget *m_tabWidget;
    SearchDashboard *m_dashboard;
    RecentActivity *m_recent = nullptr;
    // Plugin root objects are owned by their QPluginLoader instances.  Keep each
    // accepted loader alive for as long as its provider is used.
    QList<QPluginLoader *> m_providerLoaders;
    QList<SearchProvider*> m_providers;
    QHash<QString, SearchProvider *> m_fallbackProviders;
    QList<SearchProvider *> m_scriptedAdapters;
    QList<ProviderPackageStatus> m_packages;
    QSet<QString> m_verifiedBuiltinNativeLocalIds;
    QSet<QString> m_verifiedLocalProviderIds;
    QList<ProviderPackage> m_shadowedPackages;
    QStringList m_customPackagePaths;
    QStringList m_customPluginPaths;
    std::function<QNetworkAccessManager *(QObject *)> m_namFactory;
    QSystemTrayIcon *m_trayIcon;
    QString m_lastAutoSearchClipboardText;
    QString m_lastCapturedClipboardText;
    QString m_pendingAutoLookupText;
    QTimer *m_autoLookupDebounceTimer = nullptr;
    QToolBar *m_lookupToolbar = nullptr;
    QAction *m_pauseAutoLookupAction = nullptr;
    QAction *m_temporaryAutoLookupAction = nullptr;
    bool m_temporaryAutoLookup = false;
    bool m_clipboardReady = false;
    bool m_autoLookupPaused = false;
    bool m_hadFocus = false;
    bool m_settingsSaved = false;
    ProviderAuthManager *m_authManager;
    GlobalShortcuts *m_globalShortcuts = nullptr;
    QList<QPointer<SearchWindow>> m_searchWindows;
    QList<QPointer<ResultDetailWindow>> m_detailWindows;
    QPointer<SearchTab> m_reusableAutoTab;

protected:
    virtual void loadWalletCredentials(SearchProvider *provider);
    virtual bool clipboardSearchNotificationsEnabled() const;
    virtual void emitClipboardNotification(const QString &text);

    // Narrow virtual wallet operations for testing
    virtual bool isWalletOpen() const;
    virtual void readWalletPasswordAndSet(SearchProvider *provider);

    friend class MainWindowTest;
    friend class ClipboardCaptureAndShortcutsTest;
};

#endif // MAINWINDOW_H
