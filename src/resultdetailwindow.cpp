// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "resultdetailwindow.h"
#include "appicon.h"
#include "languagepreferences.h"
#include "presentationpolicy.h"
#include "providerpresentationwidget.h"
#include "sourcelink.h"

#include <KLocalizedString>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QMenu>
#include <QPushButton>
#include <QShortcut>
#include <QTextBrowser>
#include <QVBoxLayout>

ResultDetailWindow::ResultDetailWindow(const SearchResult &result,
                                       const QString &providerName,
                                       const ResultMetadata &metadata,
                                       const ResultContent &content,
                                       QWidget *parent,
                                       const QString &providerId,
                                       std::optional<bool> initialUseQml)
    : QMainWindow(parent)
    , m_result(result)
    , m_providerName(providerName)
    , m_providerId(providerId)
    , m_metadata(metadata)
    , m_content(content)
    , m_sessionUseQml(initialUseQml)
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

void ResultDetailWindow::applyPresentation()
{
    const auto *spec = PresentationRegistry::findForResult(m_providerId, m_result);
    const QString effectiveProviderId = m_providerId.isEmpty() && spec ? spec->providerId : m_providerId;
    const bool useQml = spec && PresentationPolicy::effectiveUseQml(effectiveProviderId, spec->tier, m_sessionUseQml);
    m_presentationView->setResult(effectiveProviderId, m_result, m_metadata, m_content, m_providerName, useQml);

    const bool canSwitch = PresentationPolicy::isQmlCompiledIn() && spec != nullptr;
    m_presentationSwitchButton->setVisible(canSwitch);
    if (canSwitch) {
        m_presentationSwitchButton->setText(useQml ? i18n("Generic view") : i18n("Rich QML view"));
    }
}

void ResultDetailWindow::setupUi(const QString &providerName, const ResultMetadata &metadata, const ResultContent &content)
{
    Q_UNUSED(providerName);
    Q_UNUSED(content);
    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    m_presentationView = new ProviderPresentationWidget(central);
    m_presentationView->setObjectName(QStringLiteral("detailWindowSummaryStack"));
    m_presentationView->fallbackBrowser()->setObjectName(QStringLiteral("detailsView"));
    connect(m_presentationView, &ProviderPresentationWidget::linkActivated, this, [this](const QUrl &url) {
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
    layout->addWidget(m_presentationView, 1);

    // Source link and bottom action buttons
    auto *bottomLayout = new QHBoxLayout;
    m_sourceLink = new SourceLink(central);
    m_sourceLink->setResult(m_result);
    bottomLayout->addWidget(m_sourceLink);
    bottomLayout->addStretch();

    m_presentationSwitchButton = new QPushButton(central);
    m_presentationSwitchButton->setObjectName(QStringLiteral("presentationSwitchButton"));
    m_presentationSwitchButton->setFlat(true);
    m_presentationSwitchButton->hide();
    connect(m_presentationSwitchButton, &QPushButton::clicked, this, [this] {
        const auto *spec = PresentationRegistry::findForResult(m_providerId, m_result);
        if (!spec)
            return;
        const QString effectiveProviderId = m_providerId.isEmpty() ? spec->providerId : m_providerId;
        const bool currentlyQml = PresentationPolicy::effectiveUseQml(effectiveProviderId, spec->tier, m_sessionUseQml);
        m_sessionUseQml = !currentlyQml;
        applyPresentation();
    });
    bottomLayout->addWidget(m_presentationSwitchButton);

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

    applyPresentation();
}
