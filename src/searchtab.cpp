#include "searchtab.h"
#include "mangabakaexperimentalmodel.h"
#include "mangabakaexperimentalwidget.h"
#include "presentationpolicy.h"
#include "providerpresentationwidget.h"
#include "flowlayout.h"
#include "splitterkeyboard.h"
#include "languagepreferences.h"
#include <KLocalizedString>
#include "providerauthsession.h"
#include "resultactions.h"
#include "resultdetailwindow.h"
#include "searchcontinuation.h"
#include "sourcelink.h"
#include "sourceurl.h"
#include <KColorScheme>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <KLocalizedString>
#include <QUrl>
#include <QVBoxLayout>
#include <functional>
#include <algorithm>
#include <utility>

namespace
{
constexpr int ProviderRole = Qt::UserRole + 1;
constexpr int DetailLoadedRole = Qt::UserRole + 2;
constexpr int DetailTokenRole = Qt::UserRole + 3;
constexpr int MetadataRole = Qt::UserRole + 4;
constexpr int ContentRole = Qt::UserRole + 5;

QString formatListTitle(const QString &providerId, const SearchResult &result)
{
    if (providerId == QLatin1String("mangabaka")) {
        const QString type = result.type.trimmed();
        if (!type.isEmpty())
            return QStringLiteral("%1 (%2)").arg(result.title, type);
    }
    return result.title;
}
} // namespace

