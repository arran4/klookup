#include "provider_myanimelist.h"
#include <QUrl>
#include <QUrlQuery>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

ProviderMyAnimeList::ProviderMyAnimeList(QObject *parent)
    : SearchProvider(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_reply(nullptr)
{
}

ProviderMyAnimeList::~ProviderMyAnimeList()
{
}

QString ProviderMyAnimeList::name() const
{
    return QStringLiteral("MyAnimeList (via Jikan)");
}

QString ProviderMyAnimeList::id() const
{
    return QStringLiteral("myanimelist");
}

void ProviderMyAnimeList::search(const QString &query)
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

    // We use Jikan (the unofficial MAL API) since MAL's official API requires OAuth tokens
    QUrl url(QStringLiteral("https://api.jikan.moe/v4/anime"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("q"), query);
    q.addQueryItem(QStringLiteral("limit"), QStringLiteral("10"));
    url.setQuery(q);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("KLookup-App"));

    m_reply = m_nam->get(request);

    connect(m_reply, &QNetworkReply::finished, this, [this, reply = QPointer<QNetworkReply>(m_reply)]() {
        if (!reply || reply != m_reply) {
            return;
        }
        this->onReplyFinished(reply);
    });
}

void ProviderMyAnimeList::onReplyFinished(QNetworkReply *reply)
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
    QJsonArray resultsArray = root.value(QStringLiteral("data")).toArray();

    QList<SearchResult> results;
    for (const QJsonValue &val : resultsArray) {
        QJsonObject obj = val.toObject();

        SearchResult res;
        res.id = QString::number(obj.value(QStringLiteral("mal_id")).toInt());
        res.title = obj.value(QStringLiteral("title")).toString();

        QString englishTitle = obj.value(QStringLiteral("title_english")).toString();
        if (!englishTitle.isEmpty()) {
            res.title = englishTitle;
        }

        const QString fullSynopsis = obj.value(QStringLiteral("synopsis")).toString();
        res.description = fullSynopsis.length() > 200 ? fullSynopsis.left(200) + QStringLiteral("...") : fullSynopsis;

        res.url = obj.value(QStringLiteral("url")).toString();
        res.type = QStringLiteral("anime");

        QVariantMap additional;
        additional[QStringLiteral("episodes")] = obj.value(QStringLiteral("episodes")).toInt();
        additional[QStringLiteral("score")] = obj.value(QStringLiteral("score")).toDouble();
        additional[QStringLiteral("status")] = obj.value(QStringLiteral("status")).toString();
        if (!fullSynopsis.isEmpty())
            additional[QStringLiteral("full_synopsis")] = fullSynopsis;
        if (!englishTitle.isEmpty())
            additional[QStringLiteral("title_english")] = englishTitle;
        if (obj.value(QStringLiteral("title")).isString())
            additional[QStringLiteral("title_romaji")] = obj.value(QStringLiteral("title")).toString();
        if (obj.value(QStringLiteral("title_japanese")).isString())
            additional[QStringLiteral("title_japanese")] = obj.value(QStringLiteral("title_japanese")).toString();
        if (obj.value(QStringLiteral("type")).isString())
            additional[QStringLiteral("format")] = obj.value(QStringLiteral("type")).toString();
        if (obj.value(QStringLiteral("duration")).isString())
            additional[QStringLiteral("duration")] = obj.value(QStringLiteral("duration")).toString();
        if (obj.value(QStringLiteral("rating")).isString())
            additional[QStringLiteral("age_rating")] = obj.value(QStringLiteral("rating")).toString();
        if (obj.value(QStringLiteral("scored_by")).isDouble())
            additional[QStringLiteral("scored_by")] = obj.value(QStringLiteral("scored_by")).toInt();
        if (obj.value(QStringLiteral("rank")).isDouble())
            additional[QStringLiteral("rank")] = obj.value(QStringLiteral("rank")).toInt();
        if (obj.value(QStringLiteral("popularity")).isDouble())
            additional[QStringLiteral("popularity")] = obj.value(QStringLiteral("popularity")).toInt();
        if (obj.value(QStringLiteral("season")).isString())
            additional[QStringLiteral("season")] = obj.value(QStringLiteral("season")).toString();
        if (obj.value(QStringLiteral("year")).isDouble())
            additional[QStringLiteral("year")] = obj.value(QStringLiteral("year")).toInt();
        const QString airedStr = obj.value(QStringLiteral("aired")).toObject().value(QStringLiteral("string")).toString();
        if (!airedStr.isEmpty())
            additional[QStringLiteral("aired_string")] = airedStr;
        auto readNamedArray = [&obj](const QString &key) {
            QStringList names;
            for (const QJsonValue &v : obj.value(key).toArray()) {
                const QString n = v.toObject().value(QStringLiteral("name")).toString().trimmed();
                if (!n.isEmpty() && !names.contains(n) && names.size() < 32)
                    names.append(n);
            }
            return names;
        };
        const QStringList studios = readNamedArray(QStringLiteral("studios"));
        if (!studios.isEmpty()) additional[QStringLiteral("studios")] = studios;
        const QStringList genres = readNamedArray(QStringLiteral("genres"));
        if (!genres.isEmpty()) additional[QStringLiteral("genres")] = genres;
        const QStringList themes = readNamedArray(QStringLiteral("themes"));
        if (!themes.isEmpty()) additional[QStringLiteral("themes")] = themes;
        const QStringList demographics = readNamedArray(QStringLiteral("demographics"));
        if (!demographics.isEmpty()) additional[QStringLiteral("demographics")] = demographics;
        const QString cover = obj.value(QStringLiteral("images")).toObject().value(QStringLiteral("jpg")).toObject().value(QStringLiteral("image_url")).toString();
        if (!cover.isEmpty())
            additional[QStringLiteral("cover_url")] = cover;
        additional[QStringLiteral("rawSources")] = QVariantList{
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("jikan_anime_json")},
                {QStringLiteral("label"), QStringLiteral("MyAnimeList / Jikan API JSON")},
                {QStringLiteral("mimeType"), QStringLiteral("application/json")},
                {QStringLiteral("provenance"), res.url},
                {QStringLiteral("content"), QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented))}
            }
        };
        res.additionalData = additional;

        results.append(res);
    }

    emit searchCompleted(id(), results);
}

SearchProvider* ProviderMyAnimeList::clone(QObject *parent) const
{
    auto *copy = new ProviderMyAnimeList(parent);
    copy->setEnabled(isEnabled());
    return copy;
}
