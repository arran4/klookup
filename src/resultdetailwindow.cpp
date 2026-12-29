// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "resultdetailwindow.h"
#include "languagepreferences.h"
#include "mangabakaexperimentalmodel.h"
#include "mangabakaexperimentalwidget.h"
#include "appicon.h"
#include "sourcelink.h"

#include <KLocalizedString>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

ResultDetailWindow::ResultDetailWindow(const SearchResult &result,
                                       const QString &providerName,
                                       const ResultMetadata &metadata,
                                       const ResultContent &content,
                                       QWidget *parent)
    : QMainWindow(parent)
    , m_result(result)
    , m_providerName(providerName)
    , m_metadata(metadata)
    , m_content(content)
{
    setAttribute(Qt::WA_DeleteOnClose, true);
    setAttribute(Qt::WA_QuitOnClose, false);
    setWindowIcon(applicationIcon());
    setWindowTitle(QStringLiteral("%1 - Details - KLookup").arg(result.title.isEmpty() ? QStringLiteral("Result") : result.title));
    resize(650, 500);

    setupUi(providerName, metadata, content);

    auto *closeShortcut = new QShortcut(QKeySequence::Close, this);
    connect(closeShortcut, &QShortcut::activated, this, &QWidget::close);
    auto *closeWindowShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_W), this);
    connect(closeWindowShortcut, &QShortcut::activated, this, &QWidget::close);
    auto *escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escShortcut, &QShortcut::activated, this, &QWidget::close);
}

ResultDetailWindow::ResultDetailWindow(const SearchResult &result,
                                       const QString &providerName,
                                       const ResultMetadata &metadata,
                                       const QString &contentHtml,
                                       QWidget *parent)
    : ResultDetailWindow(result, providerName, metadata,
                         ResultContent{contentHtml, ResultContent::Format::LimitedHtml}, parent)
{
}

SearchResult ResultDetailWindow::result() const
{
    return m_result;
}

QString ResultDetailWindow::providerName() const
{
    return m_providerName;
}

ResultMetadata ResultDetailWindow::metadata() const
{
    return m_metadata;
}

ResultContent ResultDetailWindow::content() const
{
    return m_content;
}

void ResultDetailWindow::closeEvent(QCloseEvent *event)
{
    emit windowClosing(this);
    QMainWindow::closeEvent(event);
}

void ResultDetailWindow::setupUi(const QString &providerName, const ResultMetadata &metadata, const ResultContent &content)
{
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    m_summaryStack = new QStackedWidget(central);
    m_summaryStack->setObjectName(QStringLiteral("detailWindowSummaryStack"));
    m_summaryStack->setMinimumHeight(60);

    // Description / content view
    m_detailsView = new QTextBrowser(m_summaryStack);
    m_detailsView->setObjectName(QStringLiteral("detailsView"));
    m_detailsView->setMinimumHeight(60);
    m_detailsView->setOpenExternalLinks(false);
    m_detailsView->setOpenLinks(false);
    m_detailsView->document()->setResourceProvider([](const QUrl &) { return QVariant(QByteArray()); });
    connect(m_detailsView, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme() == QLatin1String("klookup") && url.host() == QLatin1String("more-titles")) {
            const auto titles = Languages::fromData(m_result.additionalData.value(QStringLiteral("localizedTitles")));
            if (!titles.isEmpty())
                Languages::showAllTitles(titles, this);
            return;
        }
        const auto safe = Metadata::safeWebUrl(url.toString(QUrl::FullyEncoded));
        if (!safe.isEmpty()) {
            QDesktopServices::openUrl(safe);
        }
    });

    m_summaryStack->addWidget(m_detailsView);
    m_experimentalView = new MangaBakaExperimentalWidget(m_summaryStack);
    m_summaryStack->addWidget(m_experimentalView);

    if (MangaBakaExperimentalModel::isExperimentalResult({}, m_result)) {
        m_experimentalView->setResult(m_result, metadata, content, providerName);
        m_summaryStack->setCurrentWidget(m_experimentalView);
    } else {
        m_detailsView->setHtml(Content::renderResultHtml(m_result, content, providerName) + Metadata::renderMetadataHtml(metadata));
        m_summaryStack->setCurrentWidget(m_detailsView);
    }
    layout->addWidget(m_summaryStack, 1);

    // Source link and bottom action buttons
    auto *bottomLayout = new QHBoxLayout;
    m_sourceLink = new SourceLink(central);
    m_sourceLink->setResult(m_result);
    bottomLayout->addWidget(m_sourceLink);
    bottomLayout->addStretch();

    const auto rawSources = Content::extractRawSources(m_result, metadata);
    if (!rawSources.isEmpty()) {
        auto *rawButton = new QPushButton(i18n("Raw Data…"), central);
        rawButton->setObjectName(QStringLiteral("detailRawDataButton"));
        rawButton->setFlat(true);
        if (rawSources.size() == 1) {
            connect(rawButton, &QPushButton::clicked, this, [this, src = rawSources.first()] {
                Content::showRawSourceDialog(src, this, m_result.title);
            });
        } else {
            auto *rawMenu = new QMenu(rawButton);
            rawMenu->setObjectName(QStringLiteral("detailRawDataMenu"));
            for (const auto &src : rawSources) {
                auto *act = rawMenu->addAction(src.label);
                act->setObjectName(QStringLiteral("detailRawSource-") + src.id);
                connect(act, &QAction::triggered, this, [this, src] { Content::showRawSourceDialog(src, this, m_result.title); });
            }
            rawButton->setMenu(rawMenu);
        }
        bottomLayout->addWidget(rawButton);
    }

    auto *closeButton = new QPushButton(QStringLiteral("Close"), central);
    connect(closeButton, &QPushButton::clicked, this, &QWidget::close);
    bottomLayout->addWidget(closeButton);

    layout->addLayout(bottomLayout);
    setCentralWidget(central);
}
