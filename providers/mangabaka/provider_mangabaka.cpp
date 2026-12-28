// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "provider_mangabaka.h"
#include "languagepreferences.h"
#include "../manga_metadata.h"
#include "providerrequest.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCheckBox>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMutex>
#include <QMutexLocker>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

namespace
{

constexpr qint64 kCacheTtlMs = 60000;
constexpr int kMaxSearchEntries = 32;
constexpr int kMaxDetailEntries = 64;

QString cacheKeyHash(const QString &kindPrefix, const QString &rawKey)
{
    return QString::fromLatin1(
        QCryptographicHash::hash((kindPrefix + QLatin1Char(':') + rawKey).toUtf8(), QCryptographicHash::Sha256).toHex());
}

// Process-wide in-memory cache attached to QCoreApplication so separate plugins
// (`mangabaka` and `mangabaka_experimental`) share identical query/detail fetches
// without duplicating network traffic.
QObject *sharedCacheObject()
{
    static QMutex cacheMutex;
    QMutexLocker locker(&cacheMutex);
    QCoreApplication *app = QCoreApplication::instance();
    if (!app)
        return nullptr;
    QObject *cacheObj = app->findChild<QObject *>(QStringLiteral("klookup_mangabaka_shared_cache"), Qt::FindDirectChildrenOnly);
    if (!cacheObj) {
        cacheObj = new QObject(app);
        cacheObj->setObjectName(QStringLiteral("klookup_mangabaka_shared_cache"));
        cacheObj->setProperty("_mb_net_count", 0);
    }
    return cacheObj;
}

QMutex &cacheAccessMutex()
{
    static QMutex mutex;
    return mutex;
}

qint64 effectiveTtlMs(QObject *cacheObj)
{
    if (!cacheObj)
        return kCacheTtlMs;
    const QVariant val = cacheObj->property("_mb_ttl_ms");
    if (!val.isValid() || val.isNull())
        return kCacheTtlMs;
    return qMax<qint64>(0, val.toLongLong());
}

QNetworkAccessManager *sharedNetworkAccessManager(QObject *cacheObj)
{
    if (!cacheObj)
        return nullptr;
    auto *nam = cacheObj->findChild<QNetworkAccessManager *>(QStringLiteral("_mb_shared_nam"), Qt::FindDirectChildrenOnly);
    if (!nam) {
        nam = new QNetworkAccessManager(cacheObj);
        nam->setObjectName(QStringLiteral("_mb_shared_nam"));
    }
    return nam;
}

bool tryReadCachedJson(const QString &kindPrefix, const QString &rawKey, QJsonObject *out)
{
    QMutexLocker locker(&cacheAccessMutex());
    QObject *cacheObj = sharedCacheObject();
    if (!cacheObj)
        return false;
    const QString keyHash = cacheKeyHash(kindPrefix, rawKey);
    const QByteArray propName = (kindPrefix + QLatin1Char('_') + keyHash).toUtf8();
    const QByteArray tsPropName = (kindPrefix + QStringLiteral("_ts_") + keyHash).toUtf8();
    const qint64 storedAt = cacheObj->property(tsPropName.constData()).toLongLong();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 ttlMs = effectiveTtlMs(cacheObj);
    if (storedAt <= 0 || (now - storedAt) > ttlMs) {
        cacheObj->setProperty(propName.constData(), QVariant());
        cacheObj->setProperty(tsPropName.constData(), QVariant());
        const QByteArray orderProp = (kindPrefix + QStringLiteral("_order")).toUtf8();
        QStringList order = cacheObj->property(orderProp.constData()).toStringList();
        if (order.removeAll(keyHash) > 0)
            cacheObj->setProperty(orderProp.constData(), order);
        return false;
    }
    const QByteArray bytes = cacheObj->property(propName.constData()).toByteArray();
    if (bytes.isEmpty())
        return false;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes);
    if (!doc.isObject())
        return false;
    *out = doc.object();
    return true;
}

void writeCachedJson(const QString &kindPrefix, const QString &rawKey, const QJsonObject &obj, int maxEntries)
{
    QMutexLocker locker(&cacheAccessMutex());
    QObject *cacheObj = sharedCacheObject();
    if (!cacheObj)
        return;

    const QString keyHash = cacheKeyHash(kindPrefix, rawKey);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 ttlMs = effectiveTtlMs(cacheObj);
    const QByteArray orderProp = (kindPrefix + QStringLiteral("_order")).toUtf8();
    const QStringList rawOrder = cacheObj->property(orderProp.constData()).toStringList();
    QStringList order;
    order.reserve(rawOrder.size() + 1);
    for (const QString &entryHash : rawOrder) {
        if (entryHash == keyHash)
            continue;
        const QByteArray tsProp = (kindPrefix + QStringLiteral("_ts_") + entryHash).toUtf8();
        const qint64 ts = cacheObj->property(tsProp.constData()).toLongLong();
        if (ts <= 0 || (now - ts) > ttlMs) {
            cacheObj->setProperty((kindPrefix + QLatin1Char('_') + entryHash).toUtf8().constData(), QVariant());
            cacheObj->setProperty(tsProp.constData(), QVariant());
            continue;
        }
        order.append(entryHash);
    }
    order.append(keyHash);
    while (order.size() > maxEntries) {
        const QString evicted = order.takeFirst();
        cacheObj->setProperty((kindPrefix + QLatin1Char('_') + evicted).toUtf8().constData(), QVariant());
        cacheObj->setProperty((kindPrefix + QStringLiteral("_ts_") + evicted).toUtf8().constData(), QVariant());
    }
    cacheObj->setProperty(orderProp.constData(), order);
    cacheObj->setProperty((kindPrefix + QLatin1Char('_') + keyHash).toUtf8().constData(),
                          QJsonDocument(obj).toJson(QJsonDocument::Compact));
    cacheObj->setProperty((kindPrefix + QStringLiteral("_ts_") + keyHash).toUtf8().constData(), now);
}

