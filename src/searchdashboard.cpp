#include "searchdashboard.h"
#include "flowlayout.h"
#include <KLocalizedString>
#include <QAction>
#include <QComboBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QStyleHints>
#include <QTimer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QIcon>
#include <QShortcut>
#include <QStringListModel>
#include <QVBoxLayout>

namespace
{

class ScopeButton : public QToolButton
{
public:
    explicit ScopeButton(QWidget *parent)
        : QToolButton(parent)
        , pinAction(new QAction(this))
    {
        setCheckable(true);
        setAutoRaise(true);
        setFocusPolicy(Qt::StrongFocus);
        setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        setIconSize(QSize(12, 12));
        auto *shortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Space), this);
        shortcut->setContext(Qt::WidgetShortcut);
        shortcut->setAutoRepeat(false);
        connect(shortcut, &QShortcut::activated, pinAction, &QAction::trigger);

        pinAction->setObjectName(QStringLiteral("pinScope"));
        auto *menu = new QMenu(this);
        menu->addAction(pinAction);
        setContextMenuPolicy(Qt::CustomContextMenu);
        connect(this, &QWidget::customContextMenuRequested, menu, [this, menu](const QPoint &position) {
            menu->popup(mapToGlobal(position));
        });

        m_hold.setSingleShot(true);
        connect(&m_hold, &QTimer::timeout, this, [this] {
            if (isDown()) {
                m_held = true;
                setDown(false);
                pinAction->trigger();
            }
        });
    }

    void setPinned(bool pinned, const QString &label, int sourceCount)
    {
        m_pinned = pinned;
        const auto pin = pinned ? QIcon::fromTheme(QStringLiteral("pin")) : QIcon();
        setIcon(pin);
        const QString text = i18n("%1 (%2)", label, sourceCount);
        setText(pinned && pin.isNull() ? i18n("📌 %1", text) : text);
        setAccessibleName(pinned ? i18n("%1, pinned search category", label) : i18n("%1 search category", label));
        setToolTip(i18n("%1 (%2 sources). Click or press Space to select. Hold or press Ctrl+Space to pin or unpin.", label, sourceCount));
        setAccessibleDescription(toolTip());
        pinAction->setText(pinned ? i18n("Unpin %1", label) : i18n("Pin %1", label));
    }

    QAction *const pinAction;

protected:
    void nextCheckState() override
    {
        if (!m_pinned)
            QToolButton::nextCheckState();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        QToolButton::mousePressEvent(event);
        if (event->button() == Qt::LeftButton) {
            m_held = false;
            m_pressPosition = event->position().toPoint();
            if (isDown())
                m_hold.start(QGuiApplication::styleHints()->mousePressAndHoldInterval());
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_held) {
            event->accept();
            return;
        }
        QToolButton::mouseMoveEvent(event);
        if (!isDown() || (event->position().toPoint() - m_pressPosition).manhattanLength() >= QGuiApplication::styleHints()->startDragDistance())
            m_hold.stop();
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_hold.stop();
            if (m_held) {
                m_held = false;
                event->accept();
                return;
            }
        }
        QToolButton::mouseReleaseEvent(event);
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::UngrabMouse || event->type() == QEvent::Hide)
            m_hold.stop();
        return QToolButton::event(event);
    }

private:
    QTimer m_hold;
    QPoint m_pressPosition;
    bool m_held = false;
    bool m_pinned = false;
};

} // namespace