SearchTab::SearchTab(const QString &query, QWidget *parent)
    : QWidget(parent)
    , m_query(query)
    , m_resultsTree(nullptr)
    , m_detailsView(nullptr)
    , m_sourceLink(nullptr)
    , m_detailsButton(nullptr)
{
    auto *rootLayout = new QHBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);

    m_mainSplitter = new QSplitter(Qt::Horizontal, this);
    m_mainSplitter->setObjectName(QStringLiteral("mainSplitter"));
    rootLayout->addWidget(m_mainSplitter);

    auto *leftWidget = new QWidget;
    leftWidget->setObjectName(QStringLiteral("resultsPane"));
    leftWidget->setMinimumWidth(150);
    auto *left = new QVBoxLayout(leftWidget);
    left->setContentsMargins(0, 0, 0, 0);

    auto *headerLayout = new QHBoxLayout;
    m_queryLabel = new QLabel(QStringLiteral("Results for: ") + query, leftWidget);
    m_queryLabel->setTextFormat(Qt::PlainText);
    headerLayout->addWidget(m_queryLabel);
    m_autoBadge = new QLabel(i18n("Auto results"), leftWidget);
    m_autoBadge->setObjectName(QStringLiteral("autoResultsBadge"));
    m_autoBadge->setVisible(false);
    headerLayout->addWidget(m_autoBadge);
    m_pinAutoTabButton = new QPushButton(QIcon::fromTheme(QStringLiteral("pin")), i18n("Pin"), leftWidget);
    m_pinAutoTabButton->setObjectName(QStringLiteral("pinAutoTabButton"));
    m_pinAutoTabButton->setFlat(true);
    m_pinAutoTabButton->setVisible(false);
    m_pinAutoTabButton->setToolTip(i18n("Pin this automatic results tab so subsequent automatic lookups open a new tab"));
    connect(m_pinAutoTabButton, &QPushButton::clicked, this, [this] {
        markUserInteracted(QStringLiteral("pin"));
    });
    headerLayout->addWidget(m_pinAutoTabButton);
    headerLayout->addStretch();
    auto *detachButton = new QPushButton(QIcon::fromTheme(QStringLiteral("window-new")), i18n("Pop out"), leftWidget);
    detachButton->setObjectName(QStringLiteral("popOutSearch"));
    detachButton->setFlat(true);
    detachButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    detachButton->setAccessibleName(i18n("Pop out to new window"));
    detachButton->setToolTip(i18n("Pop out search results to a new window"));
    m_popOutButton = detachButton;
    connect(detachButton, &QPushButton::clicked, this, [this] {
        markUserInteracted(QStringLiteral("pop_out"));
        emit popOutRequested();
    });
    headerLayout->addWidget(detachButton);
    left->addLayout(headerLayout);

    m_resultsTree = new QTreeWidget(leftWidget);
    m_resultsTree->setObjectName(QStringLiteral("resultsTree"));
    m_resultsTree->setHeaderHidden(true);
    m_resultsTree->installEventFilter(this);
    m_resultsTree->viewport()->installEventFilter(this);
    for (const auto &key : {QKeySequence(Qt::SHIFT | Qt::Key_F10), QKeySequence(Qt::Key_Menu)}) {
        auto *shortcut = new QShortcut(key, m_resultsTree);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, this, [this] {
            auto *item = m_resultsTree->currentItem();
            if (item)
                showResultMenu(item, m_resultsTree->viewport()->mapToGlobal(m_resultsTree->visualItemRect(item).center()));
        });
    }
    auto *filterHeader = new QHBoxLayout;
    m_filterStatus = new QLabel(i18n("Show loaded results"), this);
    m_filterStatus->setObjectName(QStringLiteral("displayFilterStatus"));
    m_filterStatus->setTextFormat(Qt::PlainText);
    filterHeader->addWidget(m_filterStatus);
    auto *showAll = new QPushButton(QStringLiteral("×"), this);
    showAll->setObjectName(QStringLiteral("resetDisplayFilters"));
    showAll->setToolTip(i18n("Clear active display filters and show all loaded results"));
    showAll->setAccessibleName(i18n("Clear active display filters"));
    showAll->setAccessibleDescription(i18n("Show all already loaded provider results. No new search is performed."));
    showAll->setFlat(true);
    showAll->setCursor(Qt::PointingHandCursor);
    showAll->setStyleSheet(QStringLiteral(
        "QPushButton { border-radius: 9px; font-weight: bold; font-size: 13px; min-width: 20px; max-width: 20px; min-height: 20px; max-height: 20px; padding: 0px; border: 1px solid palette(mid); }"
        "QPushButton:hover { background: palette(midlight); }"
    ));
    filterHeader->addWidget(showAll);
    filterHeader->addStretch();
    left->addLayout(filterHeader);
    auto *chips = new QWidget(this);
    m_filterLayout = new FlowLayout(chips, 0, 4, 4);
    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("displayFilterChips"));
    scroll->setAccessibleName(i18n("Filter already loaded results"));
    scroll->setWidgetResizable(true); scroll->setWidget(chips);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setMaximumHeight(fontMetrics().height() * 3 + 32);
    left->addWidget(scroll);
    connect(showAll, &QPushButton::clicked, this, [this] {
        m_selectedFacets.clear();
        for (auto *button : m_filterButtons) { const QSignalBlocker blocker(button); button->setChecked(false); }
        applyDisplayFilters();
        markUserInteracted(QStringLiteral("filter"));
    });
    auto *sourceControls = new QHBoxLayout;
    m_sourceButton = new QToolButton(this);
    m_sourceButton->setObjectName(QStringLiteral("sourceSelection"));
    m_sourceButton->setText(QStringLiteral("Sources for this search…"));
    m_sourceButton->setPopupMode(QToolButton::InstantPopup);
    m_sourceButton->setFocusPolicy(Qt::StrongFocus);
    m_sourceButton->setToolTip(QStringLiteral("Choose sources, then explicitly search them. This does not filter loaded results."));
    sourceControls->addWidget(m_sourceButton);
    m_applySources = new QPushButton(QStringLiteral("Search selected sources"), this);
    m_applySources->setObjectName(QStringLiteral("applySourceSelection"));
    m_applySources->setToolTip(QStringLiteral("Fetch newly selected sources. Already loaded results are retained."));
    sourceControls->addWidget(m_applySources);
    m_expandScopeButton = new QPushButton(this);
    m_expandScopeButton->setObjectName(QStringLiteral("expandScopeSources"));
    m_expandScopeButton->setToolTip(i18n("Deliberately query additional approved sources matching the selected tags. Already loaded results are retained."));
    m_expandScopeButton->setVisible(false);
    sourceControls->addWidget(m_expandScopeButton);
    m_expandScopeMenuButton = new QToolButton(this);
    m_expandScopeMenuButton->setObjectName(QStringLiteral("expandScopeMenuButton"));
    m_expandScopeMenuButton->setText(i18n("Expand to…"));
    m_expandScopeMenuButton->setPopupMode(QToolButton::InstantPopup);
    m_expandScopeMenuButton->setFocusPolicy(Qt::StrongFocus);
    m_expandScopeMenuButton->setToolTip(i18n("Expand this search to additional sources without discarding loaded results."));
    m_expandScopeMenuButton->setVisible(false);
    sourceControls->addWidget(m_expandScopeMenuButton);
    m_sourceButton->setVisible(false); m_applySources->setVisible(false);
    connect(m_applySources, &QPushButton::clicked, this, [this] {
        markUserInteracted(QStringLiteral("scope"));
        emit searchSelectedSourcesRequested(m_sourceDraft);
    });
    connect(m_expandScopeButton, &QPushButton::clicked, this, [this] {
        if (m_pendingExpansionSources.isEmpty())
            return;
        markUserInteracted(QStringLiteral("expand"));
        QSet<QString> expanded = m_appliedSources;
        for (auto it = m_states.cbegin(); it != m_states.cend(); ++it)
            expanded.insert(it.key());
        expanded.unite(m_pendingExpansionSources);
        emit searchSelectedSourcesRequested(expanded);
    });
    left->addLayout(sourceControls);
    left->addWidget(m_resultsTree);

    m_detailStack = new QStackedWidget;
    m_detailStack->setObjectName(QStringLiteral("detailStack"));
    m_detailStack->setMinimumWidth(200);

    m_emptyStateWidget = createEmptyStateWidget(m_detailStack);
    m_detailStack->addWidget(m_emptyStateWidget);

    m_detailContainer = new QWidget(m_detailStack);
    m_detailContainer->setObjectName(QStringLiteral("detailContainer"));
    auto *right = new QVBoxLayout(m_detailContainer);
    right->setContentsMargins(0, 0, 0, 0);

    m_summaryStack = new QStackedWidget(m_detailContainer);
    m_summaryStack->setObjectName(QStringLiteral("detailSummaryStack"));
    m_summaryStack->setMinimumHeight(60);

    m_detailsView = new QTextBrowser(m_summaryStack);
    m_detailsView->setObjectName(QStringLiteral("detailsView"));
    m_detailsView->setMinimumHeight(60);
    m_summaryStack->addWidget(m_detailsView);

    m_mangaBakaExperimentalView = new MangaBakaExperimentalWidget(m_summaryStack);
    m_summaryStack->addWidget(m_mangaBakaExperimentalView);

    m_structuredPresentationView = new ProviderPresentationWidget(m_summaryStack);
    m_structuredPresentationView->setObjectName(QStringLiteral("structuredPresentationHost"));
    connect(m_structuredPresentationView, &ProviderPresentationWidget::linkActivated, this, [this](const QUrl &url) {
        const auto safe = Metadata::safeWebUrl(url.toString(QUrl::FullyEncoded));
        if (!safe.isEmpty())
            QDesktopServices::openUrl(safe);
    });
    m_summaryStack->addWidget(m_structuredPresentationView);
    m_summaryStack->setCurrentWidget(m_detailsView);

    right->addWidget(m_summaryStack, 1);

    m_sourceLink = new SourceLink(m_detailContainer);
    right->addWidget(m_sourceLink);

    m_presentationSwitchButton = new QPushButton(m_detailContainer);
    m_presentationSwitchButton->setObjectName(QStringLiteral("presentationSwitchButton"));
    m_presentationSwitchButton->hide();
    connect(m_presentationSwitchButton, &QPushButton::clicked, this, [this] {
        if (!m_selected || !m_selected->data(0, Qt::UserRole).canConvert<SearchResult>())
            return;
        markUserInteracted(QStringLiteral("presentation_switch"));
        const auto result = m_selected->data(0, Qt::UserRole).value<SearchResult>();
        const QString providerId = m_selected->data(0, ProviderRole).toString();
        const auto *spec = PresentationRegistry::findForResult(providerId, result);
        if (!spec)
            return;
        const QString key = providerId + QLatin1Char('\0') + result.id;
        std::optional<bool> currentOverride;
        if (m_sessionPresentationOverrides.contains(key))
            currentOverride = m_sessionPresentationOverrides.value(key);
        const bool currentlyQml = PresentationPolicy::effectiveUseQml(providerId, spec->tier, currentOverride);
        m_sessionPresentationOverrides.insert(key, !currentlyQml);
        renderResult(m_selected);
    });
    right->addWidget(m_presentationSwitchButton);

    m_rawDataButton = new QPushButton(i18n("Raw Data…"), m_detailContainer);
    m_rawDataButton->setObjectName(QStringLiteral("rawDataButton"));
    m_rawDataButton->hide();
    connect(m_rawDataButton, &QPushButton::clicked, this, [this] {
        if (!m_selected || !m_selected->data(0, Qt::UserRole).canConvert<SearchResult>())
            return;
        markUserInteracted(QStringLiteral("raw_data"));
        const auto result = m_selected->data(0, Qt::UserRole).value<SearchResult>();
        const auto metadata = m_selected->data(0, MetadataRole).value<ResultMetadata>();
        const auto sources = Content::extractRawSources(result, metadata);
        if (sources.size() == 1) {
            Content::showRawSourceDialog(sources.first(), this, result.title);
        } else if (sources.size() > 1) {
            auto *menu = new QMenu(m_rawDataButton);
            for (const auto &source : sources) {
                auto *action = menu->addAction(source.label);
                connect(action, &QAction::triggered, this, [this, source, title = result.title] {
                    Content::showRawSourceDialog(source, this, title);
                });
            }
            connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
            menu->popup(m_rawDataButton->mapToGlobal(QPoint(0, m_rawDataButton->height())));
        }
    });
    right->addWidget(m_rawDataButton);

    m_detailsButton = new QPushButton(QStringLiteral("Load full details"), m_detailContainer);
    m_detailsButton->setObjectName(QStringLiteral("loadDetails"));
    m_detailsButton->hide();
    connect(m_detailsButton, &QPushButton::clicked, this, [this] {
        markUserInteracted(QStringLiteral("details"));
        loadDetails();
    });
    right->addWidget(m_detailsButton);

    m_openDetailsWindowButton = new QPushButton(QIcon::fromTheme(QStringLiteral("window-new")), QStringLiteral("Open Details in New Window"), m_detailContainer);
    m_openDetailsWindowButton->setObjectName(QStringLiteral("openDetailsInNewWindowButton"));
    m_openDetailsWindowButton->hide();
    connect(m_openDetailsWindowButton, &QPushButton::clicked, this, [this] {
        if (m_selected) {
            markUserInteracted(QStringLiteral("open_details"));
            openResultDetailsInNewWindow(m_selected);
        }
    });
    right->addWidget(m_openDetailsWindowButton);

    m_detailStack->addWidget(m_detailContainer);

    m_mainSplitter->insertWidget(0, m_detailStack);
    m_mainSplitter->insertWidget(0, leftWidget);

    m_mainSplitter->setChildrenCollapsible(false);
    m_mainSplitter->setCollapsible(0, false);
    m_mainSplitter->setCollapsible(1, false);

    m_mainSplitter->setStretchFactor(0, 1);
    m_mainSplitter->setStretchFactor(1, 2);

    m_detailStack->setCurrentWidget(m_emptyStateWidget);

    connect(m_resultsTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int column) {
        if (!m_suppressInteractionTracking && item && item->data(0, Qt::UserRole).isValid())
            markUserInteracted(QStringLiteral("click"));
        onResultClicked(item, column);
    });
    connect(m_resultsTree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item, int column) {
        if (!m_suppressInteractionTracking && item && item->data(0, Qt::UserRole).isValid())
            markUserInteracted(QStringLiteral("activate"));
        onResultClicked(item, column);
    });
    connect(m_resultsTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item) {
        if (!m_suppressInteractionTracking && item && item->data(0, Qt::UserRole).isValid())
            markUserInteracted(QStringLiteral("select"));
        onResultClicked(item, 0);
    });
    if (auto *vbar = m_resultsTree->verticalScrollBar()) {
        connect(vbar, &QAbstractSlider::sliderMoved, this, [this] {
            if (!m_suppressInteractionTracking)
                markUserInteracted(QStringLiteral("scroll"));
        });
        connect(vbar, &QAbstractSlider::actionTriggered, this, [this] {
            if (!m_suppressInteractionTracking)
                markUserInteracted(QStringLiteral("scroll"));
        });
    }
    if (auto *dbar = m_detailsView->verticalScrollBar()) {
        dbar->installEventFilter(this);
        connect(dbar, &QAbstractSlider::sliderMoved, this, [this] {
            if (!m_suppressInteractionTracking)
                markUserInteracted(QStringLiteral("scroll_details"));
        });
        connect(dbar, &QAbstractSlider::actionTriggered, this, [this] {
            if (!m_suppressInteractionTracking)
                markUserInteracted(QStringLiteral("scroll_details"));
        });
    }
    m_detailsView->viewport()->installEventFilter(this);
    m_detailsView->setOpenExternalLinks(false);
    m_detailsView->setOpenLinks(false);
    m_detailsView->document()->setResourceProvider([](const QUrl &) { return QVariant(QByteArray()); });
    connect(m_detailsView, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        markUserInteracted(QStringLiteral("detail_link"));
        if (url.scheme() == QLatin1String("klookup") && url.host() == QLatin1String("more-titles") && m_selected) {
            const auto res = m_selected->data(0, Qt::UserRole).value<SearchResult>();
            const QString providerId = m_selected->data(0, ProviderRole).toString();
            const auto titles = Languages::fromData(res.additionalData.value(QStringLiteral("localizedTitles")), providerId);
            if (!titles.isEmpty())
                Languages::showAllTitles(titles, this);
            return;
        }
        const auto safe = Metadata::safeWebUrl(url.toString(QUrl::FullyEncoded));
        if (!safe.isEmpty())
            QDesktopServices::openUrl(safe);
    });

    if (auto *handle = m_mainSplitter->handle(1)) {
        handle->setObjectName(QStringLiteral("mainSplitterHandle"));
        handle->setFocusPolicy(Qt::StrongFocus);
        handle->setAccessibleName(QStringLiteral("Search results and details splitter"));
        handle->setAccessibleDescription(QStringLiteral("Use left and right arrow keys to resize the results list and detail panes. Double-click or press Enter to reset."));
        handle->installEventFilter(this);
    }
    connect(m_mainSplitter, &QSplitter::splitterMoved, this, [this] {
        saveLayout(m_mainSplitter);
    });

    restoreLayout();
}

