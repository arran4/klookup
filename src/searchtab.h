#ifndef SEARCHTAB_H
#define SEARCHTAB_H

#include "searchprovider.h"
#include "providereligibility.h"
#include <QDateTime>
#include <QMap>
#include <QPointer>
#include <QSet>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QWidget>

class QPushButton;
class QToolButton;
class QHBoxLayout;
class QLabel;
class ProviderAuthSession;
class SourceLink;
class QMenu;
class ResultDetailWindow;
class QSplitter;
class QStackedWidget;
class MangaBakaExperimentalWidget;
class ProviderPresentationWidget;

class FlowLayout;

class SearchTab : public QWidget
{
    Q_OBJECT
public:
    explicit SearchTab(const QString &query, QWidget *parent = nullptr);
    ~SearchTab() override;
    QMenu *createResultMenu(QTreeWidgetItem *item);
    ResultDetailWindow *openResultDetailsInNewWindow(QTreeWidgetItem *item);
    void startProvider(SearchProvider *provider, ProviderAuthSession *authentication = nullptr);
    void addResults(const QString &providerName, const QList<SearchResult> &results, const QString &providerId = {});
    void setSourceChoices(const QList<SearchSourceChoice> &choices);
    void applySourceEligibility(const QSet<QString> &selected);
    bool hasProvider(const QString &id) const { return m_states.contains(id); }
    void setError(const QString &providerName, const QString &errorMsg);

    QString query() const { return m_query; }
    void setAutomaticResultsMode(bool automatic);
    bool isAutomaticResultsTab() const { return m_automaticMode; }
    bool isPromotedFromAutomatic() const { return m_promoted; }
    quint64 queryGeneration() const { return m_queryGeneration; }
    void resetForAutomaticQuery(const QString &query);
    void markUserInteracted(const QString &reason = {});
    void setPoppedOut(bool poppedOut);
    QSplitter *mainSplitter() const;
    QWidget *emptyStateWidget() const;

    void restoreLayout();
    void resetMainSplitterSizes();

signals:
    void searchSelectedSourcesRequested(const QSet<QString> &sources);
    void resultViewed(const QString &providerId, const SearchResult &result);
    void detailWindowCreated(ResultDetailWindow *window);
    void popOutRequested();
    void settingsRequested(const QString &providerId, const QString &target = {});
    void promotedFromAutomatic(const QString &query, const QString &reason);

public slots:
    void loadMore(const QString &providerId);
    void loadDetails(bool refresh = false);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onResultClicked(QTreeWidgetItem *item, int column);

private:
    enum class StatusKind {
        Neutral,
        Loading,
        Pagination,
        RetryableError,
        SettingsError,
        TerminalError,
    };
    struct ProviderState {
        QPointer<SearchProvider> provider;
        QPointer<ProviderAuthSession> authentication;
        QTreeWidgetItem *group = nullptr;
        QTreeWidgetItem *status = nullptr;
        QMap<QString, QTreeWidgetItem *> items;
        QString nextToken;
        QSet<QString> seenTokens;
        quint64 pending = 0;
        bool started = false;
        bool hasFailure = false;
        int orderIndex = 0;
        QDateTime retryAt;
        QDateTime detailRetryAt;
    };
    QTreeWidgetItem *groupForName(const QString &name);
    void appendResults(QTreeWidgetItem *group, const QList<SearchResult> &results, ProviderState *state = nullptr, const QString &providerIdOverride = {});
    void showResultMenu(QTreeWidgetItem *item, const QPoint &globalPosition);
    StatusKind classifyError(const SearchProvider *provider, const QString &error, int retryMs, bool authFailure, QString *settingsTarget) const;
    void sortProviderGroups();
    void pageStatus(ProviderState &state, const QString &text, StatusKind kind, const QString &settingsTarget = {});
    void renderResult(QTreeWidgetItem *item);
    void loadInitialDetails();
    void updateDetailsControl();
    QWidget *createEmptyStateWidget(QWidget *parent);
    void saveLayout(QSplitter *changed);

    void updateDisplayFilters();
    void applyDisplayFilters();
    void rebuildExpandScopeMenu();
    QMap<QString, QToolButton *> m_filterButtons;
    QSet<QString> m_selectedFacets;
    FlowLayout *m_filterLayout = nullptr;
    QLabel *m_filterStatus = nullptr;
    bool sourceEligible(SearchProvider *provider) const;
    bool m_respectSourcePolicy = false;
    bool m_hasTemporarySelection = false;
    QSet<QString> m_appliedSources;
    QSet<QString> m_sourceDraft;
    QList<SearchSourceChoice> m_sourceChoices;
    QSet<QString> m_pendingExpansionSources;
    QToolButton *m_sourceButton = nullptr;
    QPushButton *m_applySources = nullptr;
    QPushButton *m_expandScopeButton = nullptr;
    QToolButton *m_expandScopeMenuButton = nullptr;
    QString m_query;
    QSplitter *m_mainSplitter = nullptr;
    QStackedWidget *m_detailStack = nullptr;
    QWidget *m_emptyStateWidget = nullptr;
    QWidget *m_detailContainer = nullptr;

    QTreeWidget *m_resultsTree;
    QStackedWidget *m_summaryStack = nullptr;
    QTextBrowser *m_detailsView;
    MangaBakaExperimentalWidget *m_mangaBakaExperimentalView = nullptr;
    ProviderPresentationWidget *m_structuredPresentationView = nullptr;
    QPushButton *m_presentationSwitchButton = nullptr;
    QHash<QString, bool> m_sessionPresentationOverrides;
    QPushButton *m_rawDataButton = nullptr;
    SourceLink *m_sourceLink;
    QPushButton *m_detailsButton;
    QPushButton *m_openDetailsWindowButton = nullptr;
    QPushButton *m_popOutButton = nullptr;
    QPushButton *m_pinAutoTabButton = nullptr;
    QLabel *m_autoBadge = nullptr;
    QLabel *m_queryLabel = nullptr;
    bool m_automaticMode = false;
    bool m_promoted = false;
    bool m_suppressInteractionTracking = false;
    quint64 m_queryGeneration = 0;
    QMap<QString, ProviderState> m_states;
    quint64 m_nextRequest = 0;
    int m_nextProviderOrder = 0;
    quint64 m_detailRequest = 0;
    QString m_detailProvider;
    QString m_detailId;
    QTreeWidgetItem *m_selected = nullptr;
};
#endif
