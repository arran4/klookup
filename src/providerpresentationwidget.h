// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PROVIDERPRESENTATIONWIDGET_H
#define PROVIDERPRESENTATIONWIDGET_H

#include "presentationpolicy.h"
#include "resultcontent.h"
#include "resultmetadata.h"
#include "searchprovider.h"
#include "structuredpresentationmodel.h"
#include <QStackedWidget>

class MangaBakaExperimentalWidget;
class QQuickWidget;
class QTextBrowser;

class ProviderPresentationWidget : public QStackedWidget
{
    Q_OBJECT
public:
    enum class ActiveKind {
        Generic,
        MangaBakaQml,
        StructuredQml,
    };

    explicit ProviderPresentationWidget(QWidget *parent = nullptr);

    void setResult(const QString &providerId,
                   const SearchResult &result,
                   const ResultMetadata &metadata = {},
                   const ResultContent &content = {},
                   const QString &providerName = {},
                   bool useQml = true);
    void clear();

    bool isUsingQml() const;
    ActiveKind activeKind() const { return m_activeKind; }
    QStringList qmlErrors() const { return m_qmlErrors; }
    StructuredPresentationModel *structuredModel() const { return m_structuredModel; }
    MangaBakaExperimentalWidget *mangaBakaWidget() const { return m_mangaBakaWidget; }
    QTextBrowser *fallbackBrowser() const { return m_fallbackBrowser; }

signals:
    void linkActivated(const QUrl &url);

protected:
    void changeEvent(QEvent *event) override;

private:
    bool loadStructuredQml(const QString &qmlResource);
    void showGenericFallback(const SearchResult &result,
                             const ResultMetadata &metadata,
                             const ResultContent &content,
                             const QString &providerName,
                             const QString &notice = {});

    StructuredPresentationModel *m_structuredModel = nullptr;
    MangaBakaExperimentalWidget *m_mangaBakaWidget = nullptr;
    QQuickWidget *m_structuredQuickWidget = nullptr;
    QTextBrowser *m_fallbackBrowser = nullptr;
    QString m_loadedResource;
    QStringList m_qmlErrors;
    ActiveKind m_activeKind = ActiveKind::Generic;
};

#endif // PROVIDERPRESENTATIONWIDGET_H