SearchTab::~SearchTab()
{
    for (const auto &state : std::as_const(m_states)) {
        if (state.provider) {
            state.provider->disconnect(this);
            if (auto *continuation = qobject_cast<SearchProviderContinuation *>(state.provider)) {
                continuation->cancelRequests();
            }
            // Delete while the tab's state still exists; legacy providers own
            // their network managers/replies and Qt disconnects their callbacks.
            delete state.provider;
        }
    }
}

void SearchTab::setAutomaticResultsMode(bool automatic)
{
    m_automaticMode = automatic;
    if (!automatic)
        m_promoted = false;
    if (m_autoBadge)
        m_autoBadge->setVisible(m_automaticMode && !m_promoted);
    if (m_pinAutoTabButton)
        m_pinAutoTabButton->setVisible(m_automaticMode && !m_promoted);
}

void SearchTab::markUserInteracted(const QString &reason)
{
    if (!m_automaticMode || m_promoted || m_suppressInteractionTracking)
        return;
    m_promoted = true;
    setProperty("automaticClipboardQuery", false);
    if (m_autoBadge)
        m_autoBadge->setVisible(false);
    if (m_pinAutoTabButton)
        m_pinAutoTabButton->setVisible(false);
    emit promotedFromAutomatic(m_query, reason);
}

void SearchTab::resetForAutomaticQuery(const QString &query)
{
    m_suppressInteractionTracking = true;
    ++m_queryGeneration;
    ++m_nextRequest;
    m_nextProviderOrder = 0;
    m_detailRequest = 0;
    m_detailProvider.clear();
    m_detailId.clear();
    m_selected = nullptr;
    m_query = query;
    m_automaticMode = true;
    m_promoted = false;
    setProperty("automaticClipboardQuery", true);
    if (m_queryLabel)
        m_queryLabel->setText(QStringLiteral("Results for: ") + query);
    if (m_autoBadge)
        m_autoBadge->setVisible(true);
    if (m_pinAutoTabButton)
        m_pinAutoTabButton->setVisible(true);

    for (auto it = m_states.begin(); it != m_states.end(); ++it) {
        auto &state = it.value();
        if (state.provider) {
            state.provider->disconnect(this);
            if (auto *continuation = qobject_cast<SearchProviderContinuation *>(state.provider))
                continuation->cancelRequests();
            state.provider->deleteLater();
        }
    }
    m_states.clear();

    m_resultsTree->clear();
    m_detailsView->clear();
    m_rawDataButton->hide();
    if (m_sourceLink)
        m_sourceLink->setResult(SearchResult{});
    if (m_detailsButton)
        m_detailsButton->hide();
    if (m_openDetailsWindowButton)
        m_openDetailsWindowButton->hide();
    if (m_detailStack && m_emptyStateWidget)
        m_detailStack->setCurrentWidget(m_emptyStateWidget);

    m_hasTemporarySelection = false;
    m_appliedSources.clear();
    m_pendingExpansionSources.clear();
    m_selectedFacets.clear();
    updateDisplayFilters();
    m_suppressInteractionTracking = false;
}

void SearchTab::startProvider(SearchProvider *provider, ProviderAuthSession *authentication)
{
    if (!provider || !provider->isEnabled() || m_states.contains(provider->id())) {
        return;
    }
    provider->setParent(this);
    ProviderState state;
    state.provider = provider;
    state.authentication = authentication;
    if (authentication) {
        connect(provider, &SearchProvider::authenticationRejected, authentication, &ProviderAuthSession::invalidateAccessToken);
        connect(authentication, &ProviderAuthSession::credentialsChanged, provider,
                [provider](const QString &token) { provider->setCredentials({}, token); });
        if (authentication->hasUsableToken())
            provider->setCredentials({}, authentication->accessToken());
    }
    m_suppressInteractionTracking = true;
    state.group = new QTreeWidgetItem(m_resultsTree);
    state.group->setText(0, provider->name());
    state.group->setData(0, Qt::UserRole + 20, QVariant::fromValue(provider->classification()));
    state.group->setToolTip(0, provider->classification().description().toHtmlEscaped());
    state.group->setFlags(state.group->flags() & ~Qt::ItemIsSelectable);
    state.group->setExpanded(true);
    state.orderIndex = m_nextProviderOrder++;
    const QString id = provider->id();
    const quint64 generation = m_queryGeneration;
    m_states.insert(id, state);
    updateDisplayFilters();
    rebuildExpandScopeMenu();
    m_suppressInteractionTracking = false;
    connect(provider, &SearchProvider::pageCompleted, this, [this, id, generation](quint64 requestId, const SearchPage &page) {
        if (generation != m_queryGeneration || !m_states.contains(id))
            return;
        auto &state = m_states[id];
        if (!state.pending || state.pending != requestId)
            return;
        m_suppressInteractionTracking = true;
        state.pending = 0;
        state.started = true;
        state.hasFailure = false;
        state.retryAt = {};
        // A repeated token cannot advance and must not create an endless loop.
        state.nextToken = state.seenTokens.contains(page.nextToken) ? QString() : page.nextToken;
        if (!state.nextToken.isEmpty())
            state.seenTokens.insert(state.nextToken);
        appendResults(state.group, page.results, &state);
        for (const auto &result : page.results) {
            if (auto *item = state.items.value(result.id);
                item && !item->data(0, DetailLoadedRole).toBool() && page.content.contains(result.id))
                item->setData(0, ContentRole, QVariant::fromValue(page.content.value(result.id)));
        }
        pageStatus(state,
                   state.nextToken.isEmpty() ? (state.items.isEmpty() ? i18n("No results") : i18n("No more results"))
                                             : i18n("… Load more results …"),
                   state.nextToken.isEmpty() ? StatusKind::Neutral : StatusKind::Pagination);
        m_suppressInteractionTracking = false;
    });
    connect(provider, &SearchProvider::searchCompleted, this, [this, id, generation](const QString &, const QList<SearchResult> &results) {
        if (generation != m_queryGeneration || !m_states.contains(id))
            return;
        auto &state = m_states[id];
        if (qobject_cast<SearchProviderContinuation *>(state.provider) || !state.pending)
            return;
        m_suppressInteractionTracking = true;
        state.pending = 0;
        state.started = true;
        state.hasFailure = false;
        sortProviderGroups();
        if (state.status) {
            delete state.status;
            state.status = nullptr;
        }
        appendResults(state.group, results, &state);
        if (results.isEmpty())
            pageStatus(state, i18n("No results"), StatusKind::Neutral);
        m_suppressInteractionTracking = false;
    });
    connect(provider, &SearchProvider::searchFailed, this, [this, id, generation](const QString &, const QString &error) {
        if (generation != m_queryGeneration || !m_states.contains(id))
            return;
        auto &state = m_states[id];
        if (qobject_cast<SearchProviderContinuation *>(state.provider) || !state.pending)
            return;
        state.pending = 0;
        state.hasFailure = true;
        QString target;
        const StatusKind kind = classifyError(state.provider, error, 0, false, &target);
        pageStatus(state, i18n("Error: %1", error), kind, target);
    });
    connect(provider, &SearchProvider::requestFailed, this, [this, id, generation](quint64 requestId, const QString &error, int retryMs) {
        if (generation != m_queryGeneration || !m_states.contains(id))
            return;
        auto &state = m_states[id];
        if (requestId == state.pending && state.pending) {
            state.pending = 0;
            state.hasFailure = true;
            state.retryAt = retryMs > 0 ? QDateTime::currentDateTimeUtc().addMSecs(qBound(0, retryMs, 86400000)) : QDateTime();
            QString target;
            const StatusKind kind = classifyError(state.provider, error, retryMs, false, &target);
            pageStatus(state, i18n("Error: %1", error), kind, target);
        } else if (requestId == m_detailRequest && m_detailRequest && id == m_detailProvider) {
            m_detailRequest = 0;
            state.detailRetryAt = QDateTime::currentDateTimeUtc().addMSecs(qBound(0, retryMs, 86400000));
            if (m_selected && m_selected->data(0, ProviderRole).toString() == id &&
                m_selected->data(0, Qt::UserRole).value<SearchResult>().id == m_detailId) {
                renderResult(m_selected);
                m_detailsView->append(QStringLiteral("<p>%1</p>").arg((QStringLiteral("Details error: ") + error).toHtmlEscaped()));
            }
            updateDetailsControl();
            if (m_selected && (m_selected->data(0, ProviderRole).toString() != id ||
                               m_selected->data(0, Qt::UserRole).value<SearchResult>().id != m_detailId))
                loadInitialDetails();
        }
    });
    connect(provider, &SearchProvider::detailsCompleted, this, [this, id, generation](quint64 requestId, const SearchDetails &details) {
        if (generation != m_queryGeneration || !m_states.contains(id))
            return;
        if (!m_detailRequest || m_detailRequest != requestId || id != m_detailProvider)
            return;
        m_detailRequest = 0;
        auto &state = m_states[id];
        auto *item = state.items.value(m_detailId);
        if (item && details.result.id == m_detailId) {
            item->setData(0, Qt::UserRole, QVariant::fromValue(details.result));
            item->setData(0, MetadataRole, QVariant::fromValue(details.metadata));
            item->setData(0, ContentRole, QVariant::fromValue(details.content));
            item->setData(0, DetailLoadedRole, true);
            const QString previousToken = item->data(0, DetailTokenRole).toString();
            item->setData(0, DetailTokenRole, details.nextToken == previousToken ? QString() : details.nextToken);
            item->setText(0, formatListTitle(id, details.result));
            if (item == m_selected)
                renderResult(item);
        }
        updateDetailsControl();
        if (item != m_selected)
            loadInitialDetails();
    });
    loadMore(id);
}