void launchSharedJsonRequest(QObject *inflight,
                             QNetworkAccessManager *nam,
                             const QUrl &url,
                             const QString &kindPrefix,
                             const QString &rawKey,
                             const QString &keyHash,
                             int maxEntries)
{
    if (!inflight || !nam)
        return;

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KLookup/0.1 (https://github.com/arran4/klookup)"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(30000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);

    QNetworkReply *reply = nam->get(request);
    if (!reply) {
        inflight->setProperty("_mb_result_error", QStringLiteral("Network request failed"));
        inflight->setProperty("_mb_done", true);
        inflight->setObjectName(QStringLiteral("done_") + keyHash);
        inflight->deleteLater();
        return;
    }

    inflight->setProperty("_mb_reply", QVariant::fromValue<QObject *>(reply));
    reply->setReadBufferSize(8 * 1024 * 1024 + 1);
    QObject::connect(reply, &QNetworkReply::readyRead, inflight, [reply] {
        if (reply->bytesAvailable() > 8 * 1024 * 1024) {
            reply->setProperty("responseTooLarge", true);
            reply->abort();
        }
    });
    QObject::connect(reply, &QNetworkReply::finished, inflight,
                     [inflight, reply = QPointer<QNetworkReply>(reply), kindPrefix, rawKey, keyHash, maxEntries]() {
                         if (!inflight || inflight->property("_mb_done").toBool()) {
                             if (reply)
                                 reply->deleteLater();
                             return;
                         }
                         inflight->setProperty("_mb_reply", QVariant());
                         if (reply)
                             reply->deleteLater();

                         QString error;
                         int retryMs = 0;
                         if (!reply) {
                             error = QStringLiteral("Network request failed");
                         } else {
                             const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                             if (reply->property("responseTooLarge").toBool() || reply->bytesAvailable() > 8 * 1024 * 1024) {
                                 error = QStringLiteral("Response exceeds 8 MiB limit");
                             } else if (status && (status < 200 || status >= 300)) {
                                 error = QStringLiteral("HTTP Error: %1").arg(status);
                                 if (status == 429 || status == 503) {
                                     const auto retry = reply->rawHeader("Retry-After");
                                     bool ok = false;
                                     const qint64 seconds = retry.toLongLong(&ok);
                                     const qint64 delay = ok
                                         ? qBound(qint64(0), seconds, qint64(86400)) * 1000
                                         : QDateTime::currentDateTimeUtc().msecsTo(
                                               QDateTime::fromString(QString::fromLatin1(retry), Qt::RFC2822Date));
                                     retryMs = int(qBound(qint64(1000), delay, qint64(86400000)));
                                 }
                             } else if (reply->error() != QNetworkReply::NoError) {
                                 error = reply->error() == QNetworkReply::TimeoutError
                                     ? QStringLiteral("Request timed out")
                                     : QStringLiteral("Network request failed");
                             }
                         }
                         if (error.isEmpty() && (!reply || !reply->isReadable()))
                             error = QStringLiteral("Provider reply closed before completion");
                         QJsonParseError parseError;
                         const QByteArray rawBytes = error.isEmpty() ? reply->readAll() : QByteArray();
                         const QJsonDocument doc = error.isEmpty() ? QJsonDocument::fromJson(rawBytes, &parseError) : QJsonDocument();
                         if (error.isEmpty() && (parseError.error != QJsonParseError::NoError || !doc.isObject()))
                             error = QStringLiteral("Failed to parse JSON response");

                         if (error.isEmpty()) {
                             const QJsonObject root = doc.object();
                             const bool expectedShape = (kindPrefix == QLatin1String("search"))
                                 ? root.value(QStringLiteral("data")).isArray()
                                 : root.value(QStringLiteral("data")).isObject();
                             if (expectedShape)
                                 writeCachedJson(kindPrefix, rawKey, root, maxEntries);
                             inflight->setProperty("_mb_result_json", doc.toJson(QJsonDocument::Compact));
                         } else {
                             inflight->setProperty("_mb_result_error", error);
                             inflight->setProperty("_mb_result_retry_ms", retryMs);
                         }
                         inflight->setProperty("_mb_done", true);
                         inflight->setObjectName(QStringLiteral("done_") + keyHash);
                         inflight->deleteLater();
                     });
    QObject::connect(reply, &QObject::destroyed, inflight, [inflight, keyHash]() {
        if (!inflight || inflight->property("_mb_done").toBool())
            return;
        inflight->setProperty("_mb_reply", QVariant());
        inflight->setProperty("_mb_result_error", QStringLiteral("Network request failed"));
        inflight->setProperty("_mb_done", true);
        inflight->setObjectName(QStringLiteral("done_") + keyHash);
        inflight->deleteLater();
    });
}

QVariantMap sanitizeSeriesPayload(const QJsonObject &obj)
{
    using namespace MangaMetadata;
    QVariantMap payload;
    payload.insert(QStringLiteral("id"), obj.value(QStringLiteral("id")).toInt());
    payload.insert(QStringLiteral("title"), scalar(obj.value(QStringLiteral("title"))));
    payload.insert(QStringLiteral("description"), obj.value(QStringLiteral("description")).toString());

    const QUrl safeCanonical = Metadata::safeWebUrl(obj.value(QStringLiteral("canonical_url")).toString());
    if (!safeCanonical.isEmpty())
        payload.insert(QStringLiteral("canonical_url"), safeCanonical.toString());

    const QString upstreamType = obj.value(QStringLiteral("type")).toString();
    if (!upstreamType.isEmpty())
        payload.insert(QStringLiteral("type"), upstreamType);
    if (obj.value(QStringLiteral("status")).isString())
        payload.insert(QStringLiteral("status"), obj.value(QStringLiteral("status")).toString());
    if (obj.value(QStringLiteral("original_language")).isString())
        payload.insert(QStringLiteral("original_language"), obj.value(QStringLiteral("original_language")).toString());
    if (obj.value(QStringLiteral("content_rating")).isString())
        payload.insert(QStringLiteral("content_rating"), obj.value(QStringLiteral("content_rating")).toString());
    if (obj.value(QStringLiteral("rating")).isDouble())
        payload.insert(QStringLiteral("rating"), obj.value(QStringLiteral("rating")).toDouble());
    if (obj.value(QStringLiteral("rating_count")).isDouble())
        payload.insert(QStringLiteral("rating_count"), obj.value(QStringLiteral("rating_count")).toInt());
    if (obj.value(QStringLiteral("year")).isDouble())
        payload.insert(QStringLiteral("year"), obj.value(QStringLiteral("year")).toInt());
    if (obj.contains(QStringLiteral("is_licensed")) && obj.value(QStringLiteral("is_licensed")).isBool())
        payload.insert(QStringLiteral("is_licensed"), obj.value(QStringLiteral("is_licensed")).toBool());
    if (!scalar(obj.value(QStringLiteral("final_volume"))).isEmpty())
        payload.insert(QStringLiteral("final_volume"), scalar(obj.value(QStringLiteral("final_volume"))));
    if (!scalar(obj.value(QStringLiteral("total_chapters"))).isEmpty())
        payload.insert(QStringLiteral("total_chapters"), scalar(obj.value(QStringLiteral("total_chapters"))));

    const QJsonObject published = obj.value(QStringLiteral("published")).toObject();
    if (!published.isEmpty()) {
        QVariantMap pubMap;
        if (published.value(QStringLiteral("start_date")).isString())
            pubMap.insert(QStringLiteral("start_date"), published.value(QStringLiteral("start_date")).toString());
        if (published.value(QStringLiteral("end_date")).isString())
            pubMap.insert(QStringLiteral("end_date"), published.value(QStringLiteral("end_date")).toString());
        if (!pubMap.isEmpty())
            payload.insert(QStringLiteral("published"), pubMap);
    }

    auto readStringList = [&obj](const QString &key) {
        QStringList list;
        for (const auto &v : boundedArray(obj.value(key))) {
            const QString s = scalar(v).trimmed();
            if (!s.isEmpty())
                list.append(s);
        }
        return list;
    };
    const QStringList authors = readStringList(QStringLiteral("authors"));
    if (!authors.isEmpty())
        payload.insert(QStringLiteral("authors"), authors);
    const QStringList artists = readStringList(QStringLiteral("artists"));
    if (!artists.isEmpty())
        payload.insert(QStringLiteral("artists"), artists);

    QVariantList titleList;
    for (const auto &v : boundedArray(obj.value(QStringLiteral("titles")))) {
        const auto t = v.toObject();
        const QString text = t.value(QStringLiteral("title")).toString();
        if (text.isEmpty())
            continue;
        QVariantMap tm;
        tm.insert(QStringLiteral("language"), t.value(QStringLiteral("language")).toString());
        tm.insert(QStringLiteral("title"), text);
        tm.insert(QStringLiteral("is_primary"), t.value(QStringLiteral("is_primary")).toBool(false));
        QStringList traits;
        for (const auto &tr : boundedArray(t.value(QStringLiteral("traits")))) {
            if (tr.isString())
                traits.append(tr.toString());
        }
        if (!traits.isEmpty())
            tm.insert(QStringLiteral("traits"), traits);
        if (t.value(QStringLiteral("note")).isString())
            tm.insert(QStringLiteral("note"), t.value(QStringLiteral("note")).toString());
        titleList.append(tm);
        if (titleList.size() >= 128)
            break;
    }
    if (!titleList.isEmpty())
        payload.insert(QStringLiteral("titles"), titleList);

    QVariantList pubList;
    for (const auto &v : boundedArray(obj.value(QStringLiteral("publishers")))) {
        const auto p = v.toObject();
        const QString pName = p.value(QStringLiteral("name")).toString();
        if (pName.isEmpty())
            continue;
        QVariantMap pm;
        pm.insert(QStringLiteral("name"), pName);
        if (p.value(QStringLiteral("language")).isString())
            pm.insert(QStringLiteral("language"), p.value(QStringLiteral("language")).toString());
        if (p.value(QStringLiteral("note")).isString())
            pm.insert(QStringLiteral("note"), p.value(QStringLiteral("note")).toString());
        const QUrl pUrl = Metadata::safeWebUrl(p.value(QStringLiteral("canonical_url")).toString());
        if (!pUrl.isEmpty())
            pm.insert(QStringLiteral("url"), pUrl.toString());
        pubList.append(pm);
    }
    if (!pubList.isEmpty())
        payload.insert(QStringLiteral("publishers"), pubList);

    QVariantList tagList;
    for (const auto &v : boundedArray(obj.value(QStringLiteral("tags")))) {
        const auto t = v.toObject();
        const QString tagName = t.value(QStringLiteral("name")).toString();
        if (tagName.isEmpty())
            continue;
        QVariantMap tm;
        tm.insert(QStringLiteral("id"), t.value(QStringLiteral("id")).toInt());
        tm.insert(QStringLiteral("parent_id"), t.value(QStringLiteral("parent_id")).toInt());
        tm.insert(QStringLiteral("name"), tagName);
        if (t.value(QStringLiteral("name_path")).isString())
            tm.insert(QStringLiteral("name_path"), t.value(QStringLiteral("name_path")).toString());
        if (!scalar(t.value(QStringLiteral("weight"))).isEmpty())
            tm.insert(QStringLiteral("weight"), scalar(t.value(QStringLiteral("weight"))));
        tm.insert(QStringLiteral("is_genre"), t.value(QStringLiteral("is_genre")).toBool(false));
        tm.insert(QStringLiteral("is_spoiler"), t.value(QStringLiteral("is_spoiler")).toBool(false));
        const bool hasExplicitFlag = t.contains(QStringLiteral("is_explicit")) && t.value(QStringLiteral("is_explicit")).isBool();
        const QJsonArray impliedBy = boundedArray(t.value(QStringLiteral("implied_by_tag_ids")));
        const bool isExplicit = hasExplicitFlag ? t.value(QStringLiteral("is_explicit")).toBool() : impliedBy.isEmpty();
        tm.insert(QStringLiteral("is_explicit"), isExplicit);
        if (!impliedBy.isEmpty()) {
            QStringList impliedIds;
            for (const auto &iv : impliedBy) {
                const QString s = scalar(iv);
                if (!s.isEmpty())
                    impliedIds.append(s);
            }
            tm.insert(QStringLiteral("implied_by_tag_ids"), impliedIds);
        }
        if (t.value(QStringLiteral("level")).isDouble())
            tm.insert(QStringLiteral("level"), t.value(QStringLiteral("level")).toInt());
        if (t.value(QStringLiteral("series_count")).isDouble())
            tm.insert(QStringLiteral("series_count"), t.value(QStringLiteral("series_count")).toInt());
        if (t.value(QStringLiteral("content_rating")).isString())
            tm.insert(QStringLiteral("content_rating"), t.value(QStringLiteral("content_rating")).toString());
        if (t.value(QStringLiteral("description")).isString())
            tm.insert(QStringLiteral("description"), t.value(QStringLiteral("description")).toString());
        tagList.append(tm);
    }
    if (!tagList.isEmpty())
        payload.insert(QStringLiteral("tags"), tagList);

    const QJsonObject sourceObj = obj.value(QStringLiteral("source")).toObject();
    if (!sourceObj.isEmpty()) {
        QVariantList sourceList;
        for (auto it = sourceObj.begin(); it != sourceObj.end(); ++it) {
            if (!it.value().isObject())
                continue;
            const auto src = it.value().toObject();
            QVariantMap sm;
            sm.insert(QStringLiteral("source"), it.key());
            if (!scalar(src.value(QStringLiteral("id"))).isEmpty())
                sm.insert(QStringLiteral("id"), scalar(src.value(QStringLiteral("id"))));
            if (!scalar(src.value(QStringLiteral("rating"))).isEmpty())
                sm.insert(QStringLiteral("rating"), scalar(src.value(QStringLiteral("rating"))));
            if (src.value(QStringLiteral("rating_normalized")).isDouble())
                sm.insert(QStringLiteral("rating_normalized"), src.value(QStringLiteral("rating_normalized")).toInt());
            sourceList.append(sm);
        }
        if (!sourceList.isEmpty())
            payload.insert(QStringLiteral("sources"), sourceList);
    }

    QVariantList linkList;
    for (const auto &v : boundedArray(obj.value(QStringLiteral("links")))) {
        const auto l = v.toObject();
        const QUrl safe = Metadata::safeWebUrl(l.value(QStringLiteral("url")).toString());
        if (safe.isEmpty())
            continue;
        QVariantMap lm;
        lm.insert(QStringLiteral("label"),
                  l.value(QStringLiteral("name_display")).toString(l.value(QStringLiteral("name")).toString(safe.host())));
        lm.insert(QStringLiteral("url"), safe.toString());
        lm.insert(QStringLiteral("type"), l.value(QStringLiteral("type")).toString());
        if (l.value(QStringLiteral("language")).isString())
            lm.insert(QStringLiteral("language"), l.value(QStringLiteral("language")).toString());
        linkList.append(lm);
    }
    if (!linkList.isEmpty())
        payload.insert(QStringLiteral("links"), linkList);

    const QJsonObject coverObj = obj.value(QStringLiteral("cover")).toObject();
    const QString rawCover = coverObj.value(QStringLiteral("x250")).toString(coverObj.value(QStringLiteral("raw")).toString());
    const QUrl safeCover = Metadata::safeWebUrl(rawCover);
    if (!safeCover.isEmpty())
        payload.insert(QStringLiteral("cover_url"), safeCover.toString());

    return payload;
}

} // namespace

