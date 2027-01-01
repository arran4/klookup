// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "providerpresentationwidget.h"
#include "mangabakaexperimentalwidget.h"
#include <KLocalizedString>
#include <QEvent>
#include <QTextBrowser>
#ifdef KLOOKUP_HAS_QML_MANGABAKA
#include <QQmlContext>
#include <QQmlError>
#include <QQuickWidget>
#endif

ProviderPresentationWidget::ProviderPresentationWidget(QWidget *parent)
    : QStackedWidget(parent)
    , m_structuredModel(new StructuredPresentationModel(this))
    , m_mangaBakaWidget(new MangaBakaExperimentalWidget(this))
    , m_fallbackBrowser(new QTextBrowser(this))
{
    setObjectName(QStringLiteral("providerPresentationHost"));

    m_fallbackBrowser->setObjectName(QStringLiteral("providerFallbackView"));
    m_fallbackBrowser->setOpenExternalLinks(false);
    m_fallbackBrowser->setOpenLinks(false);
    m_fallbackBrowser->document()->setResourceProvider([](const QUrl &) { return QVariant(QByteArray()); });
    connect(m_fallbackBrowser, &QTextBrowser::anchorClicked, this, &ProviderPresentationWidget::linkActivated);
    addWidget(m_fallbackBrowser);

    addWidget(m_mangaBakaWidget);

#ifdef KLOOKUP_HAS_QML_MANGABAKA
    m_structuredQuickWidget = new QQuickWidget(this);
    m_structuredQuickWidget->setObjectName(QStringLiteral("structuredPresentationQuickView"));
    m_structuredQuickWidget->setResizeMode(QQuickWidget::SizeRootObjectToView);
    m_structuredQuickWidget->rootContext()->setContextProperty(QStringLiteral("presentationModel"), m_structuredModel);
    addWidget(m_structuredQuickWidget);
#endif

    setCurrentWidget(m_fallbackBrowser);
}

bool ProviderPresentationWidget::isUsingQml() const
{
    if (m_activeKind == ActiveKind::MangaBakaQml)
        return m_mangaBakaWidget && m_mangaBakaWidget->isUsingQml();
#ifdef KLOOKUP_HAS_QML_MANGABAKA
    if (m_activeKind == ActiveKind::StructuredQml)
        return m_structuredQuickWidget && currentWidget() == m_structuredQuickWidget;
#endif
    return false;
}

void ProviderPresentationWidget::changeEvent(QEvent *event)
{
    QStackedWidget::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange ||
                  event->type() == QEvent::StyleChange)) {
        if (m_structuredModel)
            m_structuredModel->setPalette(palette());
        if (m_mangaBakaWidget)
            m_mangaBakaWidget->setPalette(palette());
    }
}

void ProviderPresentationWidget::showGenericFallback(const SearchResult &result,
                                                     const ResultMetadata &metadata,
                                                     const ResultContent &content,
                                                     const QString &providerName,
                                                     const QString &notice)
{
    QString html = Content::renderResultHtml(result, content, providerName) + Metadata::renderMetadataHtml(metadata);
    if (!notice.isEmpty())
        html += QStringLiteral("<p><small><i>%1</i></small></p>").arg(notice.toHtmlEscaped());
    m_fallbackBrowser->setHtml(html);
    m_activeKind = ActiveKind::Generic;
    setCurrentWidget(m_fallbackBrowser);
}

bool ProviderPresentationWidget::loadStructuredQml(const QString &qmlResource)
{
#ifdef KLOOKUP_HAS_QML_MANGABAKA
    if (!m_structuredQuickWidget || !qmlResource.startsWith(QLatin1String("qrc:/klookup/qml/"))) {
        m_qmlErrors = {i18n("Refused non-host QML presentation resource.")};
        return false;
    }
    if (m_loadedResource != qmlResource || m_structuredQuickWidget->status() == QQuickWidget::Null) {
        m_qmlErrors.clear();
        m_loadedResource = qmlResource;
        m_structuredQuickWidget->setSource(QUrl(qmlResource));
    }
    if (m_structuredQuickWidget->status() == QQuickWidget::Error || !m_structuredQuickWidget->errors().isEmpty()) {
        m_qmlErrors.clear();
        for (const QQmlError &err : m_structuredQuickWidget->errors())
            m_qmlErrors.append(err.toString());
        if (m_qmlErrors.isEmpty())
            m_qmlErrors.append(i18n("Failed to initialize host-controlled QML presentation."));
        return false;
    }
    return true;
#else
    Q_UNUSED(qmlResource);
    m_qmlErrors = {i18n("Qt Quick QML support was disabled at build time.")};
    return false;
#endif
}

void ProviderPresentationWidget::setResult(const QString &providerId,
                                           const SearchResult &result,
                                           const ResultMetadata &metadata,
                                           const ResultContent &content,
                                           const QString &providerName,
                                           bool useQml)
{
    m_qmlErrors.clear();
    const ProviderPresentationSpec *spec = PresentationRegistry::findForResult(providerId, result);
    if (!spec || !useQml) {
        m_structuredModel->abortArtworkIfDifferentResult(providerId, result.id);
        if (m_mangaBakaWidget)
            m_mangaBakaWidget->model()->abortArtworkIfDifferentResult(result.id);
        showGenericFallback(result, metadata, content, providerName);
        return;
    }

    if (spec->usesDedicatedMangaBakaHost) {
        m_structuredModel->abortArtworkIfDifferentResult(providerId, result.id);
        m_mangaBakaWidget->setPalette(palette());
        m_mangaBakaWidget->setResult(result, metadata, content, providerName);
        if (m_mangaBakaWidget->isUsingQml()) {
            m_activeKind = ActiveKind::MangaBakaQml;
            setCurrentWidget(m_mangaBakaWidget);
        } else {
            // Keep MangaBaka widget active when QML is OFF so fallback test hooks still find it
            m_activeKind = ActiveKind::Generic;
            setCurrentWidget(m_mangaBakaWidget);
        }
        return;
    }

    if (m_mangaBakaWidget)
        m_mangaBakaWidget->model()->abortArtworkIfDifferentResult(result.id);
    m_structuredModel->setPalette(palette());
    QVariantMap mapped;
    if (spec->mapper)
        mapped = spec->mapper(result, metadata, content, providerName);
    m_structuredModel->setData(providerId, result, metadata, content, providerName, mapped);

    if (loadStructuredQml(spec->qmlResource)) {
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        m_activeKind = ActiveKind::StructuredQml;
        setCurrentWidget(m_structuredQuickWidget);
#endif
    } else {
        showGenericFallback(result, metadata, content, providerName,
                            i18n("Custom QML presentation unavailable; showing generic view."));
    }
}

void ProviderPresentationWidget::clear()
{
    m_structuredModel->clear();
    m_mangaBakaWidget->clear();
    m_fallbackBrowser->clear();
    m_activeKind = ActiveKind::Generic;
    setCurrentWidget(m_fallbackBrowser);
}
