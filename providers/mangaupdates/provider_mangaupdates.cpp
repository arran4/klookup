#include "provider_mangaupdates.h"
#include <QUrl>
#include <QUrlQuery>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

ProviderMangaUpdates::ProviderMangaUpdates(QObject *parent)
    : SearchProvider(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_reply(nullptr)
{
}

ProviderMangaUpdates::~ProviderMangaUpdates()
{
}

QString ProviderMangaUpdates::name() const
{
    return QStringLiteral("MangaUpdates");
}

QString ProviderMangaUpdates::id() const
{
    return QStringLiteral("mangaupdates");
}

void ProviderMangaUpdates::search(const QString &query)
{
    if (m_reply) {
        QPointer<QNetworkReply> oldReply = m_reply;
        m_reply = nullptr;
        oldReply->disconnect(this);
        if (oldReply->isRunning()) {
            oldReply->abort();
        }
        oldReply->deleteLater();
    }

    QUrl url(QStringLiteral("https://api.mangaupdates.com/v1/series/search"));

    QJsonObject requestBody;
    requestBody.insert(QStringLiteral("search"), query);

    QJsonDocument doc(requestBody);
    QByteArray data = doc.toJson();

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KLookup-App"));

    m_reply = m_nam->post(request, data);

    connect(m_reply, &QNetworkReply::finished, this, [this, reply = QPointer<QNetworkReply>(m_reply)]() {
        if (!reply || reply != m_reply) {
            return;
        }
        this->onReplyFinished(reply);
    });
}

void ProviderMangaUpdates::onReplyFinished(QNetworkReply *reply)
{
    if (m_reply == reply) {
        m_reply = nullptr;
    }

    reply->deleteLater();



    if (reply->error() != QNetworkReply::NoError || !reply->isReadable()) {
        emit searchFailed(id(), reply->error() == QNetworkReply::NoError ? QStringLiteral("Provider reply closed before completion") : reply->errorString());
        return;
    }

    QByteArray data = reply->readAll();

    QJsonParseError error;
    QJsonDocument doc = QJsonDocument::fromJson(data, &error);

    if (error.error != QJsonParseError::NoError) {
        emit searchFailed(id(), QStringLiteral("Failed to parse JSON response"));
        return;
    }

    QJsonObject root = doc.object();
    QJsonArray resultsArray = root.value(QStringLiteral("results")).toArray();

    QList<SearchResult> results;
    for (const QJsonValue &val : resultsArray) {
        QJsonObject obj = val.toObject();
        QJsonObject record = obj.value(QStringLiteral("record")).toObject();

        SearchResult res;
        res.id = record.value(QStringLiteral("series_id")).toVariant().toString();
        res.title = record.value(QStringLiteral("title")).toString();
        const QString fullDesc = record.value(QStringLiteral("description")).toString();
        res.description = fullDesc.length() > 200 ? fullDesc.left(200) + QStringLiteral("...") : fullDesc;
        res.url = QStringLiteral("https://www.mangaupdates.com/series.html?id=") + res.id;
        res.type = QStringLiteral("manga");

        QVariantMap additional;
        additional[QStringLiteral("year")] = record.value(QStringLiteral("year")).toString();
        additional[QStringLiteral("rating")] = record.value(QStringLiteral("bayesian_rating")).toDouble();
        if (!fullDesc.isEmpty())
            additional[QStringLiteral("full_description")] = fullDesc;
        if (record.value(QStringLiteral("type")).isString())
            additional[QStringLiteral("format")] = record.value(QStringLiteral("type")).toString();
        if (record.value(QStringLiteral("latest_chapter")).isDouble())
            additional[QStringLiteral("latest_chapter")] = record.value(QStringLiteral("latest_chapter")).toInt();
        if (record.value(QStringLiteral("rating_votes")).isDouble())
            additional[QStringLiteral("rating_votes")] = record.value(QStringLiteral("rating_votes")).toInt();
        if (record.value(QStringLiteral("status")).isString())
            additional[QStringLiteral("status")] = record.value(QStringLiteral("status")).toString();
        const QJsonObject rankObj = record.value(QStringLiteral("rank")).toObject();
        if (rankObj.value(QStringLiteral("position")).toObject().value(QStringLiteral("year")).isDouble())
            additional[QStringLiteral("rank")] = rankObj.value(QStringLiteral("position")).toObject().value(QStringLiteral("year")).toInt();
        QStringList genres;
        for (const QJsonValue &gv : record.value(QStringLiteral("genres")).toArray()) {
            const QString g = gv.isObject() ? gv.toObject().value(QStringLiteral("genre")).toString().trimmed() : gv.toString().trimmed();
            if (!g.isEmpty() && !genres.contains(g) && genres.size() < 40)
                genres.append(g);
        }
        if (!genres.isEmpty())
            additional[QStringLiteral("genres")] = genres;
        QStringList categories;
        for (const QJsonValue &cv : record.value(QStringLiteral("categories")).toArray()) {
            const QString c = cv.isObject() ? cv.toObject().value(QStringLiteral("category")).toString().trimmed() : cv.toString().trimmed();
            if (!c.isEmpty() && !categories.contains(c) && categories.size() < 60)
                categories.append(c);
        }
        if (!categories.isEmpty())
            additional[QStringLiteral("categories")] = categories;
        const QString thumb = record.value(QStringLiteral("image")).toObject().value(QStringLiteral("url")).toObject().value(QStringLiteral("thumb")).toString();
        if (!thumb.isEmpty())
            additional[QStringLiteral("cover_url")] = thumb;
        additional[QStringLiteral("rawSources")] = QVariantList{
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("mangaupdates_json")},
                {QStringLiteral("label"), QStringLiteral("MangaUpdates API JSON")},
                {QStringLiteral("mimeType"), QStringLiteral("application/json")},
                {QStringLiteral("provenance"), res.url},
                {QStringLiteral("content"), QString::fromUtf8(QJsonDocument(record).toJson(QJsonDocument::Indented))}
            }
        };
        res.additionalData = additional;

        results.append(res);
    }

    emit searchCompleted(id(), results);
}

SearchProvider* ProviderMangaUpdates::clone(QObject *parent) const
{
    auto *copy = new ProviderMangaUpdates(parent);
    copy->setEnabled(isEnabled());
    return copy;
}