void ProviderMangaBaka::clearSharedCache()
{
    QMutexLocker locker(&cacheAccessMutex());
    if (QObject *cacheObj = sharedCacheObject()) {
        for (QObject *child : cacheObj->children()) {
            if (child->objectName() == QLatin1String("_mb_shared_nam"))
                continue;
            if (auto *reply = qobject_cast<QNetworkReply *>(child->property("_mb_reply").value<QObject *>())) {
                child->setProperty("_mb_reply", QVariant());
                reply->disconnect(child);
                reply->abort();
                if (reply)
                    reply->deleteLater();
            }
            child->setProperty("_mb_done", true);
            child->deleteLater();
        }
        for (const QByteArray &name : cacheObj->dynamicPropertyNames()) {
            cacheObj->setProperty(name.constData(), QVariant());
        }
        cacheObj->setProperty("_mb_net_count", 0);
    }
}

int ProviderMangaBaka::sharedCacheNetworkRequestCount()
{
    QMutexLocker locker(&cacheAccessMutex());
    QObject *cacheObj = sharedCacheObject();
    return cacheObj ? cacheObj->property("_mb_net_count").toInt() : 0;
}

void ProviderMangaBaka::setSharedCacheTtlMsForTesting(qint64 ttlMs)
{
    QMutexLocker locker(&cacheAccessMutex());
    if (QObject *cacheObj = sharedCacheObject())
        cacheObj->setProperty("_mb_ttl_ms", qMax<qint64>(0, ttlMs));
}

