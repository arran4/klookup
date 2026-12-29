// SPDX-FileCopyrightText: 2026 KLookup contributors
//
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RESULTDETAILWINDOW_H
#define RESULTDETAILWINDOW_H

#include "resultcontent.h"
#include "resultmetadata.h"
#include "searchprovider.h"
#include <QMainWindow>

class QLabel;
class QTextBrowser;
class SourceLink;
class QStackedWidget;
class MangaBakaExperimentalWidget;

class ResultDetailWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ResultDetailWindow(const SearchResult &result,
                                const QString &providerName = QString(),
                                const ResultMetadata &metadata = ResultMetadata(),
                                const ResultContent &content = ResultContent(),
                                QWidget *parent = nullptr);
    explicit ResultDetailWindow(const SearchResult &result,
                                const QString &providerName,
                                const ResultMetadata &metadata,
                                const QString &contentHtml,
                                QWidget *parent = nullptr);
    ~ResultDetailWindow() override = default;

    SearchResult result() const;
    QString providerName() const;
    ResultMetadata metadata() const;
    ResultContent content() const;

signals:
    void windowClosing(ResultDetailWindow *window);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void setupUi(const QString &providerName, const ResultMetadata &metadata, const ResultContent &content);

    SearchResult m_result;
    QString m_providerName;
    ResultMetadata m_metadata;
    ResultContent m_content;
    QStackedWidget *m_summaryStack = nullptr;
    QTextBrowser *m_detailsView = nullptr;
    MangaBakaExperimentalWidget *m_experimentalView = nullptr;
    SourceLink *m_sourceLink = nullptr;
};

#endif // RESULTDETAILWINDOW_H