SearchDashboard::SearchDashboard(QWidget *parent) : QWidget(parent), m_searchBar(new QLineEdit(this)), m_completer(new QCompleter(this))
{
    QVBoxLayout *layout = new QVBoxLayout(this);

    m_searchBar->setPlaceholderText(QStringLiteral("Enter search query..."));
    m_searchBar->setCompleter(m_completer);
    connect(m_searchBar, &QLineEdit::textEdited, this, [this](const QString &text) {
        m_userEditedQuery = !text.trimmed().isEmpty();
    });
    layout->addWidget(m_searchBar);

    auto *searchButtonsLayout = new QHBoxLayout;
    QPushButton *searchButton = new QPushButton(QStringLiteral("Search"), this);
    searchButton->setObjectName(QStringLiteral("searchMain"));
    searchButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-find")));
    QPushButton *searchNewWindowButton = new QPushButton(QStringLiteral("Search in New Window"), this);
    searchNewWindowButton->setObjectName(QStringLiteral("searchNewWindow"));
    searchNewWindowButton->setIcon(QIcon::fromTheme(QStringLiteral("window-new")));
    searchButtonsLayout->addWidget(searchButton);
    searchButtonsLayout->addWidget(searchNewWindowButton);
    layout->addLayout(searchButtonsLayout);

    m_scopeWidget = new QWidget(this);
    m_scopeWidget->setObjectName(QStringLiteral("preQueryScopeSection"));
    auto *scopeBox = new QVBoxLayout(m_scopeWidget);
    scopeBox->setContentsMargins(0, 0, 0, 0);
    scopeBox->setSpacing(4);
    auto *scopeHeader = new QHBoxLayout;
    scopeHeader->setContentsMargins(0, 0, 0, 0);
    m_scopePreview = new QLabel(i18n("Scope: all enabled sources"), m_scopeWidget);
    m_scopePreview->setObjectName(QStringLiteral("preQueryScopePreview"));
    m_scopePreview->setTextFormat(Qt::PlainText);
    scopeHeader->addWidget(m_scopePreview, 1);
    m_clearScope = new QToolButton(m_scopeWidget);
    m_clearScope->setObjectName(QStringLiteral("clearPreQueryScope"));
    m_clearScope->setText(QStringLiteral("×"));
    m_clearScope->setToolTip(i18n("Reset to all enabled sources"));
    m_clearScope->setAccessibleName(i18n("Reset pre-query source scope"));
    m_clearScope->setAutoRaise(true);
    m_clearScope->setFocusPolicy(Qt::StrongFocus);
    m_clearScope->setVisible(false);
    connect(m_clearScope, &QToolButton::clicked, this, &SearchDashboard::clearScopeSelection);
    scopeHeader->addWidget(m_clearScope);
    scopeBox->addLayout(scopeHeader);
    m_scopeLayout = new FlowLayout(4, 4);
    scopeBox->addLayout(m_scopeLayout);
    m_scopeWidget->setVisible(false);
    layout->addWidget(m_scopeWidget);

    m_recentSection = new QWidget(this);
    m_recentSection->setObjectName(QStringLiteral("recentActivitySection"));
    auto *recentLayout = new QVBoxLayout(m_recentSection);

    auto *headerLayout = new QHBoxLayout;
    headerLayout->addWidget(new QLabel(QStringLiteral("Recent activity"), m_recentSection));
    headerLayout->addStretch();
    m_filterCombo = new QComboBox(m_recentSection);
    m_filterCombo->setObjectName(QStringLiteral("recentActivityFilter"));
    m_filterCombo->addItem(QStringLiteral("Searches"), int(ActivityFilter::Searches));
    m_filterCombo->addItem(QStringLiteral("All activity"), int(ActivityFilter::All));
    m_filterCombo->addItem(QStringLiteral("Viewed results"), int(ActivityFilter::Viewed));
    m_filterCombo->addItem(QStringLiteral("Captured clipboard"), int(ActivityFilter::Captured));
    headerLayout->addWidget(m_filterCombo);
    recentLayout->addLayout(headerLayout);

    connect(m_filterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        refreshRecent();
    });

    m_recentList = new QListWidget(m_recentSection);
    m_recentList->setObjectName(QStringLiteral("recentActivityList"));
    m_recentList->setAccessibleName(QStringLiteral("Recent searches, viewed results and captured clipboard items"));
    recentLayout->addWidget(m_recentList);
    m_recentEmpty = new QLabel(QStringLiteral("No recent activity yet."), m_recentSection);
    recentLayout->addWidget(m_recentEmpty);
    auto *buttons = new QHBoxLayout;
    auto *open = new QPushButton(QStringLiteral("Revisit / search"), m_recentSection);
    open->setObjectName(QStringLiteral("openRecentItem"));
    m_removeRecent = new QPushButton(QStringLiteral("Remove selected"), m_recentSection);
    m_removeRecent->setObjectName(QStringLiteral("removeRecentItem"));
    m_clearRecent = new QPushButton(QStringLiteral("Clear recent activity…"), m_recentSection);
    m_clearRecent->setObjectName(QStringLiteral("clearRecentActivity"));
    for (auto *button : {open, m_removeRecent, m_clearRecent})
        buttons->addWidget(button);
    recentLayout->addLayout(buttons);
    layout->addWidget(m_recentSection);
    auto activate = [this](QListWidgetItem *item) {
        if (item)
            emit recentActivated(item->data(Qt::UserRole).value<RecentItem>());
    };
    connect(m_recentList, &QListWidget::itemActivated, this, activate);
    connect(open, &QPushButton::clicked, this, [this, activate] { activate(m_recentList->currentItem()); });
    auto remove = [this] {
        auto *item = m_recentList->currentItem();
        if (m_recent && item)
            m_recent->remove(item->data(Qt::UserRole).value<RecentItem>().key);
    };
    connect(m_removeRecent, &QPushButton::clicked, this, remove);
    auto *deleteKey = new QShortcut(QKeySequence::Delete, m_recentList);
    deleteKey->setContext(Qt::WidgetShortcut);
    connect(deleteKey, &QShortcut::activated, this, remove);
    connect(m_recentList, &QListWidget::currentRowChanged, this, [this, open](int row) {
        open->setEnabled(row >= 0);
        m_removeRecent->setEnabled(row >= 0);
    });
    connect(m_clearRecent, &QPushButton::clicked, this, [this] {
        if (m_recent &&
            QMessageBox::question(
                this, QStringLiteral("Clear recent activity"),
                QStringLiteral("Remove all recent activity, including saved entries? Search autocomplete and open tabs are kept.")) ==
                QMessageBox::Yes)
            m_recent->clear();
    });
    refreshRecent();
    layout->addStretch();

    connect(m_searchBar, &QLineEdit::returnPressed, this, &SearchDashboard::onSearchTriggered);
    connect(searchButton, &QPushButton::clicked, this, &SearchDashboard::onSearchTriggered);
    connect(searchNewWindowButton, &QPushButton::clicked, this, [this] {
        const QString query = m_searchBar->text().trimmed();
        if (!query.isEmpty()) {
            const QueryScope scope = selectedScope();
            emit searchInNewWindowScopedRequested(query, scope);
            emit searchInNewWindowRequested(query);
            clearTemporaryScopes();
        }
    });
}

