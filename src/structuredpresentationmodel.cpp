// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "structuredpresentationmodel.h"
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QBuffer>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QImage>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

namespace
{
constexpr int kMaxArtworkBytes = 4 * 1024 * 1024;
constexpr int kMaxArtworkDimension = 2048;
constexpr int kArtworkTimeoutMs = 15000;
} // namespace

StructuredPresentationModel::ArtworkLoadPolicy StructuredPresentationModel::effectiveArtworkPolicy(const QString &providerId)
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    auto parseGroup = [](const KConfigGroup &group, StructuredPresentationModel::ArtworkLoadPolicy fallback) {
        if (group.hasKey(QStringLiteral("ArtworkPolicy"))) {
            const QString mode = group.readEntry(QStringLiteral("ArtworkPolicy")).trimmed().toLower();
            if (mode == QLatin1String("never") || mode == QLatin1String("disabled"))
                return StructuredPresentationModel::ArtworkLoadPolicy::Disabled;
            if (mode == QLatin1String("always") || mode == QLatin1String("auto"))
                return StructuredPresentationModel::ArtworkLoadPolicy::AutoLoad;
            if (mode == QLatin1String("click"))
                return StructuredPresentationModel::ArtworkLoadPolicy::ClickToLoad;
        }
        if (group.hasKey(QStringLiteral("AutoLoadArtwork"))) {
            return group.readEntry(QStringLiteral("AutoLoadArtwork"), false)
                       ? StructuredPresentationModel::ArtworkLoadPolicy::AutoLoad
                       : StructuredPresentationModel::ArtworkLoadPolicy::ClickToLoad;
        }
        return fallback;
    };

    auto policy = parseGroup(KConfigGroup(config, QStringLiteral("DisplayPreferences")),
                             StructuredPresentationModel::ArtworkLoadPolicy::ClickToLoad);
    if (!providerId.isEmpty())
        policy = parseGroup(KConfigGroup(config, QStringLiteral("DisplayPreferences-") + providerId), policy);
    return policy;
}

StructuredPresentationModel::StructuredPresentationModel(QObject *parent)
    : QObject(parent)
    , m_palette(QGuiApplication::palette())
    , m_nam(new QNetworkAccessManager(this))
{
}

StructuredPresentationModel::~StructuredPresentationModel()
{
    abortArtworkReply();
}

void StructuredPresentationModel::setPalette(const QPalette &palette)
{
    m_palette = palette;
    emit themeChanged();
}

void StructuredPresentationModel::setNetworkAccessManager(QNetworkAccessManager *nam)
{
    if (nam && nam != m_nam) {
        const bool wasLoading = (m_artworkReply != nullptr) || (m_artworkState == QLatin1String("loading"));
        abortArtworkReply();
        m_nam = nam;
        if (wasLoading) {
            m_artworkState = m_artworkUrl.isEmpty() ? QStringLiteral("none") : QStringLiteral("hidden");
            emit artworkChanged();
        }
    }
}

void StructuredPresentationModel::abortArtworkReply()
{
    if (m_artworkReply) {
        QPointer<QNetworkReply> reply = m_artworkReply;
        m_artworkReply = nullptr;
        reply->disconnect(this);
        if (reply->isRunning())
            reply->abort();
        reply->deleteLater();
    }
}

void StructuredPresentationModel::abortArtworkIfDifferentResult(const QString &providerId, const QString &resultId)
{
    if (m_providerId == providerId && m_result.id == resultId)
        return;
    if (m_artworkReply) {
        abortArtworkReply();
        m_artworkState = m_artworkUrl.isEmpty() ? QStringLiteral("none") : QStringLiteral("hidden");
        emit artworkChanged();
    }
}

void StructuredPresentationModel::clear()
{
    abortArtworkReply();
    m_providerId.clear();
    m_providerName.clear();
    m_result = {};
    m_metadata = {};
    m_content = {};
    m_title.clear();
    m_subtitle.clear();
    m_description.clear();
    m_canonicalUrl.clear();
    m_viewData.clear();
    m_externalLinks.clear();
    m_attribution.clear();
    m_rawSources.clear();
    m_artworkUrl.clear();
    m_artworkState = QStringLiteral("none");
    m_artworkSource.clear();
    m_artworkError.clear();
    emit dataChanged();
    emit artworkChanged();
}

