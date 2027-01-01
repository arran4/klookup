// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef STRUCTUREDPRESENTATIONMODEL_H
#define STRUCTUREDPRESENTATIONMODEL_H

#include "resultcontent.h"
#include "resultmetadata.h"
#include "searchprovider.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPalette>
#include <QPointer>
#include <QVariantList>
#include <QVariantMap>

class StructuredPresentationModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString providerId READ providerId NOTIFY dataChanged)
    Q_PROPERTY(QString providerName READ providerName NOTIFY dataChanged)
    Q_PROPERTY(QString title READ title NOTIFY dataChanged)
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY dataChanged)
    Q_PROPERTY(QString description READ description NOTIFY dataChanged)
    Q_PROPERTY(QString canonicalUrl READ canonicalUrl NOTIFY dataChanged)
    Q_PROPERTY(QVariantMap viewData READ viewData NOTIFY dataChanged)
    Q_PROPERTY(QVariantList externalLinks READ externalLinks NOTIFY dataChanged)
    Q_PROPERTY(QString attribution READ attribution NOTIFY dataChanged)
    Q_PROPERTY(bool hasRawSources READ hasRawSources NOTIFY dataChanged)

    Q_PROPERTY(QString artworkUrl READ artworkUrl NOTIFY artworkChanged)
    Q_PROPERTY(QString artworkState READ artworkState NOTIFY artworkChanged)
    Q_PROPERTY(QString artworkSource READ artworkSource NOTIFY artworkChanged)
    Q_PROPERTY(QString artworkError READ artworkError NOTIFY artworkChanged)

    Q_PROPERTY(QString colorWindow READ colorWindow NOTIFY themeChanged)
    Q_PROPERTY(QString colorBase READ colorBase NOTIFY themeChanged)
    Q_PROPERTY(QString colorAlternateBase READ colorAlternateBase NOTIFY themeChanged)
    Q_PROPERTY(QString colorText READ colorText NOTIFY themeChanged)
    Q_PROPERTY(QString colorMutedText READ colorMutedText NOTIFY themeChanged)
    Q_PROPERTY(QString colorButton READ colorButton NOTIFY themeChanged)
    Q_PROPERTY(QString colorButtonText READ colorButtonText NOTIFY themeChanged)
    Q_PROPERTY(QString colorHighlight READ colorHighlight NOTIFY themeChanged)
    Q_PROPERTY(QString colorHighlightedText READ colorHighlightedText NOTIFY themeChanged)
    Q_PROPERTY(QString colorLink READ colorLink NOTIFY themeChanged)
    Q_PROPERTY(QString colorMid READ colorMid NOTIFY themeChanged)

public:
    enum class ArtworkLoadPolicy {
        ClickToLoad,
        AutoLoad,
        Disabled,
    };

    explicit StructuredPresentationModel(QObject *parent = nullptr);
    ~StructuredPresentationModel() override;

    void setData(const QString &providerId,
                 const SearchResult &result,
                 const ResultMetadata &metadata,
                 const ResultContent &content,
                 const QString &providerName,
                 const QVariantMap &mappedViewData);
    void clear();
    void setPalette(const QPalette &palette);
    void setNetworkAccessManager(QNetworkAccessManager *nam);
    void abortArtworkIfDifferentResult(const QString &providerId, const QString &resultId);
    static ArtworkLoadPolicy effectiveArtworkPolicy(const QString &providerId);

    QString providerId() const { return m_providerId; }
    QString providerName() const { return m_providerName; }
    QString title() const { return m_title; }
    QString subtitle() const { return m_subtitle; }
    QString description() const { return m_description; }
    QString canonicalUrl() const { return m_canonicalUrl; }
    QVariantMap viewData() const { return m_viewData; }
    QVariantList externalLinks() const { return m_externalLinks; }
    QString attribution() const { return m_attribution; }
    bool hasRawSources() const { return !m_rawSources.isEmpty(); }

    QString artworkUrl() const { return m_artworkUrl; }
    QString artworkState() const { return m_artworkState; }
    QString artworkSource() const { return m_artworkSource; }
    QString artworkError() const { return m_artworkError; }

    QString colorWindow() const { return m_palette.color(QPalette::Window).name(); }
    QString colorBase() const { return m_palette.color(QPalette::Base).name(); }
    QString colorAlternateBase() const { return m_palette.color(QPalette::AlternateBase).name(); }
    QString colorText() const { return m_palette.color(QPalette::Text).name(); }
    QString colorMutedText() const { return m_palette.color(QPalette::PlaceholderText).name(); }
    QString colorButton() const { return m_palette.color(QPalette::Button).name(); }
    QString colorButtonText() const { return m_palette.color(QPalette::ButtonText).name(); }
    QString colorHighlight() const { return m_palette.color(QPalette::Highlight).name(); }
    QString colorHighlightedText() const { return m_palette.color(QPalette::HighlightedText).name(); }
    QString colorLink() const { return m_palette.color(QPalette::Link).name(); }
    QString colorMid() const { return m_palette.color(QPalette::Mid).name(); }

    Q_INVOKABLE void loadArtwork();
    Q_INVOKABLE void clearArtwork();
    Q_INVOKABLE void openCanonicalSource();
    Q_INVOKABLE void openSafeLink(const QString &url);
    Q_INVOKABLE void openRawData();
    Q_INVOKABLE bool setArtworkImageDataForTesting(const QByteArray &imageBytes);

    static QString metadataTextValue(const ResultMetadata &metadata, const QString &sectionLabel, const QString &childLabel);
    static QStringList metadataTextList(const ResultMetadata &metadata, const QString &sectionLabel, const QString &childLabel);
    static QVariantList metadataLinks(const ResultMetadata &metadata);

signals:
    void dataChanged();
    void artworkChanged();
    void themeChanged();

private:
    void abortArtworkReply();

    QString m_providerId;
    QString m_providerName;
    SearchResult m_result;
    ResultMetadata m_metadata;
    ResultContent m_content;
    QString m_title;
    QString m_subtitle;
    QString m_description;
    QString m_canonicalUrl;
    QVariantMap m_viewData;
    QVariantList m_externalLinks;
    QString m_attribution;
    QList<Content::RawSourceDescriptor> m_rawSources;

    QString m_artworkUrl;
    QString m_artworkState = QStringLiteral("none");
    QString m_artworkSource;
    QString m_artworkError;

    QPalette m_palette;
    QNetworkAccessManager *m_nam = nullptr;
    QPointer<QNetworkReply> m_artworkReply;
};

#endif // STRUCTUREDPRESENTATIONMODEL_H