void SearchTab::loadMore(const QString &providerId)
{
    auto it = m_states.find(providerId);
    if (it == m_states.end())
        return;
    auto &state = it.value();
    if (!state.provider || state.pending || (state.started && state.nextToken.isEmpty()))
        return;
    if (!sourceEligible(state.provider)) {
        state.hasFailure = true;
        QString target;
        const StatusKind kind = classifyError(state.provider, i18n("Source is disabled or restricted in Settings"), -1, false, &target);
        pageStatus(state, i18n("Error: Source is disabled or restricted in Settings"), kind, target);
        return;
    }
    if (state.retryAt.isValid() && state.retryAt > QDateTime::currentDateTimeUtc())
        return;
    state.retryAt = {};
    state.hasFailure = false;
    state.pending = ++m_nextRequest;
    pageStatus(state, i18n("Loading…"), StatusKind::Loading);
    const quint64 requestId = state.pending;
    auto start = [this, providerId, requestId](bool ready, const QString &error) {
        auto &current = m_states[providerId];
        if (!current.provider || current.pending != requestId)
            return;
        if (!ready) {
            current.pending = 0;
            current.hasFailure = true;
            QString target;
            const StatusKind kind = classifyError(current.provider, error, -1, true, &target);
            pageStatus(current, i18n("Authentication: %1", error), kind, target);
            return;
        }
        if (auto *continuation = qobject_cast<SearchProviderContinuation *>(current.provider))
            continuation->requestPage(m_query, current.nextToken, requestId);
        else
            current.provider->search(m_query);
    };
    if (state.authentication)
        state.authentication->ensureReady(this, start);
    else
        start(true, {});
}

SearchTab::StatusKind SearchTab::classifyError(const SearchProvider *provider, const QString &error, int retryMs, bool authFailure, QString *settingsTarget) const
{
    if (settingsTarget)
        settingsTarget->clear();
    const QString lower = error.toLower();
    if (provider && !sourceEligible(const_cast<SearchProvider *>(provider))) {
        if (settingsTarget)
            *settingsTarget = lower.contains(QLatin1String("region")) || lower.contains(QLatin1String("policy")) || lower.contains(QLatin1String("eligible"))
                                  ? QStringLiteral("eligibility")
                                  : QString();
        return StatusKind::SettingsError;
    }
    if (authFailure || lower.contains(QLatin1String("authentication")) || lower.contains(QLatin1String("api key")) ||
        lower.contains(QLatin1String("credential")) || lower.contains(QLatin1String("unauthorized")) ||
        lower.contains(QLatin1String("disabled in settings")) || lower.contains(QLatin1String("not configured")) ||
        lower.contains(QLatin1String("401")) || lower.contains(QLatin1String("403"))) {
        if (settingsTarget)
            *settingsTarget = QStringLiteral("providers");
        return StatusKind::SettingsError;
    }
    if (lower.contains(QLatin1String("region")) || lower.contains(QLatin1String("policy")) || lower.contains(QLatin1String("approval"))) {
        if (settingsTarget)
            *settingsTarget = QStringLiteral("eligibility");
        return StatusKind::SettingsError;
    }
    if (retryMs < 0 || lower.contains(QLatin1String("400")) || lower.contains(QLatin1String("404")) ||
        lower.contains(QLatin1String("invalid response")) || lower.contains(QLatin1String("unsupported"))) {
        return StatusKind::TerminalError;
    }
    return StatusKind::RetryableError;
}

void SearchTab::sortProviderGroups()
{
    if (!m_resultsTree)
        return;
    QMap<QTreeWidgetItem *, QPair<bool, int>> ordering;
    for (auto it = m_states.cbegin(); it != m_states.cend(); ++it) {
        if (it->group)
            ordering.insert(it->group, qMakePair(it->hasFailure, it->orderIndex));
    }
    if (ordering.isEmpty())
        return;

    const int count = m_resultsTree->topLevelItemCount();
    struct Entry {
        QTreeWidgetItem *item;
        bool failed;
        int order;
        bool expanded;
    };
    QList<Entry> entries;
    entries.reserve(count);
    for (int i = 0; i < count; ++i) {
        auto *item = m_resultsTree->topLevelItem(i);
        const auto info = ordering.value(item, qMakePair(false, 100000 + i));
        entries.append({item, info.first, info.second, item->isExpanded()});
    }
    bool alreadySorted = true;
    for (int i = 1; i < entries.size(); ++i) {
        if (entries[i - 1].failed > entries[i].failed ||
            (entries[i - 1].failed == entries[i].failed && entries[i - 1].order > entries[i].order)) {
            alreadySorted = false;
            break;
        }
    }
    if (alreadySorted)
        return;

    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        if (a.failed != b.failed)
            return !a.failed;
        return a.order < b.order;
    });
    const QTreeWidgetItem *currentItem = m_resultsTree->currentItem();
    for (int i = 0; i < entries.size(); ++i) {
        auto *item = entries[i].item;
        const int currentIndex = m_resultsTree->indexOfTopLevelItem(item);
        if (currentIndex != i) {
            m_resultsTree->takeTopLevelItem(currentIndex);
            m_resultsTree->insertTopLevelItem(i, item);
            item->setExpanded(entries[i].expanded);
        }
    }
    if (currentItem)
        m_resultsTree->setCurrentItem(const_cast<QTreeWidgetItem *>(currentItem));
}