SearchDashboard::~SearchDashboard() {}

void SearchDashboard::loadHistory(const QStringList &history)
{
    m_history = history;
    m_completer->setModel(new QStringListModel(m_history, m_completer));
}

QStringList SearchDashboard::saveHistory() const
{
    return m_history;
}

void SearchDashboard::prepareQuery(const QString &query, bool focus)
{
    m_searchBar->setText(query);
    m_searchBar->selectAll();
    if (focus)
        m_searchBar->setFocus();
}

bool SearchDashboard::prepareCapturedQuery(const QString &query, bool focus, bool forceOverwrite)
{
    if (!forceOverwrite && m_userEditedQuery && !m_searchBar->text().trimmed().isEmpty())
        return false;
    m_searchBar->setText(query);
    m_userEditedQuery = false;
    m_searchBar->selectAll();
    if (focus)
        m_searchBar->setFocus();
    return true;
}

void SearchDashboard::clearQuery()
{
    m_searchBar->clear();
    m_userEditedQuery = false;
}

bool SearchDashboard::hasUserEditedQuery() const
{
    return m_userEditedQuery && !m_searchBar->text().trimmed().isEmpty();
}

QString SearchDashboard::currentQueryText() const
{
    return m_searchBar->text();
}

void SearchDashboard::onSearchTriggered()
{
    dispatchSearch(selectedScope(), true);
}

void SearchDashboard::dispatchSearch(const QueryScope &scope, bool ordinary)
{
    const QString query = m_searchBar->text().trimmed();
    if (query.isEmpty())
        return;

    m_userEditedQuery = false;
    m_history.removeAll(query);
    m_history.prepend(query);
    while (m_history.count() > 50)
        m_history.removeLast();
    m_completer->setModel(new QStringListModel(m_history, m_completer));

    emit searchScopedRequested(query, scope);
    if (ordinary) {
        emit searchRequested(query);
        clearTemporaryScopes();
    }
}