ProviderMangaBaka::ProviderMangaBaka(QObject *parent)
    : ProviderMangaBaka(QStringLiteral("Provider-mangabaka"), parent)
{
}

ProviderMangaBaka::ProviderMangaBaka(const QString &optionsConfigGroup, QObject *parent)
    : SearchProvider(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_defaultNam(m_nam)
    , m_reply(nullptr)
    , m_optionsConfigGroup(optionsConfigGroup.isEmpty() ? QStringLiteral("Provider-mangabaka") : optionsConfigGroup)
{
    KSharedConfig::Ptr sharedConfig = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    const KConfigGroup config(sharedConfig, m_optionsConfigGroup);
    QStringList saved;
    if (config.hasKey(QStringLiteral("Formats"))) {
        saved = config.readEntry(QStringLiteral("Formats"), QStringList());
    } else if (m_optionsConfigGroup == QLatin1String("Provider-mangabaka")) {
        const KConfigGroup legacyConfig(sharedConfig, QStringLiteral("Provider-mangabaka_experimental"));
        if (legacyConfig.hasKey(QStringLiteral("Formats")))
            saved = legacyConfig.readEntry(QStringLiteral("Formats"), QStringList());
    }
    for (const auto &type : supportedFormats())
        if (saved.contains(type))
            m_formats.append(type);
}

ProviderMangaBaka::~ProviderMangaBaka()
{
    cancelRequests();
}

QString ProviderMangaBaka::name() const
{
    return QStringLiteral("MangaBaka");
}

QString ProviderMangaBaka::id() const
{
    return QStringLiteral("mangabaka");
}

void ProviderMangaBaka::search(const QString &query)
{
    requestPage(query, QString(), 0);
}

void ProviderMangaBaka::cancelSearchLane()
{
    ++m_searchGeneration;
    ProviderRequest::cancel(m_reply, this);
    detachInflight(m_activeSearchInflight);
}

void ProviderMangaBaka::cancelDetailLane()
{
    ++m_detailGeneration;
    ProviderRequest::cancel(m_detailReply, this);
    detachInflight(m_activeDetailInflight);
}

void ProviderMangaBaka::detachInflight(QPointer<QObject> &slot)
{
    QObject *inflight = slot.data();
    slot.clear();
    if (!inflight)
        return;
    inflight->disconnect(this);
    if (inflight->property("_mb_done").toBool())
        return;
    int waiters = inflight->property("_mb_waiters").toInt();
    waiters = qMax(0, waiters - 1);
    inflight->setProperty("_mb_waiters", waiters);
    if (waiters == 0) {
        inflight->setProperty("_mb_done", true);
        const QString keyHash = inflight->property("_mb_key_hash").toString();
        inflight->setObjectName(QStringLiteral("cancelled_") + keyHash);
        if (auto *reply = qobject_cast<QNetworkReply *>(inflight->property("_mb_reply").value<QObject *>())) {
            inflight->setProperty("_mb_reply", QVariant());
            reply->disconnect(inflight);
            reply->abort();
            if (reply)
                reply->deleteLater();
        }
        inflight->deleteLater();
    }
}

void ProviderMangaBaka::subscribeInflight(QObject *inflight, bool isDetail, quint64 generation, const QString &token,
                                          const QString &resultId, quint64 requestId)
{
    if (!inflight)
        return;
    if (isDetail)
        m_activeDetailInflight = inflight;
    else
        m_activeSearchInflight = inflight;
    inflight->setProperty("_mb_waiters", inflight->property("_mb_waiters").toInt() + 1);
    const QPointer<QObject> inflightPtr(inflight);
    connect(inflight, &QObject::objectNameChanged, this,
            [this, inflightPtr, isDetail, generation, token, resultId, requestId](const QString &) {
                const quint64 currentGen = isDetail ? m_detailGeneration : m_searchGeneration;
                if (generation != currentGen || !inflightPtr || !inflightPtr->property("_mb_done").toBool())
                    return;
                QPointer<QObject> &slot = isDetail ? m_activeDetailInflight : m_activeSearchInflight;
                if (slot == inflightPtr)
                    slot.clear();
                inflightPtr->disconnect(this);

                const QString error = inflightPtr->property("_mb_result_error").toString();
                if (!error.isEmpty()) {
                    const int retryMs = inflightPtr->property("_mb_result_retry_ms").toInt();
                    if (requestId)
                        emit requestFailed(requestId, error, retryMs);
                    else
                        emit searchFailed(id(), error);
                    return;
                }

                const QByteArray payload = inflightPtr->property("_mb_result_json").toByteArray();
                const QJsonDocument doc = QJsonDocument::fromJson(payload);
                if (!doc.isObject()) {
                    ProviderRequest::fail(this, requestId, QStringLiteral("Failed to parse JSON response"));
                    return;
                }
                if (isDetail)
                    handleDetailRoot(doc.object(), resultId, requestId);
                else
                    handleSearchRoot(doc.object(), token, requestId);
            });
}

void ProviderMangaBaka::cancelRequests()
{
    cancelSearchLane();
    cancelDetailLane();
}

SearchResult ProviderMangaBaka::decorateSearchResult(SearchResult result, const QJsonObject &rawObj) const
{
    const QVariantMap structured = sanitizeSeriesPayload(rawObj);
    if (!structured.isEmpty()) {
        result.additionalData.insert(QStringLiteral("mangabaka_v2"), structured);
        result.additionalData.insert(QStringLiteral("rawSources"), QVariantList{
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("mangabaka_v2_json")},
                {QStringLiteral("label"), QStringLiteral("MangaBaka API v2 JSON")},
                {QStringLiteral("mimeType"), QStringLiteral("application/json")},
                {QStringLiteral("provenance"), result.url},
                {QStringLiteral("content"), QString::fromUtf8(QJsonDocument(rawObj).toJson(QJsonDocument::Indented))}
            }
        });
    }
    return result;
}