void SearchTab::pageStatus(ProviderState &state, const QString &text, StatusKind kind, const QString &settingsTarget)
{
    sortProviderGroups();
    if (state.status) {
        if (auto *oldWidget = m_resultsTree->itemWidget(state.status, 0)) {
            for (auto *child : oldWidget->findChildren<QWidget *>())
                child->setObjectName({});
            oldWidget->setObjectName({});
            m_resultsTree->removeItemWidget(state.status, 0);
            oldWidget->hide();
            oldWidget->deleteLater();
        }
        delete state.status;
        state.status = nullptr;
    }
    state.status = new QTreeWidgetItem(state.group);
    state.status->setFlags(state.status->flags() & ~Qt::ItemIsSelectable);
    state.status->setText(0, text);

    const QString id = state.provider ? state.provider->id() : QString();
    const QString providerName = state.provider ? state.provider->name() : id;
    const KColorScheme scheme(QPalette::Active, KColorScheme::View);

    if (kind == StatusKind::Pagination) {
        auto *button = new QPushButton(text, m_resultsTree);
        button->setObjectName(QStringLiteral("loadMore_") + id);
        button->setAutoFillBackground(true);
        button->setFlat(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::StrongFocus);
        button->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        button->setAccessibleName(i18n("Load more results for %1", providerName));
        QPalette pal = button->palette();
        pal.setColor(QPalette::ButtonText, scheme.foreground(KColorScheme::LinkText).color());
        button->setPalette(pal);
        button->setStyleSheet(QStringLiteral("QPushButton { border: none; padding: 2px 4px; text-align: left; } "
                                             "QPushButton:hover { text-decoration: underline; }"));
        connect(button, &QPushButton::clicked, this, [this, id] { loadMore(id); });
        m_resultsTree->setItemWidget(state.status, 0, button);
        return;
    }

    if (kind == StatusKind::RetryableError || kind == StatusKind::SettingsError || kind == StatusKind::TerminalError) {
        auto *row = new QWidget(m_resultsTree);
        row->setObjectName(QStringLiteral("errorRow_") + id);
        row->setAutoFillBackground(true);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(2, 2, 2, 2);
        rowLayout->setSpacing(6);

        const qint64 delayMs = state.retryAt.isValid() ? QDateTime::currentDateTimeUtc().msecsTo(state.retryAt) : 0;
        const QString displayText = (kind == StatusKind::RetryableError && delayMs > 0)
                                        ? i18n("%1 (retry available in %2 s)", text, qMax<qint64>(1, (delayMs + 999) / 1000))
                                        : text;

        auto *errorLabel = new QLabel(displayText, row);
        errorLabel->setObjectName(QStringLiteral("errorLabel_") + id);
        errorLabel->setTextFormat(Qt::PlainText);
        errorLabel->setWordWrap(true);
        QPalette errPal = errorLabel->palette();
        errPal.setColor(QPalette::WindowText, scheme.foreground(KColorScheme::NegativeText).color());
        errorLabel->setPalette(errPal);
        rowLayout->addWidget(errorLabel, 1);

        if (kind == StatusKind::RetryableError) {
            auto *retryBtn = new QPushButton(i18n("Retry"), row);
            retryBtn->setObjectName(QStringLiteral("loadMore_") + id);
            retryBtn->setFlat(true);
            retryBtn->setCursor(Qt::PointingHandCursor);
            retryBtn->setFocusPolicy(Qt::StrongFocus);
            retryBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            retryBtn->setAccessibleName(i18n("Retry search for %1", providerName));
            QPalette linkPal = retryBtn->palette();
            linkPal.setColor(QPalette::ButtonText, scheme.foreground(KColorScheme::LinkText).color());
            retryBtn->setPalette(linkPal);
            retryBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; padding: 2px 4px; } "
                                                   "QPushButton:hover { text-decoration: underline; }"));
            connect(retryBtn, &QPushButton::clicked, this, [this, id] {
                if (auto it = m_states.find(id); it != m_states.end())
                    it->retryAt = {};
                loadMore(id);
            });
            if (delayMs > 0) {
                retryBtn->setEnabled(false);
                retryBtn->setToolTip(i18n("Please wait %1 s before retrying", qMax<qint64>(1, (delayMs + 999) / 1000)));
                QTimer::singleShot(int(delayMs) + 50, retryBtn, [this, id, retryBtn, errorLabel, text] {
                    if (auto it = m_states.find(id); it != m_states.end())
                        it->retryAt = {};
                    errorLabel->setText(text);
                    retryBtn->setToolTip({});
                    retryBtn->setEnabled(true);
                });
            }
            rowLayout->addWidget(retryBtn);
        } else if (kind == StatusKind::SettingsError) {
            auto *settingsBtn = new QPushButton(i18n("Go to Settings"), row);
            settingsBtn->setObjectName(QStringLiteral("settingsAction_") + id);
            settingsBtn->setFlat(true);
            settingsBtn->setCursor(Qt::PointingHandCursor);
            settingsBtn->setFocusPolicy(Qt::StrongFocus);
            settingsBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            settingsBtn->setAccessibleName(i18n("Open Settings for %1", providerName));
            QPalette linkPal = settingsBtn->palette();
            linkPal.setColor(QPalette::ButtonText, scheme.foreground(KColorScheme::LinkText).color());
            settingsBtn->setPalette(linkPal);
            settingsBtn->setStyleSheet(QStringLiteral("QPushButton { border: none; padding: 2px 4px; } "
                                                      "QPushButton:hover { text-decoration: underline; }"));
            connect(settingsBtn, &QPushButton::clicked, this, [this, id, settingsTarget] {
                emit settingsRequested(id, settingsTarget);
            });
            rowLayout->addWidget(settingsBtn);
        }

        m_resultsTree->setItemWidget(state.status, 0, row);
    }
}

QTreeWidgetItem *SearchTab::groupForName(const QString &name)
{
    const auto items = m_resultsTree->findItems(name, Qt::MatchExactly, 0);
    if (!items.isEmpty())
        return items.first();
    auto *group = new QTreeWidgetItem(m_resultsTree);
    group->setText(0, name);
    group->setFlags(group->flags() & ~Qt::ItemIsSelectable);
    group->setExpanded(true);
    return group;
}

void SearchTab::appendResults(QTreeWidgetItem *group, const QList<SearchResult> &results, ProviderState *state, const QString &providerIdOverride)
{
    if (results.isEmpty() && (!state || state->items.isEmpty())) {
        // Attached providers use their status row for empty state.
        if (state)
            return;
        auto *item = new QTreeWidgetItem(group);
        item->setText(0, QStringLiteral("No results"));
        item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
        return;
    }

    QMap<QString, QTreeWidgetItem *> itemById;
    if (state) {
        itemById = state->items;
    } else {
        std::function<void(QTreeWidgetItem *)> collect = [&](QTreeWidgetItem *it) {
            if (it->data(0, Qt::UserRole).canConvert<SearchResult>()) {
                const auto res = it->data(0, Qt::UserRole).value<SearchResult>();
                if (!res.id.isEmpty()) {
                    itemById.insert(res.id, it);
                }
            }
            for (int i = 0; i < it->childCount(); ++i) {
                collect(it->child(i));
            }
        };
        for (int i = 0; i < group->childCount(); ++i) {
            collect(group->child(i));
        }
    }

    QMultiHash<QString, QTreeWidgetItem *> pendingChildren;

    std::function<void(QTreeWidgetItem *, const SearchResult &)> addResultItem =
        [&](QTreeWidgetItem *parentItem, const SearchResult &result) {
            QString identity = result.id;
            if (state && identity.isEmpty()) {
                if (qobject_cast<SearchProviderContinuation *>(state->provider))
                    return;
                // Legacy plugins are permitted to omit IDs; preserve their rows.
                identity = QStringLiteral("legacy:%1").arg(state->items.size());
            }
            if (!identity.isEmpty() && itemById.contains(identity))
                return;

            const QString effectiveProviderId = state && state->provider ? state->provider->id() : providerIdOverride;
            auto *item = new QTreeWidgetItem;
            item->setText(0, formatListTitle(effectiveProviderId, result));
            item->setData(0, Qt::UserRole, QVariant::fromValue(result));
            if (!identity.isEmpty()) {
                itemById.insert(identity, item);
                if (state) {
                    state->items.insert(identity, item);
                }
            }
            if (state) {
                item->setData(0, ProviderRole, state->provider->id());
            }

            if (parentItem) {
                parentItem->addChild(item);
                parentItem->setExpanded(true);
            } else if (!result.parentId.isEmpty()) {
                if (itemById.contains(result.parentId)) {
                    auto *p = itemById.value(result.parentId);
                    p->addChild(item);
                    p->setExpanded(true);
                } else {
                    pendingChildren.insert(result.parentId, item);
                }
            } else {
                group->insertChild(state && state->status ? group->indexOfChild(state->status) : group->childCount(), item);
            }

            if (!identity.isEmpty() && pendingChildren.contains(identity)) {
                const auto waiting = pendingChildren.values(identity);
                for (auto *childItem : waiting) {
                    item->addChild(childItem);
                    item->setExpanded(true);
                }
                pendingChildren.remove(identity);
            }

            for (const auto &child : result.children) {
                addResultItem(item, child);
            }
        };

    for (const auto &result : results) {
        addResultItem(nullptr, result);
    }

    for (auto *orphan : pendingChildren) {
        group->insertChild(state && state->status ? group->indexOfChild(state->status) : group->childCount(), orphan);
    }
}

void SearchTab::addResults(const QString &providerName, const QList<SearchResult> &results, const QString &providerId)
{
    auto *group = groupForName(providerName);
    group->setData(0, Qt::UserRole + 20, QVariant::fromValue(ProviderClassification::builtin(providerId)));
    const int first = group->childCount();
    appendResults(group, results, nullptr, providerId);
    for (int index = first; index < group->childCount(); ++index) {
        auto *item = group->child(index);
        if (item->data(0, Qt::UserRole).canConvert<SearchResult>())
            item->setData(0, ProviderRole, providerId.isEmpty() ? providerName : providerId);
    }
    updateDisplayFilters();
}

void SearchTab::setError(const QString &providerName, const QString &errorMsg)
{
    auto *item = new QTreeWidgetItem(groupForName(providerName));
    item->setText(0, QStringLiteral("Error: ") + errorMsg);
    item->setForeground(0, Qt::red);
    item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
    updateDisplayFilters();
}

void SearchTab::onResultClicked(QTreeWidgetItem *item, int column)
{
    Q_UNUSED(column);
    m_selected = item && item->data(0, Qt::UserRole).isValid() ? item : nullptr;
    renderResult(m_selected);
    updateDetailsControl();
    loadInitialDetails();
    if (m_selected) emit resultViewed(m_selected->data(0, ProviderRole).toString(), m_selected->data(0, Qt::UserRole).value<SearchResult>());
}