void SearchDashboard::setAvailableScopes(const QList<QPair<QString, ProviderClassification>> &sources)
{
    m_availableSources = sources;
    if (m_scopeLayout) {
        while (QLayoutItem *item = m_scopeLayout->takeAt(0)) {
            delete item->widget();
            delete item;
        }
    }
    m_scopeButtons.clear();
    m_selectedScopeFacets.clear();

    QMap<QString, int> facetCounts;
    QMap<QString, QString> facetLabels = m_pinnedScopes;
    for (auto it = m_pinnedScopes.cbegin(); it != m_pinnedScopes.cend(); ++it)
        facetCounts.insert(it.key(), 0);
    for (const auto &source : sources) {
        for (const QString &facet : source.second.facets) {
            facetCounts[facet] = facetCounts.value(facet, 0) + 1;
            if (facetCounts.value(facet) == 1)
                facetLabels.insert(facet, source.second.label(facet));
        }
    }

    QWidget *previousControl = m_clearScope;
    for (auto it = facetCounts.cbegin(); it != facetCounts.cend(); ++it) {
        const QString &key = it.key();
        const int count = it.value();
        const QString labelText = facetLabels.value(key, key);
        auto *pair = new QWidget(m_scopeWidget);
        auto *row = new QHBoxLayout(pair);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(0);

        auto *button = new ScopeButton(pair);
        button->setObjectName(QStringLiteral("scopeTag_") + key);
        button->setPinned(m_pinnedScopes.contains(key), labelText, count);
        button->setChecked(m_pinnedScopes.contains(key));
        connect(button, &QToolButton::toggled, this, [this, key](bool checked) {
            if (checked)
                m_selectedScopeFacets.insert(key);
            else
                m_selectedScopeFacets.remove(key);
            updateScopePreview();
        });
        connect(button->pinAction, &QAction::triggered, this, [this, button, key, labelText, count] {
            const bool pinned = !m_pinnedScopes.contains(key);
            if (pinned) {
                m_pinnedScopes.insert(key, labelText);
                m_selectedScopeFacets.remove(key);
            } else {
                m_pinnedScopes.remove(key);
                m_selectedScopeFacets.insert(key);
            }
            button->setPinned(pinned, labelText, count);
            const QSignalBlocker block(button);
            button->setChecked(true);
            updateScopePreview();
        });
        row->addWidget(button);
        m_scopeButtons.insert(key, button);

        auto *search = new QToolButton(pair);
        search->setObjectName(QStringLiteral("scopeSearch_") + key);
        search->setAutoRaise(true);
        search->setFocusPolicy(Qt::StrongFocus);
        search->setIconSize(QSize(16, 16));
        search->setIcon(QIcon::fromTheme(QStringLiteral("edit-find")));
        if (search->icon().isNull()) {
            search->setToolButtonStyle(Qt::ToolButtonTextOnly);
            search->setText(QStringLiteral("🔍"));
        }
        search->setAccessibleName(i18n("Search only %1", labelText));
        search->setToolTip(search->accessibleName());
        connect(search, &QToolButton::clicked, this, [this, key] {
            dispatchSearch(QueryScope::only(sourceIdsForFacets({key})), false);
        });
        row->addWidget(search);
        m_scopeLayout->addWidget(pair);
        setTabOrder(previousControl, button);
        setTabOrder(button, search);
        previousControl = search;
    }
    if (m_scopeWidget)
        m_scopeWidget->setVisible(!m_scopeButtons.isEmpty());
    updateScopePreview();
}

QueryScope SearchDashboard::selectedScope() const
{
    if (m_selectedScopeFacets.isEmpty() && m_pinnedScopes.isEmpty())
        return QueryScope::all();
    return QueryScope::only(selectedSourceIds());
}

QSet<QString> SearchDashboard::selectedSourceIds() const
{
    QSet<QString> facets = m_selectedScopeFacets;
    for (auto it = m_pinnedScopes.cbegin(); it != m_pinnedScopes.cend(); ++it)
        facets.insert(it.key());
    return sourceIdsForFacets(facets);
}

QSet<QString> SearchDashboard::sourceIdsForFacets(const QSet<QString> &facets) const
{
    QSet<QString> ids;
    for (const auto &source : m_availableSources) {
        for (const QString &facet : facets) {
            if (source.second.facets.contains(facet)) {
                ids.insert(source.first);
                break;
            }
        }
    }
    return ids;
}

void SearchDashboard::clearScopeSelection()
{
    m_pinnedScopes.clear();
    setAvailableScopes(m_availableSources);
}

void SearchDashboard::clearTemporaryScopes()
{
    for (const QString &facet : std::as_const(m_selectedScopeFacets)) {
        if (auto *button = m_scopeButtons.value(facet)) {
            const QSignalBlocker block(button);
            button->setChecked(false);
        }
    }
    m_selectedScopeFacets.clear();
    updateScopePreview();
}