void StructuredPresentationModel::setData(const QString &providerId,
                                          const SearchResult &result,
                                          const ResultMetadata &metadata,
                                          const ResultContent &content,
                                          const QString &providerName,
                                          const QVariantMap &mappedViewData)
{
    const QUrl safeArt = Metadata::safeWebUrl(mappedViewData.value(QStringLiteral("artworkUrl")).toString());
    const QString newArtworkUrl = (safeArt.scheme() == QLatin1String("https")) ? safeArt.toString() : QString();
    const bool sameTarget = !m_providerId.isEmpty() && m_providerId == providerId &&
                            !m_result.id.isEmpty() && m_result.id == result.id &&
                            !newArtworkUrl.isEmpty() && m_artworkUrl == newArtworkUrl;
    const ArtworkLoadPolicy policy = effectiveArtworkPolicy(providerId);

    m_providerId = providerId;
    m_providerName = providerName;
    m_result = result;
    m_metadata = metadata;
    m_content = content;
    m_viewData = mappedViewData;
    m_rawSources = Content::extractRawSources(result, metadata);

    m_title = mappedViewData.value(QStringLiteral("title"), result.title).toString();
    m_subtitle = mappedViewData.value(QStringLiteral("subtitle")).toString();
    m_description = mappedViewData.value(QStringLiteral("description"),
                                         !content.description.isEmpty() ? content.description : result.description)
                        .toString();
    const QUrl safeCan = Metadata::safeWebUrl(mappedViewData.value(QStringLiteral("canonicalUrl"), result.url).toString());
    m_canonicalUrl = safeCan.toString();

    m_externalLinks.clear();
    const QVariantList rawLinks = mappedViewData.value(QStringLiteral("externalLinks")).toList();
    for (const QVariant &lv : rawLinks) {
        const QVariantMap lm = lv.toMap();
        const QUrl safe = Metadata::safeWebUrl(lm.value(QStringLiteral("url")).toString());
        if (safe.isEmpty())
            continue;
        QVariantMap clean;
        clean.insert(QStringLiteral("label"), lm.value(QStringLiteral("label"), safe.host()).toString());
        clean.insert(QStringLiteral("url"), safe.toString());
        const QString lang = lm.value(QStringLiteral("language")).toString();
        if (!lang.isEmpty())
            clean.insert(QStringLiteral("language"), lang);
        m_externalLinks.append(clean);
    }

    m_attribution = mappedViewData.value(QStringLiteral("attribution")).toString();
    if (m_attribution.isEmpty() && !metadata.attribution.isEmpty())
        m_attribution = metadata.attribution.join(QStringLiteral(" · "));

    bool shouldAutoLoad = false;
    if (policy == ArtworkLoadPolicy::Disabled) {
        abortArtworkReply();
        m_artworkUrl = newArtworkUrl;
        m_artworkSource.clear();
        m_artworkError.clear();
        m_artworkState = QStringLiteral("none");
    } else if (sameTarget) {
        // Preserve loaded, in-flight loading, or error artwork state for an unchanged result
        // so toggling Generic <-> QML never triggers redundant downloads or cancels active fetches.
        if (m_artworkState == QLatin1String("none"))
            m_artworkState = QStringLiteral("hidden");
        if (m_artworkState == QLatin1String("hidden") && policy == ArtworkLoadPolicy::AutoLoad)
            shouldAutoLoad = true;
    } else {
        abortArtworkReply();
        m_artworkUrl = newArtworkUrl;
        m_artworkSource.clear();
        m_artworkError.clear();
        m_artworkState = m_artworkUrl.isEmpty() ? QStringLiteral("none") : QStringLiteral("hidden");
        if (!m_artworkUrl.isEmpty() && policy == ArtworkLoadPolicy::AutoLoad)
            shouldAutoLoad = true;
    }

    emit dataChanged();
    emit artworkChanged();

    if (shouldAutoLoad)
        loadArtwork();
}

void StructuredPresentationModel::loadArtwork()
{
    if (m_artworkUrl.isEmpty() || !m_nam)
        return;
    if (effectiveArtworkPolicy(m_providerId) == ArtworkLoadPolicy::Disabled) {
        abortArtworkReply();
        m_artworkSource.clear();
        m_artworkError.clear();
        m_artworkState = QStringLiteral("none");
        emit artworkChanged();
        return;
    }
    if (m_artworkState == QLatin1String("loading") && m_artworkReply)
        return;
    const QUrl url = Metadata::safeWebUrl(m_artworkUrl);
    if (url.isEmpty() || url.scheme() != QLatin1String("https")) {
        m_artworkState = QStringLiteral("error");
        m_artworkError = i18n("Blocked non-HTTPS or unsafe artwork URL.");
        emit artworkChanged();
        return;
    }

    abortArtworkReply();
    m_artworkState = QStringLiteral("loading");
    m_artworkError.clear();
    emit artworkChanged();

    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(3);
    req.setRawHeader("User-Agent", "KLookup/0.1 (https://github.com/arran4/klookup)");

    QNetworkReply *reply = m_nam->get(req);
    m_artworkReply = reply;
    reply->setReadBufferSize(kMaxArtworkBytes + 1);

    auto *timeoutTimer = new QTimer(reply);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, this, [this, r = QPointer<QNetworkReply>(reply)]() {
        if (r && r == m_artworkReply) {
            r->abort();
            m_artworkState = QStringLiteral("error");
            m_artworkError = i18n("Artwork request timed out.");
            emit artworkChanged();
        }
    });
    timeoutTimer->start(kArtworkTimeoutMs);

    connect(reply, &QNetworkReply::finished, this, [this, timeoutTimer, r = QPointer<QNetworkReply>(reply)]() {
        timeoutTimer->stop();
        if (!r || r != m_artworkReply)
            return;
        m_artworkReply = nullptr;
        r->deleteLater();

        if (r->error() != QNetworkReply::NoError) {
            if (m_artworkState != QLatin1String("error")) {
                m_artworkState = QStringLiteral("error");
                m_artworkError = i18n("Could not load artwork.");
                emit artworkChanged();
            }
            return;
        }
        const QString contentType = r->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
        if (!contentType.isEmpty() &&
            (!contentType.startsWith(QLatin1String("image/")) || contentType.contains(QLatin1String("svg")))) {
            m_artworkState = QStringLiteral("error");
            m_artworkError = i18n("Blocked unsupported artwork MIME type.");
            emit artworkChanged();
            return;
        }
        const QByteArray data = r->read(kMaxArtworkBytes + 1);
        if (data.size() > kMaxArtworkBytes) {
            m_artworkState = QStringLiteral("error");
            m_artworkError = i18n("Artwork exceeds maximum size limit.");
            emit artworkChanged();
            return;
        }
        if (!setArtworkImageDataForTesting(data))
            emit artworkChanged();
    });
}