void SearchTab::loadInitialDetails()
{
    if (m_selected && !m_selected->data(0, DetailLoadedRole).toBool())
        loadDetails();
}

void SearchTab::loadDetails(bool refresh)
{
    if (!m_selected || m_detailRequest)
        return;
    if (!refresh && m_selected->data(0, DetailLoadedRole).toBool() && m_selected->data(0, DetailTokenRole).toString().isEmpty())
        return;
    const auto result = m_selected->data(0, Qt::UserRole).value<SearchResult>();
    const QString id = m_selected->data(0, ProviderRole).toString();
    auto it = m_states.find(id);
    if (it == m_states.end() || !it->provider || !sourceEligible(it->provider) || it->detailRetryAt > QDateTime::currentDateTimeUtc())
        return;
    auto *continuation = qobject_cast<SearchProviderContinuation *>(it->provider);
    if (!continuation || !continuation->supportsDetails())
        return;
    m_detailProvider = id;
    m_detailId = result.id;
    m_detailRequest = ++m_nextRequest;
    const QString token = refresh ? QString() : m_selected->data(0, DetailTokenRole).toString();
    updateDetailsControl();
    const quint64 requestId = m_detailRequest;
    auto start = [this, id, resultId = result.id, token, requestId](bool ready, const QString &error) {
        if (m_detailRequest != requestId || !m_states.value(id).provider)
            return;
        auto *provider = m_states.value(id).provider.data();
        if (!ready || !sourceEligible(provider)) {
            emit provider->requestFailed(requestId, ready ? QStringLiteral("Source is disabled in Settings") : error);
            return;
        }
        if (auto *capability = qobject_cast<SearchProviderContinuation *>(provider))
            capability->requestDetails(resultId, token, requestId);
    };
    if (it->authentication)
        it->authentication->ensureReady(this, start);
    else
        start(true, {});
}

void SearchTab::updateDetailsControl()
{
    bool supported = false;
    QDateTime retryAt;
    if (m_selected && m_selected->data(0, Qt::UserRole).isValid()) {
        auto it = m_states.find(m_selected->data(0, ProviderRole).toString());
        if (it != m_states.end() && it->provider && sourceEligible(it->provider)) {
            auto *continuation = qobject_cast<SearchProviderContinuation *>(it->provider);
            retryAt = it->detailRetryAt;
            supported = continuation && continuation->supportsDetails() &&
                        (!m_selected->data(0, DetailLoadedRole).toBool() || !m_selected->data(0, DetailTokenRole).toString().isEmpty());
        }
    }
    m_detailsButton->setVisible(supported);
    m_detailsButton->setEnabled(!m_detailRequest && retryAt <= QDateTime::currentDateTimeUtc());
    m_detailsButton->setText(m_detailRequest ? QStringLiteral("Loading details…")
                                             : (m_selected && !m_selected->data(0, DetailTokenRole).toString().isEmpty()
                                                    ? QStringLiteral("Load more content")
                                                    : QStringLiteral("Load full details")));
    const qint64 delay = QDateTime::currentDateTimeUtc().msecsTo(retryAt);
    if (delay > 0)
        QTimer::singleShot(int(delay), this, &SearchTab::updateDetailsControl);
}

void SearchTab::renderResult(QTreeWidgetItem *item)
{
    if (!item || !item->data(0, Qt::UserRole).isValid()) {
        m_detailsView->clear();
        if (m_mangaBakaExperimentalView)
            m_mangaBakaExperimentalView->clear();
        if (m_structuredPresentationView)
            m_structuredPresentationView->clear();
        if (m_presentationSwitchButton)
            m_presentationSwitchButton->hide();
        if (m_summaryStack)
            m_summaryStack->setCurrentWidget(m_detailsView);
        m_rawDataButton->hide();
        m_sourceLink->setResult({});
        if (m_openDetailsWindowButton) {
            m_openDetailsWindowButton->hide();
        }
        if (m_detailStack) {
            m_detailStack->setCurrentWidget(m_emptyStateWidget);
        }
        return;
    }
    if (m_detailStack) {
        m_detailStack->setCurrentWidget(m_detailContainer);
    }
    if (m_openDetailsWindowButton) {
        m_openDetailsWindowButton->show();
    }
    const auto res = item->data(0, Qt::UserRole).value<SearchResult>();
    m_sourceLink->setResult(res);
    const auto content = item->data(0, ContentRole).value<ResultContent>();
    const QString providerId = item->data(0, ProviderRole).toString();
    const QString providerName = m_states.contains(providerId) && m_states[providerId].provider
                                     ? m_states[providerId].provider->name()
                                     : (item->parent() ? item->parent()->text(0) : providerId);

    const auto metadata = item->data(0, MetadataRole).value<ResultMetadata>();
    const auto *spec = PresentationRegistry::findForResult(providerId, res);
    const QString overrideKey = providerId + QLatin1Char('\0') + res.id;
    std::optional<bool> sessionOverride;
    if (m_sessionPresentationOverrides.contains(overrideKey))
        sessionOverride = m_sessionPresentationOverrides.value(overrideKey);
    const bool useQml = spec && PresentationPolicy::effectiveUseQml(providerId, spec->tier, sessionOverride);

    if (spec && spec->usesDedicatedMangaBakaHost && useQml && m_mangaBakaExperimentalView && m_summaryStack) {
        if (m_structuredPresentationView)
            m_structuredPresentationView->structuredModel()->abortArtworkIfDifferentResult(providerId, res.id);
        m_mangaBakaExperimentalView->setResult(res, metadata, content, providerName);
        m_summaryStack->setCurrentWidget(m_mangaBakaExperimentalView);
    } else if (spec && spec->usesDedicatedMangaBakaHost && !PresentationPolicy::isQmlCompiledIn() &&
               m_mangaBakaExperimentalView && m_summaryStack) {
        if (m_structuredPresentationView)
            m_structuredPresentationView->structuredModel()->abortArtworkIfDifferentResult(providerId, res.id);
        m_mangaBakaExperimentalView->setResult(res, metadata, content, providerName);
        m_summaryStack->setCurrentWidget(m_mangaBakaExperimentalView);
    } else if (spec && !spec->usesDedicatedMangaBakaHost && useQml && m_structuredPresentationView && m_summaryStack) {
        if (m_mangaBakaExperimentalView)
            m_mangaBakaExperimentalView->model()->abortArtworkIfDifferentResult(res.id);
        m_structuredPresentationView->setResult(providerId, res, metadata, content, providerName, true);
        if (m_structuredPresentationView->isUsingQml()) {
            m_summaryStack->setCurrentWidget(m_structuredPresentationView);
        } else {
            m_summaryStack->setCurrentWidget(m_detailsView);
            m_detailsView->setHtml(Content::renderResultHtml(res, content, providerName) + Metadata::renderMetadataHtml(metadata));
        }
    } else {
        if (m_structuredPresentationView)
            m_structuredPresentationView->structuredModel()->abortArtworkIfDifferentResult(providerId, res.id);
        if (m_mangaBakaExperimentalView)
            m_mangaBakaExperimentalView->model()->abortArtworkIfDifferentResult(res.id);
        if (m_summaryStack)
            m_summaryStack->setCurrentWidget(m_detailsView);
        m_detailsView->setHtml(Content::renderResultHtml(res, content, providerName) + Metadata::renderMetadataHtml(metadata));
    }
    if (m_presentationSwitchButton) {
        const bool canSwitch = PresentationPolicy::isQmlCompiledIn() && spec != nullptr;
        m_presentationSwitchButton->setVisible(canSwitch);
        if (canSwitch)
            m_presentationSwitchButton->setText(useQml ? i18n("Generic view") : i18n("Rich QML view"));
    }
    m_rawDataButton->setVisible(Content::hasRawSources(res, metadata));
}