SearchDetails ProviderMangaBaka::decorateSearchDetails(SearchDetails details, const QJsonObject &rawObj) const
{
    details.result = decorateSearchResult(std::move(details.result), rawObj);
    return details;
}

void ProviderMangaBaka::cloneStateInto(ProviderMangaBaka *target) const
{
    if (!target)
        return;
    target->setEnabled(isEnabled());
    target->m_formats = m_formats;
    target->m_optionsConfigGroup = m_optionsConfigGroup;
}

SearchResult ProviderMangaBaka::parseResult(const QJsonObject &obj) const
{
    SearchResult res;
    // API returns id as number but we store it as string.
    QJsonValue idVal = obj.value(QStringLiteral("id"));
    const int numericId = idVal.toInt(-1);
    if (!idVal.isDouble() || numericId <= 0 || idVal.toDouble() != numericId)
        return {}; // Stable IDs must be integral and within the API's int32 range.
    res.id = QString::number(numericId);

    QList<Languages::Title> titles;
    const auto originalCode = Languages::canonicalTag(obj.value(QStringLiteral("original_language")).toString());
    for (const auto &value : obj.value(QStringLiteral("titles")).toArray()) {
        const auto title = value.toObject();
        const auto language = Languages::providerCode(id(), title.value(QStringLiteral("language")).toString());
        titles.append({language, title.value(QStringLiteral("title")).toString(), !originalCode.isEmpty() && language == originalCode});
        if (titles.size() == 128) break;
    }
    const KConfigGroup preferences(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Languages"));
    const auto selected = Languages::select(titles, Languages::read(preferences), obj.value(QStringLiteral("original_language")).toString());
    res.title = selected.preferred.text.isEmpty() ? obj.value(QStringLiteral("title")).toString() : selected.preferred.text;

    res.description = obj.value(QStringLiteral("description")).toString();

    res.url = obj.value(QStringLiteral("canonical_url")).toString();
    const QString upstreamType = obj.value(QStringLiteral("type")).toString();
    res.type = formatLabel(upstreamType);

    QVariantMap additional;
    if (titles.size() > 1) additional[QStringLiteral("localizedTitles")] = Languages::toData(titles);
    if (!selected.original.text.isEmpty() && selected.original.text != res.title) {
        additional[QStringLiteral("Original title")] = selected.original.text;
        additional[QStringLiteral("Original title language")] = selected.original.language;
    }
    if (!upstreamType.isEmpty())
        additional[QStringLiteral("Upstream format")] = upstreamType;
    if (obj.contains(QStringLiteral("status")) && obj.value(QStringLiteral("status")).isString()) {
        additional[QStringLiteral("status")] = obj.value(QStringLiteral("status")).toString();
    }
    if (obj.contains(QStringLiteral("year")) && obj.value(QStringLiteral("year")).isDouble()) {
        additional[QStringLiteral("year")] = obj.value(QStringLiteral("year")).toInt();
    }
    if (!additional.isEmpty()) {
        res.additionalData = additional;
    }

    return decorateSearchResult(std::move(res), obj);
}

void ProviderMangaBaka::handleSearchRoot(const QJsonObject &root, const QString &token, quint64 requestId)
{
    if (!root.value(QStringLiteral("data")).isArray()) {
        ProviderRequest::fail(this, requestId, QStringLiteral("Malformed response: missing 'data' array"));
        return;
    }
    SearchPage page;
    const auto values = root.value(QStringLiteral("data")).toArray();
    for (const auto &value : values) {
        const auto result = parseResult(value.toObject());
        if (!result.id.isEmpty())
            page.results.append(result);
    }
    const auto pagination = root.value(QStringLiteral("pagination")).toObject();
    const QUrl next(pagination.value(QStringLiteral("next")).toString(), QUrl::StrictMode);
    const auto nextQuery = QUrlQuery(next);
    bool ok = false;
    const int pageNumber = nextQuery.queryItemValue(QStringLiteral("page")).toInt(&ok);
    const int current = token.isEmpty() ? 1 : token.toInt();
    if (next.isValid() && next.scheme() == QStringLiteral("https") && next.host() == QStringLiteral("api.mangabaka.org") &&
        next.path() == QStringLiteral("/v2/series/search") && next.userInfo().isEmpty() && ok && pageNumber > current &&
        pageNumber <= 1200) {
        page.nextToken = QString::number(pageNumber);
    }

    if (requestId)
        emit pageCompleted(requestId, page);
    else
        emit searchCompleted(id(), page.results);
}

void ProviderMangaBaka::handleDetailRoot(const QJsonObject &root, const QString &resultId, quint64 requestId)
{
    const QJsonObject dataObj = root.value(QStringLiteral("data")).toObject();
    const auto result = parseResult(dataObj);
    if (result.id != resultId) {
        ProviderRequest::fail(this, requestId, QStringLiteral("Malformed detail response: result identity mismatch"));
        return;
    }
    SearchDetails details{result, QString(), parseMetadata(dataObj)};
    emit detailsCompleted(requestId, decorateSearchDetails(std::move(details), dataObj));
}

void ProviderMangaBaka::requestPage(const QString &query, const QString &token, quint64 requestId)
{
    cancelSearchLane();
    bool ok = false;
    const int position = token.toInt(&ok);
    if (!token.isEmpty() && (!ok || position < 1 || position > 1200)) {
        ProviderRequest::fail(this, requestId, QStringLiteral("Invalid continuation token"));
        return;
    }
    QUrl url(QStringLiteral("https://api.mangabaka.org/v2/series/search"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), query);
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("10"));
    for (const auto &type : m_formats)
        q.addQueryItem(QStringLiteral("type"), type);
    if (!token.isEmpty())
        q.addQueryItem(QStringLiteral("page"), token);
    url.setQuery(q);

    const bool useSharedCache = (m_nam == m_defaultNam) || m_forceSharedCacheForTesting;
    const QString cacheKey = url.toString(QUrl::FullyEncoded);
    if (useSharedCache) {
        QJsonObject cached;
        if (tryReadCachedJson(QStringLiteral("search"), cacheKey, &cached)) {
            const quint64 gen = m_searchGeneration;
            QTimer::singleShot(0, this, [this, gen, cached, token, requestId]() {
                if (gen != m_searchGeneration)
                    return;
                handleSearchRoot(cached, token, requestId);
            });
            return;
        }
        if (QObject *cacheObj = sharedCacheObject()) {
            const QString keyHash = cacheKeyHash(QStringLiteral("search"), cacheKey);
            const QString inflightName = QStringLiteral("inflight_") + keyHash;
            QObject *inflight = cacheObj->findChild<QObject *>(inflightName, Qt::FindDirectChildrenOnly);
            if (inflight && !inflight->property("_mb_done").toBool()) {
                subscribeInflight(inflight, false, m_searchGeneration, token, QString(), requestId);
                return;
            }
            inflight = new QObject(cacheObj);
            inflight->setObjectName(inflightName);
            inflight->setProperty("_mb_key_hash", keyHash);
            inflight->setProperty("_mb_waiters", 0);
            inflight->setProperty("_mb_done", false);
            subscribeInflight(inflight, false, m_searchGeneration, token, QString(), requestId);

            {
                QMutexLocker locker(&cacheAccessMutex());
                cacheObj->setProperty("_mb_net_count", cacheObj->property("_mb_net_count").toInt() + 1);
            }
            QNetworkAccessManager *effectiveNam = (m_nam == m_defaultNam) ? sharedNetworkAccessManager(cacheObj) : m_nam;
            launchSharedJsonRequest(inflight, effectiveNam, url, QStringLiteral("search"), cacheKey, keyHash, kMaxSearchEntries);
            return;
        }
    }

    ProviderRequest::getJson(this, m_nam, m_reply, url, requestId, [this, requestId, token](const QJsonObject &root) {
        handleSearchRoot(root, token, requestId);
    });
}