bool StructuredPresentationModel::setArtworkImageDataForTesting(const QByteArray &imageBytes)
{
    if (imageBytes.isEmpty()) {
        m_artworkState = QStringLiteral("error");
        m_artworkError = i18n("Artwork response was empty.");
        return false;
    }
    const QImage img = QImage::fromData(imageBytes);
    if (img.isNull() || img.width() > kMaxArtworkDimension || img.height() > kMaxArtworkDimension) {
        m_artworkState = QStringLiteral("error");
        m_artworkError = i18n("Invalid or oversized image format.");
        return false;
    }
    QByteArray encoded;
    QBuffer buffer(&encoded);
    buffer.open(QIODevice::WriteOnly);
    img.save(&buffer, "PNG");
    m_artworkSource = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(encoded.toBase64());
    m_artworkState = QStringLiteral("loaded");
    m_artworkError.clear();
    emit artworkChanged();
    return true;
}

void StructuredPresentationModel::clearArtwork()
{
    abortArtworkReply();
    m_artworkSource.clear();
    m_artworkError.clear();
    m_artworkState = m_artworkUrl.isEmpty() ? QStringLiteral("none") : QStringLiteral("hidden");
    emit artworkChanged();
}

void StructuredPresentationModel::openCanonicalSource()
{
    const QUrl safe = Metadata::safeWebUrl(m_canonicalUrl);
    if (!safe.isEmpty())
        QDesktopServices::openUrl(safe);
}

void StructuredPresentationModel::openSafeLink(const QString &url)
{
    const QUrl safe = Metadata::safeWebUrl(url);
    if (!safe.isEmpty())
        QDesktopServices::openUrl(safe);
}

void StructuredPresentationModel::openRawData()
{
    if (!m_rawSources.isEmpty())
        Content::showRawSourceDialog(m_rawSources.first(), nullptr, m_title);
}

QString StructuredPresentationModel::metadataTextValue(const ResultMetadata &metadata,
                                                       const QString &sectionLabel,
                                                       const QString &childLabel)
{
    const QStringList list = metadataTextList(metadata, sectionLabel, childLabel);
    return list.isEmpty() ? QString() : list.join(QStringLiteral(", "));
}

QStringList StructuredPresentationModel::metadataTextList(const ResultMetadata &metadata,
                                                          const QString &sectionLabel,
                                                          const QString &childLabel)
{
    QStringList out;
    for (const auto &sec : metadata.sections) {
        if (!sectionLabel.isEmpty() && sec.label.compare(sectionLabel, Qt::CaseInsensitive) != 0)
            continue;
        for (const auto &child : sec.children) {
            if (child.label.compare(childLabel, Qt::CaseInsensitive) != 0)
                continue;
            for (const auto &val : child.values) {
                const QString text = val.text.trimmed();
                if (!text.isEmpty() && !out.contains(text))
                    out.append(text);
            }
        }
    }
    return out;
}

QVariantList StructuredPresentationModel::metadataLinks(const ResultMetadata &metadata)
{
    QVariantList links;
    QSet<QString> seen;
    std::function<void(const MetadataNode &)> walk = [&](const MetadataNode &node) {
        for (const auto &val : node.values) {
            if (!val.url.isValid() || val.url.isEmpty())
                continue;
            const QUrl safe = Metadata::safeWebUrl(val.url.toString(QUrl::FullyEncoded));
            if (safe.isEmpty())
                continue;
            const QString key = safe.toString();
            if (seen.contains(key))
                continue;
            seen.insert(key);
            links.append(QVariantMap{
                {QStringLiteral("label"), val.text.isEmpty() ? safe.host() : val.text},
                {QStringLiteral("url"), key},
            });
        }
        for (const auto &child : node.children)
            walk(child);
    };
    for (const auto &sec : metadata.sections)
        walk(sec);
    return links;
}