QMenu *SearchTab::createResultMenu(QTreeWidgetItem *item)
{
    if (!item || !item->data(0, Qt::UserRole).canConvert<SearchResult>())
        return nullptr;
    m_resultsTree->setCurrentItem(item);
    onResultClicked(item, 0);
    const SearchResult result = item->data(0, Qt::UserRole).value<SearchResult>();
    const QString providerId = item->data(0, ProviderRole).toString();
    const auto state = m_states.value(providerId);
    auto *continuation = state.provider ? qobject_cast<SearchProviderContinuation *>(state.provider) : nullptr;
    const bool canRefresh = continuation && continuation->supportsDetails() && !m_detailRequest && m_detailsButton->isEnabled();
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("resultContextMenu"));
    auto *commands = new ResultActions(result, canRefresh, menu);
    menu->addAction(commands->refresh);
    menu->addAction(commands->openDetailsInNewWindow);
    menu->addSeparator();
    menu->addAction(commands->copyUrl);
    menu->addAction(commands->openUrl);
    menu->addAction(commands->copyTitle);
    connect(commands, &ResultActions::openDetailsInNewWindowRequested, this, [this, item] {
        openResultDetailsInNewWindow(item);
    });
    connect(commands, &ResultActions::refreshRequested, this, [this, providerId, resultId = result.id] {
        const auto state = m_states.value(providerId);
        auto *target = state.items.value(resultId);
        if (!target)
            return;
        m_resultsTree->setCurrentItem(target);
        onResultClicked(target, 0);
        loadDetails(true);
    });
    const auto titles = Languages::fromData(result.additionalData.value(QStringLiteral("localizedTitles")), providerId);
    if (titles.size() > 1) {
        auto *action = menu->addAction(i18n("All titles…")); action->setObjectName(QStringLiteral("showAllTitles"));
        connect(action, &QAction::triggered, this, [this, titles] { Languages::showAllTitles(titles, this); });
    }
    const auto rawSources = Content::extractRawSources(result, item->data(0, MetadataRole).value<ResultMetadata>());
    if (rawSources.size() == 1) {
        auto *rawAction = menu->addAction(i18n("Show Raw Data (%1)…", rawSources.first().label));
        rawAction->setObjectName(QStringLiteral("showRawData"));
        connect(rawAction, &QAction::triggered, this, [this, src = rawSources.first(), title = result.title] { Content::showRawSourceDialog(src, this, title); });
    } else if (rawSources.size() > 1) {
        auto *rawMenu = menu->addMenu(i18n("Show Raw Data"));
        rawMenu->setObjectName(QStringLiteral("showRawDataMenu"));
        for (const auto &src : rawSources) {
            auto *act = rawMenu->addAction(src.label);
            act->setObjectName(QStringLiteral("rawSource-") + src.id);
            connect(act, &QAction::triggered, this, [this, src, title = result.title] { Content::showRawSourceDialog(src, this, title); });
        }
    }
    return menu;
}

ResultDetailWindow *SearchTab::openResultDetailsInNewWindow(QTreeWidgetItem *item)
{
    if (!item || !item->data(0, Qt::UserRole).canConvert<SearchResult>()) {
        return nullptr;
    }
    const SearchResult result = item->data(0, Qt::UserRole).value<SearchResult>();
    const QString providerName = item->parent() ? item->parent()->text(0) : QString();
    const auto metadata = item->data(0, MetadataRole).value<ResultMetadata>();
    const auto content = item->data(0, ContentRole).value<ResultContent>();

    const QString providerId = item->data(0, ProviderRole).toString();
    const QString overrideKey = providerId + QLatin1Char('\0') + result.id;
    std::optional<bool> initialUseQml;
    if (m_sessionPresentationOverrides.contains(overrideKey))
        initialUseQml = m_sessionPresentationOverrides.value(overrideKey);
    auto *detailWin = new ResultDetailWindow(result, providerName, metadata, content, nullptr, providerId, initialUseQml);
    detailWin->show();
    detailWin->raise();
    detailWin->activateWindow();
    emit detailWindowCreated(detailWin);
    return detailWin;
}

void SearchTab::showResultMenu(QTreeWidgetItem *item, const QPoint &globalPosition)
{
    auto *menu = createResultMenu(item);
    if (!menu)
        return;
    connect(menu, &QMenu::aboutToHide, menu, &QObject::deleteLater);
    menu->popup(globalPosition);
}

bool SearchTab::eventFilter(QObject *watched, QEvent *event)
{
    if (m_mainSplitter && watched == m_mainSplitter->handle(1)) {
        if (event->type() == QEvent::MouseButtonDblClick) {
            resetMainSplitterSizes();
            return true;
        } else if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (resizeSplitterWithKey(m_mainSplitter, keyEvent)) return true;
            if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter || keyEvent->key() == Qt::Key_Space) {
                resetMainSplitterSizes();
                return true;
            }
        }
    }

    if (event->type() == QEvent::Wheel && !m_suppressInteractionTracking &&
        ((m_resultsTree && watched == m_resultsTree->viewport()) ||
         (m_detailsView && watched == m_detailsView->viewport()) ||
         (m_detailsView && m_detailsView->verticalScrollBar() && watched == m_detailsView->verticalScrollBar()))) {
        markUserInteracted(QStringLiteral("scroll"));
    }

    if ((watched == m_resultsTree || watched == m_resultsTree->viewport()) && event->type() == QEvent::ContextMenu) {
        auto *context = static_cast<QContextMenuEvent *>(event);
        auto *item = context->reason() == QContextMenuEvent::Keyboard
                         ? m_resultsTree->currentItem()
                         : m_resultsTree->itemAt(m_resultsTree->viewport()->mapFromGlobal(context->globalPos()));
        const QPoint position = context->reason() == QContextMenuEvent::Keyboard && item
                                    ? m_resultsTree->viewport()->mapToGlobal(m_resultsTree->visualItemRect(item).center())
                                    : context->globalPos();
        showResultMenu(item, position);
        event->accept();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

QSplitter *SearchTab::mainSplitter() const
{
    return m_mainSplitter;
}

QWidget *SearchTab::emptyStateWidget() const
{
    return m_emptyStateWidget;
}

void SearchTab::saveLayout(QSplitter *changed)
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Layout"));
    if (changed == m_mainSplitter) {
        const auto sizes = m_mainSplitter->sizes();
        if (sizes.size() == 2 && sizes[0] > 0 && sizes[1] > 0) {
            group.writeEntry(QStringLiteral("SearchTabSplitter"), sizes);
        }
    }
    group.sync();
}

void SearchTab::restoreLayout()
{
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Layout"));
    const QList<int> defaultMainSizes = {260, 540};

    if (m_mainSplitter) {
        QList<int> mainSizes = group.readEntry(QStringLiteral("SearchTabSplitter"), defaultMainSizes);
        if (mainSizes.size() == 2 && mainSizes[0] > 0 && mainSizes[1] > 0) {
            m_mainSplitter->setSizes(mainSizes);
        } else {
            m_mainSplitter->setSizes(defaultMainSizes);
        }
    }


}

void SearchTab::resetMainSplitterSizes()
{
    if (!m_mainSplitter)
        return;
    const int total = m_mainSplitter->width();
    if (total > 0) {
        const int left = qMax(150, total / 3);
        const int right = qMax(200, total - left);
        m_mainSplitter->setSizes({left, right});
    } else {
        m_mainSplitter->setSizes({260, 540});
    }
    saveLayout(m_mainSplitter);
}

QWidget *SearchTab::createEmptyStateWidget(QWidget *parent)
{
    auto *widget = new QWidget(parent);
    widget->setObjectName(QStringLiteral("emptyDetailState"));
    widget->setAccessibleName(QStringLiteral("No result selected"));
    widget->setAccessibleDescription(QStringLiteral("Select a search result from the list to view its details, summary, and metadata."));

    auto *layout = new QVBoxLayout(widget);
    layout->setAlignment(Qt::AlignCenter);
    layout->setSpacing(10);
    layout->setContentsMargins(20, 20, 20, 20);

    auto *iconLabel = new QLabel(widget);
    iconLabel->setObjectName(QStringLiteral("emptyStateIcon"));
    iconLabel->setAlignment(Qt::AlignCenter);
    QIcon icon = QIcon::fromTheme(QStringLiteral("edit-find"));
    if (icon.isNull()) {
        icon = QIcon::fromTheme(QStringLiteral("system-search"));
    }
    if (!icon.isNull()) {
        iconLabel->setPixmap(icon.pixmap(48, 48));
    }
    layout->addWidget(iconLabel);

    auto *titleLabel = new QLabel(QStringLiteral("No result selected"), widget);
    titleLabel->setObjectName(QStringLiteral("emptyStateTitle"));
    titleLabel->setAlignment(Qt::AlignCenter);
    QFont titleFont = titleLabel->font();
    titleFont.setBold(true);
    titleFont.setPointSize(titleFont.pointSize() + 1);
    titleLabel->setFont(titleFont);
    layout->addWidget(titleLabel);

    auto *descLabel = new QLabel(QStringLiteral("Select a search result on the left to view its details, summary, and metadata."), widget);
    descLabel->setObjectName(QStringLiteral("emptyStateDescription"));
    descLabel->setAlignment(Qt::AlignCenter);
    descLabel->setWordWrap(true);
    descLabel->setMaximumWidth(360);
    QPalette pal = descLabel->palette();
    pal.setColor(QPalette::WindowText, pal.color(QPalette::Disabled, QPalette::WindowText));
    descLabel->setPalette(pal);
    layout->addWidget(descLabel);

    return widget;
}

void SearchTab::setPoppedOut(bool poppedOut)
{
    m_popOutButton->setVisible(!poppedOut);
}