void SearchDashboard::updateScopePreview()
{
    if (!m_scopePreview || !m_clearScope)
        return;
    const int total = m_availableSources.size();
    if (m_selectedScopeFacets.isEmpty() && m_pinnedScopes.isEmpty()) {
        m_scopePreview->setText(i18n("Scope: all %1 enabled sources (default)", total));
        m_clearScope->setVisible(false);
        return;
    }
    const int selected = selectedSourceIds().size();
    m_scopePreview->setText(i18n("Scope: %1 of %2 enabled sources", selected, total));
    m_clearScope->setVisible(true);
}

void SearchDashboard::setRecentActivity(RecentActivity *activity)
{
    if (m_recent)
        m_recent->disconnect(this);
    m_recent = activity;
    if (activity) {
        connect(activity, &RecentActivity::changed, this, &SearchDashboard::refreshRecent);
        connect(activity, &QObject::destroyed, this, &SearchDashboard::refreshRecent);
    }
    refreshRecent();
}
void SearchDashboard::refreshRecent()
{
    const auto *current = m_recentList->currentItem();
    const QString selected = current ? current->data(Qt::UserRole).value<RecentItem>().key : QString();
    m_recentList->clear();
    m_recentSection->setVisible(!m_recent || m_recent->shown());
    if (m_recent) {
        const auto filter = activityFilter();
        int count = 0;
        for (const auto &entry : m_recent->items()) {
            if (filter == ActivityFilter::Searches && entry.kind != RecentItem::Kind::Search)
                continue;
            if (filter == ActivityFilter::Viewed && entry.kind != RecentItem::Kind::Viewed)
                continue;
            if (filter == ActivityFilter::Captured && entry.kind != RecentItem::Kind::Captured)
                continue;

            if (++count > 10)
                break;

            QString itemText;
            if (entry.kind == RecentItem::Kind::Search) {
                QString timesDetail;
                if (entry.count > 1) {
                    QStringList dates;
                    for (const auto &dt : entry.timestamps) {
                        dates.append(dt.toLocalTime().toString(QStringLiteral("MMM d HH:mm")));
                    }
                    timesDetail = QStringLiteral("searched %1 times · %2").arg(QString::number(entry.count), dates.join(QStringLiteral(", ")));
                } else {
                    timesDetail = QStringLiteral("searched · %1").arg(entry.timestamp.toLocalTime().toString(QStringLiteral("MMM d HH:mm")));
                }
                if (entry.clipboard) {
                    timesDetail += QStringLiteral(" · Clipboard");
                }
                itemText = QStringLiteral("%1\nSearched query · %2").arg(entry.title, timesDetail);
            } else if (entry.kind == RecentItem::Kind::Viewed) {
                itemText = QStringLiteral("%1\nViewed result · %2 · %3")
                               .arg(entry.title, entry.source, entry.timestamp.toLocalTime().toString(QStringLiteral("MMM d HH:mm")));
            } else {
                itemText = QStringLiteral("%1\nCaptured clipboard · %2")
                               .arg(entry.title, entry.timestamp.toLocalTime().toString(QStringLiteral("MMM d HH:mm")));
            }

            auto *item = new QListWidgetItem(itemText, m_recentList);
            item->setData(Qt::UserRole, QVariant::fromValue(entry));
            if (!entry.snippet.isEmpty()) {
                item->setToolTip(QStringLiteral("<p>%1</p>").arg(entry.snippet.toHtmlEscaped()));
            }
            if (entry.key == selected)
                m_recentList->setCurrentItem(item);
        }
    }
    if (m_recentList->currentRow() < 0 && m_recentList->count())
        m_recentList->setCurrentRow(0);
    const bool empty = m_recentList->count() == 0;
    m_recentEmpty->setVisible(empty);
    m_recentList->setVisible(!empty);
    m_removeRecent->setEnabled(!empty);
    m_clearRecent->setEnabled(!empty);
    findChild<QPushButton *>(QStringLiteral("openRecentItem"))->setEnabled(!empty);
}

SearchDashboard::ActivityFilter SearchDashboard::activityFilter() const
{
    if (!m_filterCombo)
        return ActivityFilter::Searches;
    return static_cast<ActivityFilter>(m_filterCombo->currentData().toInt());
}

void SearchDashboard::setActivityFilter(ActivityFilter filter)
{
    if (m_filterCombo) {
        const int index = m_filterCombo->findData(int(filter));
        if (index >= 0 && index != m_filterCombo->currentIndex()) {
            m_filterCombo->setCurrentIndex(index);
        }
    }
}

void SearchDashboard::focusQuery()
{
    m_searchBar->selectAll();
    m_searchBar->setFocus();
}