void ProviderMangaBaka::requestDetails(const QString &resultId, const QString &token, quint64 requestId)
{
    cancelDetailLane();
    if (!token.isEmpty() || !QRegularExpression(QStringLiteral("^[1-9][0-9]{0,9}$")).match(resultId).hasMatch()) {
        ProviderRequest::fail(this, requestId, QStringLiteral("Invalid result identity or detail token"));
        return;
    }
    QUrl url;
    url.setScheme(QStringLiteral("https"));
    url.setHost(QStringLiteral("api.mangabaka.org"));
    url.setPath(QStringLiteral("/v2/series/") + resultId);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("schema"), QStringLiteral("full"));
    url.setQuery(q);

    const bool useSharedCache = (m_nam == m_defaultNam) || m_forceSharedCacheForTesting;
    if (useSharedCache) {
        QJsonObject cached;
        if (tryReadCachedJson(QStringLiteral("detail"), resultId, &cached)) {
            const quint64 gen = m_detailGeneration;
            QTimer::singleShot(0, this, [this, gen, cached, resultId, requestId]() {
                if (gen != m_detailGeneration)
                    return;
                handleDetailRoot(cached, resultId, requestId);
            });
            return;
        }
        if (QObject *cacheObj = sharedCacheObject()) {
            const QString keyHash = cacheKeyHash(QStringLiteral("detail"), resultId);
            const QString inflightName = QStringLiteral("inflight_") + keyHash;
            QObject *inflight = cacheObj->findChild<QObject *>(inflightName, Qt::FindDirectChildrenOnly);
            if (inflight && !inflight->property("_mb_done").toBool()) {
                subscribeInflight(inflight, true, m_detailGeneration, QString(), resultId, requestId);
                return;
            }
            inflight = new QObject(cacheObj);
            inflight->setObjectName(inflightName);
            inflight->setProperty("_mb_key_hash", keyHash);
            inflight->setProperty("_mb_waiters", 0);
            inflight->setProperty("_mb_done", false);
            subscribeInflight(inflight, true, m_detailGeneration, QString(), resultId, requestId);

            {
                QMutexLocker locker(&cacheAccessMutex());
                cacheObj->setProperty("_mb_net_count", cacheObj->property("_mb_net_count").toInt() + 1);
            }
            QNetworkAccessManager *effectiveNam = (m_nam == m_defaultNam) ? sharedNetworkAccessManager(cacheObj) : m_nam;
            launchSharedJsonRequest(inflight, effectiveNam, url, QStringLiteral("detail"), resultId, keyHash, kMaxDetailEntries);
            return;
        }
    }

    ProviderRequest::getJson(this, m_nam, m_detailReply, url, requestId, [this, resultId, requestId](const QJsonObject &root) {
        handleDetailRoot(root, resultId, requestId);
    });
}