void SearchTab::updateDisplayFilters()
{
    auto addChip = [this](const QString &id, const ProviderClassification &classification) {
        if (m_filterButtons.contains(id))
            return;
        const auto label = id == QLatin1String("display:unclassified") ? i18n("Unclassified") : classification.label(id);
        auto *button = new QToolButton(this);
        button->setText(label); button->setCheckable(true);
        button->setFocusPolicy(Qt::StrongFocus);
        button->setProperty("providerFacet", id);
        button->setObjectName(QStringLiteral("displayFacet-") + id);
        button->setAccessibleName(i18n("Filter loaded results: %1", label));
        button->setToolTip(i18n("Toggle filter for %1. Multiple selected tags show matching results from any selected category (inclusive union).", label));
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(QStringLiteral(
            "QToolButton { border-radius: 10px; padding: 2px 8px; border: 1px solid palette(mid); background: palette(window); }"
            "QToolButton:checked { background: palette(highlight); color: palette(highlighted-text); border: 1px solid palette(highlight); font-weight: bold; }"
            "QToolButton:hover:!checked { background: palette(button); }"
            "QToolButton:focus { border: 1px solid palette(highlight); }"
        ));
        m_filterButtons.insert(id, button);
        m_filterLayout->insertWidget(m_filterLayout->count(), button);
        connect(button, &QToolButton::toggled, this, [this, id](bool checked) {
            if (checked) m_selectedFacets.insert(id); else m_selectedFacets.remove(id);
            applyDisplayFilters();
            markUserInteracted(QStringLiteral("filter"));
        });
    };

    for (int i = 0; i < m_resultsTree->topLevelItemCount(); ++i) {
        const auto classification = m_resultsTree->topLevelItem(i)->data(0, Qt::UserRole + 20).value<ProviderClassification>();
        auto facets = classification.facets;
        if (facets.isEmpty()) facets.append(QStringLiteral("display:unclassified"));
        for (const auto &id : facets)
            addChip(id, classification);
    }
    for (const auto &choice : std::as_const(m_sourceChoices)) {
        if (!choice.selectable)
            continue;
        for (const auto &id : choice.classification.facets)
            addChip(id, choice.classification);
    }
    applyDisplayFilters();
}

void SearchTab::applyDisplayFilters()
{
    int visible = 0;
    const int count = m_resultsTree->topLevelItemCount();
    for (int i = 0; i < count; ++i) {
        auto *group = m_resultsTree->topLevelItem(i);
        const auto facets = group->data(0, Qt::UserRole + 20).value<ProviderClassification>().facets;
        bool matches = m_selectedFacets.isEmpty();
        if (!matches && facets.isEmpty()) {
            matches = m_selectedFacets.contains(QStringLiteral("display:unclassified"));
        } else if (!matches) {
            matches = false;
            for (const auto &id : facets) {
                if (m_selectedFacets.contains(id)) {
                    matches = true;
                    break;
                }
            }
        }
        group->setHidden(!matches);
        if (matches) ++visible;
    }

    m_pendingExpansionSources.clear();
    if (!m_selectedFacets.isEmpty()) {
        for (const auto &choice : std::as_const(m_sourceChoices)) {
            if (!choice.selectable || hasProvider(choice.id))
                continue;
            for (const auto &facet : choice.classification.facets) {
                if (m_selectedFacets.contains(facet)) {
                    m_pendingExpansionSources.insert(choice.id);
                    break;
                }
            }
        }
    }

    if (m_expandScopeButton) {
        if (!m_pendingExpansionSources.isEmpty()) {
            m_expandScopeButton->setText(i18n("Search %1 additional source(s)", m_pendingExpansionSources.size()));
            m_expandScopeButton->setVisible(true);
        } else {
            m_expandScopeButton->setVisible(false);
        }
    }

    // Keep selection, loaded detail documents and every provider's continuation
    // state intact, including when the selected result's group is hidden.
    if (m_selectedFacets.isEmpty()) {
        m_filterStatus->setText(i18n("Show loaded results"));
    } else if (!m_pendingExpansionSources.isEmpty()) {
        m_filterStatus->setText(i18n("Loaded source groups: %1 of %2 (%3 unqueried available)",
                                     visible, count, m_pendingExpansionSources.size()));
    } else {
        m_filterStatus->setText(i18n("Loaded source groups: %1 of %2", visible, count));
    }
}

void SearchTab::rebuildExpandScopeMenu()
{
    if (!m_expandScopeMenuButton)
        return;

    QSet<QString> unqueriedIds;
    QMap<QString, QSet<QString>> facetToIds;
    QMap<QString, QString> facetLabels;
    for (const auto &choice : std::as_const(m_sourceChoices)) {
        if (!choice.selectable || hasProvider(choice.id))
            continue;
        unqueriedIds.insert(choice.id);
        for (const QString &facet : choice.classification.facets) {
            facetToIds[facet].insert(choice.id);
            if (!facetLabels.contains(facet))
                facetLabels.insert(facet, choice.classification.label(facet));
        }
    }

    auto *menu = new QMenu(m_expandScopeMenuButton);
    if (!unqueriedIds.isEmpty()) {
        auto *allAction = menu->addAction(i18n("All enabled sources (%1 unqueried)", unqueriedIds.size()));
        allAction->setObjectName(QStringLiteral("expandScopeAll"));
        connect(allAction, &QAction::triggered, this, [this, unqueriedIds] {
            markUserInteracted(QStringLiteral("expand"));
            QSet<QString> expanded = m_appliedSources;
            for (auto it = m_states.cbegin(); it != m_states.cend(); ++it)
                expanded.insert(it.key());
            expanded.unite(unqueriedIds);
            emit searchSelectedSourcesRequested(expanded);
        });

        if (!facetToIds.isEmpty())
            menu->addSeparator();

        QStringList sortedFacets = facetToIds.keys();
        sortedFacets.sort();
        for (const QString &facet : sortedFacets) {
            const QSet<QString> addIds = facetToIds.value(facet);
            auto *act = menu->addAction(i18n("%1 (%2)", facetLabels.value(facet, facet), addIds.size()));
            act->setObjectName(QStringLiteral("expandScopeFacet-") + facet);
            connect(act, &QAction::triggered, this, [this, addIds] {
                markUserInteracted(QStringLiteral("expand"));
                QSet<QString> expanded = m_appliedSources;
                for (auto it = m_states.cbegin(); it != m_states.cend(); ++it)
                    expanded.insert(it.key());
                expanded.unite(addIds);
                emit searchSelectedSourcesRequested(expanded);
            });
        }
    }

    if (auto *old = m_expandScopeMenuButton->menu())
        old->deleteLater();
    m_expandScopeMenuButton->setMenu(menu);
    m_expandScopeMenuButton->setVisible(!unqueriedIds.isEmpty());
}

void SearchTab::setSourceChoices(const QList<SearchSourceChoice> &choices)
{
    m_respectSourcePolicy = true;
    m_sourceChoices = choices;
    auto *menu = new QMenu(m_sourceButton);
    m_sourceDraft.clear();
    for (const auto &choice : choices) {
        auto *action = menu->addAction(choice.name + QStringLiteral(" — ") + choice.explanation);
        action->setObjectName(QStringLiteral("sourceChoice-") + choice.id);
        action->setCheckable(true); action->setChecked(choice.selected); action->setEnabled(choice.selectable);
        if (choice.selected) m_sourceDraft.insert(choice.id);
        connect(action, &QAction::toggled, this, [this, id = choice.id](bool selected) {
            if (selected) m_sourceDraft.insert(id); else m_sourceDraft.remove(id);
        });
    }
    if (auto *old = m_sourceButton->menu()) old->deleteLater();
    m_sourceButton->setMenu(menu);
    m_sourceButton->setVisible(!choices.isEmpty()); m_applySources->setVisible(!choices.isEmpty());
    updateDisplayFilters();
    rebuildExpandScopeMenu();
}

void SearchTab::applySourceEligibility(const QSet<QString> &selected)
{
    m_hasTemporarySelection = true; m_appliedSources = selected;
    for (auto it = m_states.begin(); it != m_states.end(); ++it) {
        auto &state = it.value();
        if (!state.provider) continue;
        const bool enabled = selected.contains(it.key());
        state.provider->setEnabled(enabled);
        if (!enabled) {
            if (auto *continuation = qobject_cast<SearchProviderContinuation *>(state.provider)) continuation->cancelRequests();
            state.pending = 0;
            if (m_detailProvider == it.key()) { m_detailRequest = 0; m_detailProvider.clear(); m_detailId.clear(); }
        } else if (!state.started && !state.pending) {
            loadMore(it.key());
        }
    }
    updateDetailsControl();
    applyDisplayFilters();
    rebuildExpandScopeMenu();
}

bool SearchTab::sourceEligible(SearchProvider *provider) const
{
    if (!provider || !provider->isEnabled()) return false;
    if (!m_respectSourcePolicy) return true;
    const auto config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    return ProviderEligibility::resolve(KConfigGroup(config, QStringLiteral("Providers")),
        KConfigGroup(config, QStringLiteral("ProviderGroups")), provider->id(), provider->classification(),
        m_hasTemporarySelection ? std::optional<bool>(m_appliedSources.contains(provider->id())) : std::nullopt).enabled;
}
