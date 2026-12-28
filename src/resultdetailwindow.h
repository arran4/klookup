// SPDX-FileCopyrightText: 2026 KLookup contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RESULTDETAILWINDOW_H
#define RESULTDETAILWINDOW_H

#include "resultcontent.h"
#include "resultmetadata.h"
#include "searchprovider.h"
#include <QMainWindow>
#include <optional>

class QLabel;
class QPushButton;
class QTextBrowser;
class SourceLink;
class QStackedWidget;
class ProviderPresentationWidget;

class ResultDetailWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ResultDetailWindow(const SearchResult &result,
                                const QString &providerName = QString(),
                                const ResultMetadata &metadata = ResultMetadata(),
                                const ResultContent &content = ResultContent(),
                                QWidget *parent = nullptr,
                                const QString &providerId = QString(),
                                std::optional<bool> initialUseQml = std::nullopt);
    explicit ResultDetailWindow(const SearchResult &result,
                                const QString &providerName,
                                const ResultMetadata &metadata,
                                const QString &contentHtml,
                                QWidget *parent = nullptr);
    ~ResultDetailWindow() override = default;

    SearchResult result() const;
    QString providerName() const;
    QString providerId() const { return m_providerId; }
    ResultMetadata metadata() const;
    ResultContent content() const;

signals:
    void windowClosing(ResultDetailWindow *window);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void setupUi(const QString &providerName, const ResultMetadata &metadata, const ResultContent &content);
    void applyPresentation();

    SearchResult m_result;
    QString m_providerName;
    QString m_providerId;
    ResultMetadata m_metadata;
    ResultContent m_content;
    std::optional<bool> m_sessionUseQml;
    ProviderPresentationWidget *m_presentationView = nullptr;
    QPushButton *m_presentationSwitchButton = nullptr;
    SourceLink *m_sourceLink = nullptr;
};

#endif // RESULTDETAILWINDOW_H