SearchProvider *ProviderMangaBaka::clone(QObject *parent) const
{
    auto *provider = new ProviderMangaBaka(parent);
    cloneStateInto(provider);
    return provider;
}

ResultMetadata ProviderMangaBaka::parseMetadata(const QJsonObject &obj) const
{
    using namespace MangaMetadata;
    ResultMetadata metadata;
    MetadataNode series{QStringLiteral("Series"), {}, {}};
    const QList<QPair<QString, QString>> fields = {{QStringLiteral("status"), QStringLiteral("Publication status")},
                                                   {QStringLiteral("type"), QStringLiteral("Format")},
                                                   {QStringLiteral("original_language"), QStringLiteral("Original language")},
                                                   {QStringLiteral("content_rating"), QStringLiteral("Content rating")},
                                                   {QStringLiteral("authors"), QStringLiteral("Authors")},
                                                   {QStringLiteral("artists"), QStringLiteral("Artists")},
                                                   {QStringLiteral("published"), QStringLiteral("Publication dates")},
                                                   {QStringLiteral("year"), QStringLiteral("Year")},
                                                   {QStringLiteral("rating"), QStringLiteral("Rating (0–100)")},
                                                   {QStringLiteral("rating_count"), QStringLiteral("Rating count")},
                                                   {QStringLiteral("popularity"), QStringLiteral("Popularity ranks")},
                                                   {QStringLiteral("is_licensed"), QStringLiteral("Licensed in English")},
                                                   {QStringLiteral("final_volume"), QStringLiteral("Final volume")},
                                                   {QStringLiteral("total_chapters"), QStringLiteral("Total chapters")},
                                                   {QStringLiteral("state"), QStringLiteral("Record state")},
                                                   {QStringLiteral("merged_with"), QStringLiteral("Merged into series")},
                                                   {QStringLiteral("last_updated_at"), QStringLiteral("Last updated")},
                                                   {QStringLiteral("anime"), QStringLiteral("Anime adaptation")}};
    for (const auto &entry : fields)
        field(series, entry.second, obj.value(entry.first));
    metadata.sections.append(series);

    MetadataNode titles{QStringLiteral("Titles"), {}, {}};
    for (const auto &value : boundedArray(obj.value(QStringLiteral("titles")))) {
        const auto title = value.toObject();
        const QString language = title.value(QStringLiteral("language")).toString(QStringLiteral("Unknown language"));
        auto node = Metadata::text(language, {title.value(QStringLiteral("title")).toString()});
        field(node, QStringLiteral("Traits"), title.value(QStringLiteral("traits")));
        field(node, QStringLiteral("Primary"), title.value(QStringLiteral("is_primary")));
        field(node, QStringLiteral("Note"), title.value(QStringLiteral("note")));
        if (!node.values.isEmpty())
            titles.children.append(node);
    }
    metadata.sections.append(titles);
    MetadataNode publishers{QStringLiteral("Publishers"), {}, {}};
    for (const auto &value : boundedArray(obj.value(QStringLiteral("publishers")))) {
        const auto publisher = value.toObject();
        MetadataNode node{publisher.value(QStringLiteral("name")).toString(QStringLiteral("Publisher")), {}, {}};
        field(node, QStringLiteral("Language"), publisher.value(QStringLiteral("language")));
        field(node, QStringLiteral("Note"), publisher.value(QStringLiteral("note")));
        link(node, QStringLiteral("Publisher page"), publisher.value(QStringLiteral("canonical_url")).toString());
        publishers.children.append(node);
    }
    metadata.sections.append(publishers);

    MetadataNode tags{QStringLiteral("Tags"), {}, {}};
    QMap<int, QJsonObject> tagsById;
    for (const auto &value : boundedArray(obj.value(QStringLiteral("tags")))) {
        const auto tag = value.toObject();
        if (tag.value(QStringLiteral("id")).toInt() > 0)
            tagsById.insert(tag.value(QStringLiteral("id")).toInt(), tag);
    }
    for (const auto &value : boundedArray(obj.value(QStringLiteral("tags")))) {
        const auto tag = value.toObject();
        QStringList path = tag.value(QStringLiteral("name_path")).toString().split(QStringLiteral(" > "), Qt::SkipEmptyParts);
        if (path.isEmpty()) {
            // Older/missing paths: follow available parents, with cycle/depth guards.
            QJsonObject current = tag;
            QSet<int> visited;
            while (!current.isEmpty() && visited.size() < 12) {
                const int id = current.value(QStringLiteral("id")).toInt();
                if (visited.contains(id))
                    break;
                visited.insert(id);
                const QString name = current.value(QStringLiteral("name")).toString();
                if (!name.isEmpty())
                    path.prepend(name);
                current = tagsById.value(current.value(QStringLiteral("parent_id")).toInt());
            }
        }
        if (path.isEmpty() || path.size() > 12)
            continue;
        MetadataNode *parent =
            &category(tags, tag.value(QStringLiteral("is_genre")).toBool() ? QStringLiteral("Genres") : QStringLiteral("Taxonomy"));
        for (const auto &part : path)
            parent = &category(*parent, part);
        field(*parent, QStringLiteral("Description"), tag.value(QStringLiteral("description")));
        field(*parent, QStringLiteral("Relevance"), tag.value(QStringLiteral("weight")));
        field(*parent, QStringLiteral("Spoiler"), tag.value(QStringLiteral("is_spoiler")));
        field(*parent, QStringLiteral("Content rating"), tag.value(QStringLiteral("content_rating")));
        field(*parent, QStringLiteral("Tag ID"), tag.value(QStringLiteral("id")));
        field(*parent, QStringLiteral("Parent ID"), tag.value(QStringLiteral("parent_id")));
        field(*parent, QStringLiteral("Level"), tag.value(QStringLiteral("level")));
        field(*parent, QStringLiteral("Assigned explicitly (is_explicit)"), tag.value(QStringLiteral("is_explicit")));
        field(*parent, QStringLiteral("Merged into tag"), tag.value(QStringLiteral("merged_with")));
        field(*parent, QStringLiteral("Implied by tags"), tag.value(QStringLiteral("implied_by_tag_ids")));
    }
    metadata.sections.append(tags);
    MetadataNode references{QStringLiteral("Sources and links"), {}, {}};
    field(references, QStringLiteral("Upstream source IDs and ratings"), obj.value(QStringLiteral("source")));
    for (const auto &value : boundedArray(obj.value(QStringLiteral("links")))) {
        const auto reference = value.toObject();
        auto &group = category(references, reference.value(QStringLiteral("type")).toString(QStringLiteral("Other")));
        link(group, reference.value(QStringLiteral("name_display")).toString(reference.value(QStringLiteral("name")).toString()),
             reference.value(QStringLiteral("url")).toString());
    }
    field(references, QStringLiteral("Related series"), obj.value(QStringLiteral("relationships")));
    const auto cover = obj.value(QStringLiteral("cover")).toObject();
    link(references, QStringLiteral("Cover image"),
         cover.value(QStringLiteral("x250")).toString(cover.value(QStringLiteral("raw")).toString()), MetadataValue::Kind::Image);
    metadata.sections.append(references);
    metadata.attribution = {QStringLiteral(
        "Data provided by MangaBaka and the upstream providers identified above. Third-party data remains subject to their terms.")};
    if (hasOversizedList(obj) || hasOversizedList(obj.value(QStringLiteral("attributes")).toObject()))
        metadata.attribution.append(QStringLiteral("Additional metadata omitted: lists are limited to 512 entries."));
    return metadata;
}

