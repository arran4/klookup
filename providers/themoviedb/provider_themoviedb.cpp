#include "provider_themoviedb.h"
#include <QUrl>
#include <QUrlQuery>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>

ProviderTheMovieDB::ProviderTheMovieDB(QObject *parent)
    : SearchProvider(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_reply(nullptr)
{
}

ProviderTheMovieDB::~ProviderTheMovieDB()
{
}

QString ProviderTheMovieDB::name() const
{
    return QStringLiteral("The Movie Database (TMDb)");
}

QString ProviderTheMovieDB::id() const
{
    return QStringLiteral("themoviedb");
}

void ProviderTheMovieDB::setCredentials(const QString &/*username*/, const QString &password)
{
    m_apiKey = password;
}

void ProviderTheMovieDB::search(const QString &query)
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

    if (m_apiKey.isEmpty()) {
        emit searchFailed(id(), QStringLiteral("API Key is missing. Please configure it in Settings."));
        return;
    }

    QUrl url(QStringLiteral("https://api.themoviedb.org/3/search/multi"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("api_key"), m_apiKey);
    q.addQueryItem(QStringLiteral("query"), query);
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

void ProviderTheMovieDB::onReplyFinished(QNetworkReply *reply)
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

        SearchResult res;
        res.id = QString::number(obj.value(QStringLiteral("id")).toInt());

        QString mediaType = obj.value(QStringLiteral("media_type")).toString();
        if (mediaType == QStringLiteral("movie")) {
            res.title = obj.value(QStringLiteral("title")).toString();
            res.type = QStringLiteral("movie");
            res.url = QStringLiteral("https://www.themoviedb.org/movie/") + res.id;
        } else if (mediaType == QStringLiteral("tv")) {
            res.title = obj.value(QStringLiteral("name")).toString();
            res.type = QStringLiteral("tvshow");
            res.url = QStringLiteral("https://www.themoviedb.org/tv/") + res.id;
        } else {
            continue; // Skip persons or others for now
        }

        res.description = obj.value(QStringLiteral("overview")).toString();

        QVariantMap additional;
        additional[QStringLiteral("popularity")] = obj.value(QStringLiteral("popularity")).toDouble();
        if (obj.contains(QStringLiteral("release_date"))) {
            additional[QStringLiteral("release_date")] = obj.value(QStringLiteral("release_date")).toString();
        } else if (obj.contains(QStringLiteral("first_air_date"))) {
            additional[QStringLiteral("first_air_date")] = obj.value(QStringLiteral("first_air_date")).toString();
        }
        const QString origTitle = mediaType == QLatin1String("movie")
                                      ? obj.value(QStringLiteral("original_title")).toString()
                                      : obj.value(QStringLiteral("original_name")).toString();
        if (!origTitle.isEmpty())
            additional[QStringLiteral("original_title")] = origTitle;
        if (obj.value(QStringLiteral("original_language")).isString())
            additional[QStringLiteral("original_language")] = obj.value(QStringLiteral("original_language")).toString();
        if (obj.value(QStringLiteral("vote_average")).isDouble())
            additional[QStringLiteral("vote_average")] = obj.value(QStringLiteral("vote_average")).toDouble();
        if (obj.value(QStringLiteral("vote_count")).isDouble())
            additional[QStringLiteral("vote_count")] = obj.value(QStringLiteral("vote_count")).toInt();
        if (obj.value(QStringLiteral("adult")).toBool())
            additional[QStringLiteral("adult")] = true;
        const QString posterPath = obj.value(QStringLiteral("poster_path")).toString();
        if (QRegularExpression(QStringLiteral("^/[A-Za-z0-9_.-]+\\.(jpg|jpeg|png|webp)$")).match(posterPath).hasMatch())
            additional[QStringLiteral("cover_url")] = QStringLiteral("https://image.tmdb.org/t/p/w342") + posterPath;
        static const QMap<int, QString> kGenres = {
            {12, QStringLiteral("Adventure")}, {14, QStringLiteral("Fantasy")}, {16, QStringLiteral("Animation")},
            {18, QStringLiteral("Drama")}, {27, QStringLiteral("Horror")}, {28, QStringLiteral("Action")},
            {35, QStringLiteral("Comedy")}, {36, QStringLiteral("History")}, {37, QStringLiteral("Western")},
            {53, QStringLiteral("Thriller")}, {80, QStringLiteral("Crime")}, {99, QStringLiteral("Documentary")},
            {878, QStringLiteral("Sci-Fi")}, {9648, QStringLiteral("Mystery")}, {10402, QStringLiteral("Music")},
            {10749, QStringLiteral("Romance")}, {10751, QStringLiteral("Family")}, {10752, QStringLiteral("War")},
            {10759, QStringLiteral("Action & Adventure")}, {10762, QStringLiteral("Kids")}, {10765, QStringLiteral("Sci-Fi & Fantasy")},
            {10768, QStringLiteral("War & Politics")}, {10770, QStringLiteral("TV Movie")},
        };
        QStringList genreNames;
        for (const QJsonValue &gv : obj.value(QStringLiteral("genre_ids")).toArray()) {
            const int gid = gv.toInt(-1);
            if (kGenres.contains(gid) && !genreNames.contains(kGenres.value(gid)))
                genreNames.append(kGenres.value(gid));
        }
        if (!genreNames.isEmpty())
            additional[QStringLiteral("genres")] = genreNames;
        additional[QStringLiteral("rawSources")] = QVariantList{
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("tmdb_json")},
                {QStringLiteral("label"), QStringLiteral("TMDb API JSON")},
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

SearchProvider* ProviderTheMovieDB::clone(QObject *parent) const
{
    ProviderTheMovieDB *cloned = new ProviderTheMovieDB(parent);
    cloned->setEnabled(isEnabled());
    cloned->m_apiKey = m_apiKey;
    return cloned;
}