QStringList ProviderMangaBaka::supportedFormats()
{
    return {QStringLiteral("manga"),  QStringLiteral("novel"), QStringLiteral("manhwa"),
            QStringLiteral("manhua"), QStringLiteral("oel"),   QStringLiteral("other")};
}
QString ProviderMangaBaka::formatLabel(const QString &type)
{
    const QStringList labels = {QStringLiteral("Manga"),  QStringLiteral("Novel"), QStringLiteral("Manhwa"),
                                QStringLiteral("Manhua"), QStringLiteral("OEL"),   QStringLiteral("Other")};
    const int index = supportedFormats().indexOf(type);
    return index < 0 ? type : labels.at(index);
}
QWidget *ProviderMangaBaka::createOptionsWidget(QWidget *parent) const
{
    auto *widget = new QGroupBox(QStringLiteral("%1 formats").arg(name()), parent);
    auto *layout = new QVBoxLayout(widget);
    auto *all = new QCheckBox(QStringLiteral("All formats"), widget);
    all->setObjectName(QStringLiteral("allFormats"));
    all->setChecked(m_formats.isEmpty());
    layout->addWidget(all);
    for (const auto &type : supportedFormats()) {
        auto *check = new QCheckBox(formatLabel(type), widget);
        check->setObjectName(QStringLiteral("format_") + type);
        check->setChecked(m_formats.contains(type));
        check->setEnabled(!all->isChecked());
        connect(all, &QCheckBox::toggled, check, [check](bool checked) { check->setEnabled(!checked); });
        layout->addWidget(check);
    }
    auto *hint =
        new QLabel(QStringLiteral("Applies to new %1 searches only. Selecting no specific formats also means All formats.").arg(name()), widget);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    return widget;
}
void ProviderMangaBaka::saveOptions(QWidget *widget)
{
    auto *all = widget ? widget->findChild<QCheckBox *>(QStringLiteral("allFormats")) : nullptr;
    if (!all)
        return;
    m_formats.clear();
    if (!all->isChecked())
        for (const auto &type : supportedFormats()) {
            auto *check = widget->findChild<QCheckBox *>(QStringLiteral("format_") + type);
            if (check && check->isChecked())
                m_formats.append(type);
        }
    KConfigGroup config(KSharedConfig::openConfig(QStringLiteral("klookuprc")), m_optionsConfigGroup);
    config.writeEntry(QStringLiteral("Formats"), m_formats);
    config.sync();
}
