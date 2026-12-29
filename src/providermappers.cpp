// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "providermappers.h"
#include "presentationpolicy.h"
#include "structuredpresentationmodel.h"
#include <KLocalizedString>
#include <QDateTime>
#include <QMap>
#include <QTimeZone>

namespace
{
QString formatDecimal(double value, int decimals = 2)
{
    QString s = QString::number(value, 'f', decimals);
    while (s.contains(QLatin1Char('.')) && (s.endsWith(QLatin1Char('0')) || s.endsWith(QLatin1Char('.'))))
        s.chop(1);
    return s;
}

QVariantMap mapMangaDex(const SearchResult &result,
                        const ResultMetadata &metadata,
                        const ResultContent &content,
                        const QString &)
{
    Q_UNUSED(content);
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("attribution"),
                metadata.attribution.isEmpty()
                    ? i18n("Data provided by MangaDex; source references belong to their respective providers.")
                    : metadata.attribution.join(QStringLiteral(" · ")));

    QStringList badges;
    QString originalLang;
    QString status = result.additionalData.value(QStringLiteral("status")).toString();
    QString year = result.additionalData.value(QStringLiteral("year")).toString();
    QString contentRating;
    QString demographic;
    QStringList creators;
    QVariantList altTitles;
    QVariantList synopses;
    QVariantList tagGroups;
    QString coverUrl = result.additionalData.value(QStringLiteral("cover_url")).toString();

    for (const auto &sec : metadata.sections) {
        if (sec.label == QLatin1String("Series")) {
            for (const auto &c : sec.children) {
                const QString val = c.values.isEmpty() ? QString() : c.values.first().text.trimmed();
                if (val.isEmpty()) continue;
                if (c.label == QLatin1String("Status") && status.isEmpty()) status = val;
                else if (c.label == QLatin1String("Year") && year.isEmpty()) year = val;
                else if (c.label == QLatin1String("Original language")) originalLang = val;
                else if (c.label == QLatin1String("Content rating")) contentRating = val;
                else if (c.label == QLatin1String("Demographic")) demographic = val;
            }
        } else if (sec.label == QLatin1String("Titles")) {
            for (const auto &c : sec.children) {
                for (const auto &v : c.values) {
                    const QString text = v.text.trimmed();
                    if (!text.isEmpty())
                        altTitles.append(QVariantMap{{QStringLiteral("lang"), c.label}, {QStringLiteral("text"), text}});
                }
            }
        } else if (sec.label == QLatin1String("Localized synopses")) {
            for (const auto &c : sec.children) {
                QStringList parts;
                for (const auto &v : c.values) {
                    if (!v.text.trimmed().isEmpty())
                        parts.append(v.text.trimmed());
                }
                if (!parts.isEmpty())
                    synopses.append(QVariantMap{{QStringLiteral("lang"), c.label}, {QStringLiteral("text"), parts.join(QStringLiteral("\n\n"))}});
            }
        } else if (sec.label == QLatin1String("Tags")) {
            for (const auto &grp : sec.children) {
                QStringList names;
                for (const auto &tagNode : grp.children) {
                    if (!tagNode.label.isEmpty() && !names.contains(tagNode.label))
                        names.append(tagNode.label);
                }
                if (!names.isEmpty())
                    tagGroups.append(QVariantMap{{QStringLiteral("category"), grp.label}, {QStringLiteral("tags"), names}});
            }
        } else if (sec.label == QLatin1String("Creators and related records")) {
            for (const auto &c : sec.children) {
                if (c.label.compare(QLatin1String("author"), Qt::CaseInsensitive) == 0 ||
                    c.label.compare(QLatin1String("artist"), Qt::CaseInsensitive) == 0) {
                    for (const auto &v : c.values) {
                        const QString entry = QStringLiteral("%1 (%2)").arg(v.text.trimmed(), c.label);
                        if (!v.text.trimmed().isEmpty() && !creators.contains(entry))
                            creators.append(entry);
                    }
                }
            }
        } else if (sec.label == QLatin1String("Sources and links")) {
            for (const auto &c : sec.children) {
                for (const auto &v : c.values) {
                    if (v.kind == MetadataValue::Kind::Image && v.url.isValid() && coverUrl.isEmpty())
                        coverUrl = v.url.toString(QUrl::FullyEncoded);
                }
            }
        }
    }

    badges.append(i18n("Manga"));
    if (!status.isEmpty()) badges.append(status);
    if (!year.isEmpty() && year != QLatin1String("0")) badges.append(year);
    if (!demographic.isEmpty()) badges.append(demographic);
    if (!contentRating.isEmpty()) badges.append(i18n("Content: %1", contentRating));
    if (!originalLang.isEmpty()) badges.append(i18n("Original: %1", originalLang));

    QString description = result.description;
    if (description.isEmpty() && !synopses.isEmpty())
        description = synopses.first().toMap().value(QStringLiteral("text")).toString();

    view.insert(QStringLiteral("description"), description);
    view.insert(QStringLiteral("badges"), badges);
    view.insert(QStringLiteral("artworkUrl"), coverUrl);
    view.insert(QStringLiteral("altTitles"), altTitles);
    view.insert(QStringLiteral("synopses"), synopses);
    view.insert(QStringLiteral("tagGroups"), tagGroups);
    view.insert(QStringLiteral("creators"), creators);

    QVariantList links = StructuredPresentationModel::metadataLinks(metadata);
    QVariantList filteredLinks;
    for (const QVariant &lv : links) {
        const QVariantMap lm = lv.toMap();
        if (lm.value(QStringLiteral("url")).toString() != coverUrl)
            filteredLinks.append(lm);
    }
    if (!result.url.isEmpty()) {
        filteredLinks.prepend(QVariantMap{{QStringLiteral("label"), i18n("MangaDex Page")}, {QStringLiteral("url"), result.url}});
    }
    view.insert(QStringLiteral("externalLinks"), filteredLinks);
    return view;
}

QVariantMap mapMangaUpdates(const SearchResult &result,
                            const ResultMetadata &,
                            const ResultContent &,
                            const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("description"),
                extra.value(QStringLiteral("full_description"), result.description).toString());
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("cover_url")).toString());
    view.insert(QStringLiteral("attribution"), i18n("Data provided by MangaUpdates."));

    QStringList badges;
    const QString fmt = extra.value(QStringLiteral("format")).toString();
    badges.append(fmt.isEmpty() ? i18n("Manga") : fmt);
    const QString year = extra.value(QStringLiteral("year")).toString();
    if (!year.isEmpty()) badges.append(year);
    const QString status = extra.value(QStringLiteral("status")).toString();
    if (!status.isEmpty()) badges.append(status);
    const int latestCh = extra.value(QStringLiteral("latest_chapter")).toInt();
    if (latestCh > 0) badges.append(i18n("Latest ch. %1", latestCh));
    view.insert(QStringLiteral("badges"), badges);

    QVariantList metrics;
    const double rating = extra.value(QStringLiteral("rating")).toDouble();
    const int votes = extra.value(QStringLiteral("rating_votes")).toInt();
    if (rating > 0.0) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Bayesian Rating")},
            {QStringLiteral("value"), QStringLiteral("%1 / 10").arg(formatDecimal(rating, 2))},
            {QStringLiteral("detail"), votes > 0 ? i18n("%1 votes", votes) : QString()},
        });
    }
    const int rank = extra.value(QStringLiteral("rank")).toInt();
    if (rank > 0) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Rank")},
            {QStringLiteral("value"), QStringLiteral("#%1").arg(rank)},
            {QStringLiteral("detail"), QString()},
        });
    }
    view.insert(QStringLiteral("metrics"), metrics);

    QVariantList tagGroups;
    const QStringList genres = extra.value(QStringLiteral("genres")).toStringList();
    if (!genres.isEmpty())
        tagGroups.append(QVariantMap{{QStringLiteral("category"), i18n("Genres")}, {QStringLiteral("tags"), genres}});
    const QStringList categories = extra.value(QStringLiteral("categories")).toStringList();
    if (!categories.isEmpty())
        tagGroups.append(QVariantMap{{QStringLiteral("category"), i18n("Categories")}, {QStringLiteral("tags"), categories}});
    view.insert(QStringLiteral("tagGroups"), tagGroups);

    QVariantList links;
    if (!result.url.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("MangaUpdates Page")}, {QStringLiteral("url"), result.url}});
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}

QVariantMap mapAnimeDetail(const SearchResult &result,
                           const ResultMetadata &,
                           const ResultContent &,
                           const QString &,
                           bool isAniList)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("cover_url")).toString());

    const QString fullDesc = extra.value(QStringLiteral("full_synopsis"),
                                         extra.value(QStringLiteral("full_description"), result.description)).toString();
    view.insert(QStringLiteral("description"), fullDesc);
    view.insert(QStringLiteral("attribution"),
                isAniList ? i18n("Data provided by AniList.co (unofficial GraphQL client).")
                          : i18n("Data provided by MyAnimeList via Jikan API."));

    QStringList altSub;
    const QString romaji = extra.value(QStringLiteral("title_romaji")).toString();
    const QString japanese = extra.value(QStringLiteral("title_japanese")).toString();
    if (!romaji.isEmpty() && romaji != result.title) altSub.append(romaji);
    if (!japanese.isEmpty() && japanese != result.title) altSub.append(japanese);
    view.insert(QStringLiteral("subtitle"), altSub.join(QStringLiteral(" · ")));

    const QString warning = extra.value(QStringLiteral("api_warning")).toString();
    view.insert(QStringLiteral("warning"), warning);

    QStringList badges;
    const QString fmt = extra.value(QStringLiteral("format")).toString();
    badges.append(fmt.isEmpty() ? i18n("Anime") : fmt);
    const QString status = extra.value(QStringLiteral("status")).toString();
    if (!status.isEmpty()) badges.append(status);
    const int episodes = extra.value(QStringLiteral("episodes")).toInt();
    if (episodes > 0) badges.append(i18n("%1 episodes", episodes));
    const QString duration = extra.value(QStringLiteral("duration")).toString();
    if (!duration.isEmpty()) badges.append(duration);
    const QString season = extra.value(QStringLiteral("season")).toString();
    const int year = extra.value(QStringLiteral("year")).toInt();
    if (!season.isEmpty() && year > 0) badges.append(QStringLiteral("%1 %2").arg(season, QString::number(year)));
    else if (year > 0) badges.append(QString::number(year));
    const QString ageRating = extra.value(QStringLiteral("age_rating")).toString();
    if (!ageRating.isEmpty()) badges.append(ageRating);
    view.insert(QStringLiteral("badges"), badges);

    QVariantList metrics;
    const double score = extra.value(QStringLiteral("score")).toDouble();
    if (score > 0.0) {
        if (isAniList) {
            metrics.append(QVariantMap{
                {QStringLiteral("label"), i18n("Score")},
                {QStringLiteral("value"), QStringLiteral("%1 / 100").arg(formatDecimal(score, 0))},
                {QStringLiteral("detail"), QString()},
            });
        } else {
            const int scoredBy = extra.value(QStringLiteral("scored_by")).toInt();
            metrics.append(QVariantMap{
                {QStringLiteral("label"), i18n("Score")},
                {QStringLiteral("value"), QStringLiteral("%1 / 10").arg(formatDecimal(score, 2))},
                {QStringLiteral("detail"), scoredBy > 0 ? i18n("%1 votes", scoredBy) : QString()},
            });
        }
    }
    const int rank = extra.value(QStringLiteral("rank")).toInt();
    if (rank > 0) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Rank")},
            {QStringLiteral("value"), QStringLiteral("#%1").arg(rank)},
            {QStringLiteral("detail"), QString()},
        });
    }
    const int popularity = extra.value(QStringLiteral("popularity")).toInt();
    if (popularity > 0) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Popularity")},
            {QStringLiteral("value"), QStringLiteral("#%1").arg(popularity)},
            {QStringLiteral("detail"), QString()},
        });
    }
    view.insert(QStringLiteral("metrics"), metrics);

    QVariantList facts;
    const QString aired = extra.value(QStringLiteral("aired_string")).toString();
    if (!aired.isEmpty())
        facts.append(QVariantMap{{QStringLiteral("label"), i18n("Aired")}, {QStringLiteral("value"), aired}});
    const QStringList studios = extra.value(QStringLiteral("studios")).toStringList();
    if (!studios.isEmpty())
        facts.append(QVariantMap{{QStringLiteral("label"), i18n("Studios")}, {QStringLiteral("value"), studios.join(QStringLiteral(", "))}});
    view.insert(QStringLiteral("facts"), facts);

    QVariantList tagGroups;
    const QStringList genres = extra.value(QStringLiteral("genres")).toStringList();
    if (!genres.isEmpty())
        tagGroups.append(QVariantMap{{QStringLiteral("category"), i18n("Genres")}, {QStringLiteral("tags"), genres}});
    const QStringList themes = extra.value(QStringLiteral("themes")).toStringList();
    if (!themes.isEmpty())
        tagGroups.append(QVariantMap{{QStringLiteral("category"), i18n("Themes")}, {QStringLiteral("tags"), themes}});
    const QStringList demographics = extra.value(QStringLiteral("demographics")).toStringList();
    if (!demographics.isEmpty())
        tagGroups.append(QVariantMap{{QStringLiteral("category"), i18n("Demographics")}, {QStringLiteral("tags"), demographics}});
    view.insert(QStringLiteral("tagGroups"), tagGroups);

    QVariantList links;
    if (!result.url.isEmpty())
        links.append(QVariantMap{
            {QStringLiteral("label"), isAniList ? i18n("AniList Page") : i18n("MyAnimeList Page")},
            {QStringLiteral("url"), result.url},
        });
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}

QVariantMap mapTmdb(const SearchResult &result, const ResultMetadata &, const ResultContent &, const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("description"), result.description);
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("cover_url")).toString());
    view.insert(QStringLiteral("attribution"), i18n("This product uses the TMDB API but is not endorsed or certified by TMDB."));

    const QString origTitle = extra.value(QStringLiteral("original_title")).toString();
    const QString origLang = extra.value(QStringLiteral("original_language")).toString();
    QStringList sub;
    if (!origTitle.isEmpty() && origTitle != result.title) sub.append(origTitle);
    if (!origLang.isEmpty()) sub.append(i18n("Language: %1", origLang));
    view.insert(QStringLiteral("subtitle"), sub.join(QStringLiteral(" · ")));

    QStringList badges;
    badges.append(result.type == QLatin1String("tvshow") ? i18n("TV Show") : i18n("Movie"));
    const QString relDate = extra.value(QStringLiteral("release_date"), extra.value(QStringLiteral("first_air_date"))).toString();
    if (!relDate.isEmpty()) badges.append(relDate);
    if (extra.value(QStringLiteral("adult")).toBool()) badges.append(i18n("Adult"));
    view.insert(QStringLiteral("badges"), badges);

    QVariantList metrics;
    const double voteAvg = extra.value(QStringLiteral("vote_average")).toDouble();
    const int voteCount = extra.value(QStringLiteral("vote_count")).toInt();
    if (voteAvg > 0.0) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Rating")},
            {QStringLiteral("value"), QStringLiteral("%1 / 10").arg(formatDecimal(voteAvg, 1))},
            {QStringLiteral("detail"), voteCount > 0 ? i18n("%1 votes", voteCount) : QString()},
        });
    }
    const double pop = extra.value(QStringLiteral("popularity")).toDouble();
    if (pop > 0.0) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Popularity")},
            {QStringLiteral("value"), formatDecimal(pop, 1)},
            {QStringLiteral("detail"), QString()},
        });
    }
    view.insert(QStringLiteral("metrics"), metrics);
    view.insert(QStringLiteral("genres"), extra.value(QStringLiteral("genres")).toStringList());

    QVariantList links;
    if (!result.url.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("TMDB Page")}, {QStringLiteral("url"), result.url}});
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}

QVariantMap mapOmdb(const SearchResult &result, const ResultMetadata &, const ResultContent &, const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("description"), extra.value(QStringLiteral("plot"), result.description).toString());
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("cover_url")).toString());
    view.insert(QStringLiteral("attribution"), i18n("Data provided by OMDb / IMDb."));

    QStringList badges;
    if (!result.type.isEmpty()) badges.append(result.type);
    const QString year = extra.value(QStringLiteral("year")).toString();
    if (!year.isEmpty()) badges.append(year);
    const QString rated = extra.value(QStringLiteral("rated")).toString();
    if (!rated.isEmpty()) badges.append(rated);
    const QString runtime = extra.value(QStringLiteral("runtime")).toString();
    if (!runtime.isEmpty()) badges.append(runtime);
    const QString imdbId = extra.value(QStringLiteral("imdb_id"), result.id).toString();
    if (!imdbId.isEmpty()) badges.append(imdbId);
    view.insert(QStringLiteral("badges"), badges);

    QVariantList metrics;
    const QString imdbRating = extra.value(QStringLiteral("imdb_rating")).toString();
    if (!imdbRating.isEmpty())
        metrics.append(QVariantMap{{QStringLiteral("label"), i18n("IMDb")}, {QStringLiteral("value"), imdbRating + QStringLiteral(" / 10")}, {QStringLiteral("detail"), QString()}});
    const QString metascore = extra.value(QStringLiteral("metascore")).toString();
    if (!metascore.isEmpty())
        metrics.append(QVariantMap{{QStringLiteral("label"), i18n("Metascore")}, {QStringLiteral("value"), metascore + QStringLiteral(" / 100")}, {QStringLiteral("detail"), QString()}});
    view.insert(QStringLiteral("metrics"), metrics);

    QVariantList facts;
    const QString director = extra.value(QStringLiteral("director")).toString();
    if (!director.isEmpty()) facts.append(QVariantMap{{QStringLiteral("label"), i18n("Director")}, {QStringLiteral("value"), director}});
    const QString actors = extra.value(QStringLiteral("actors")).toString();
    if (!actors.isEmpty()) facts.append(QVariantMap{{QStringLiteral("label"), i18n("Cast")}, {QStringLiteral("value"), actors}});
    view.insert(QStringLiteral("facts"), facts);

    const QString genreRaw = extra.value(QStringLiteral("genre")).toString();
    if (!genreRaw.isEmpty()) {
        QStringList genres;
        for (const QString &g : genreRaw.split(QLatin1Char(','), Qt::SkipEmptyParts))
            genres.append(g.trimmed());
        view.insert(QStringLiteral("genres"), genres);
    }

    QVariantList links;
    if (!result.url.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("IMDb Page")}, {QStringLiteral("url"), result.url}});
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}

QVariantMap mapTvMaze(const SearchResult &result, const ResultMetadata &, const ResultContent &, const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("description"), extra.value(QStringLiteral("full_summary"), result.description).toString());
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("cover_url")).toString());
    view.insert(QStringLiteral("attribution"), i18n("Data provided by TVMaze.com."));

    QStringList badges;
    badges.append(i18n("TV Show"));
    const QString status = extra.value(QStringLiteral("status")).toString();
    if (!status.isEmpty()) badges.append(status);
    const QString lang = extra.value(QStringLiteral("language")).toString();
    if (!lang.isEmpty()) badges.append(lang);
    const QString premiered = extra.value(QStringLiteral("premiered")).toString();
    const QString ended = extra.value(QStringLiteral("ended")).toString();
    if (!premiered.isEmpty() && !ended.isEmpty()) badges.append(QStringLiteral("%1 – %2").arg(premiered, ended));
    else if (!premiered.isEmpty()) badges.append(premiered);
    const int runtime = extra.value(QStringLiteral("runtime")).toInt();
    if (runtime > 0) badges.append(i18n("%1 min", runtime));
    view.insert(QStringLiteral("badges"), badges);

    QVariantList metrics;
    const double rating = extra.value(QStringLiteral("rating")).toDouble();
    if (rating > 0.0)
        metrics.append(QVariantMap{{QStringLiteral("label"), i18n("Rating")}, {QStringLiteral("value"), QStringLiteral("%1 / 10").arg(formatDecimal(rating, 1))}, {QStringLiteral("detail"), QString()}});
    view.insert(QStringLiteral("metrics"), metrics);

    QVariantList sched;
    const QString network = extra.value(QStringLiteral("network")).toString();
    if (!network.isEmpty())
        sched.append(QVariantMap{{QStringLiteral("label"), i18n("Network")}, {QStringLiteral("value"), network}});
    const QStringList days = extra.value(QStringLiteral("schedule_days")).toStringList();
    const QString time = extra.value(QStringLiteral("schedule_time")).toString();
    if (!days.isEmpty() || !time.isEmpty()) {
        const QString combined = QStringList{days.join(QStringLiteral(", ")), time}.join(QStringLiteral(" ")).trimmed();
        sched.append(QVariantMap{{QStringLiteral("label"), i18n("Schedule")}, {QStringLiteral("value"), combined}});
    }
    view.insert(QStringLiteral("scheduleFacts"), sched);
    view.insert(QStringLiteral("genres"), extra.value(QStringLiteral("genres")).toStringList());

    QVariantList links;
    const QString official = extra.value(QStringLiteral("official_site")).toString();
    if (!official.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("Official Website")}, {QStringLiteral("url"), official}});
    if (!result.url.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("TVMaze Page")}, {QStringLiteral("url"), result.url}});
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}

QVariantMap mapOpenLibrary(const SearchResult &result, const ResultMetadata &, const ResultContent &, const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("cover_url")).toString());
    view.insert(QStringLiteral("attribution"), i18n("Data provided by Open Library / Internet Archive."));

    const QStringList authors = extra.value(QStringLiteral("authors")).toStringList();
    view.insert(QStringLiteral("subtitle"), authors.isEmpty() ? QString() : i18n("By %1", authors.join(QStringLiteral(", "))));

    QStringList badges;
    badges.append(i18n("Book"));
    const int year = extra.value(QStringLiteral("first_publish_year")).toInt();
    if (year > 0) badges.append(i18n("First published %1", year));
    const int editions = extra.value(QStringLiteral("edition_count")).toInt();
    if (editions > 0) badges.append(i18n("%1 editions", editions));
    view.insert(QStringLiteral("badges"), badges);

    QVariantList facts;
    const QStringList pubs = extra.value(QStringLiteral("publishers")).toStringList();
    if (!pubs.isEmpty())
        facts.append(QVariantMap{{QStringLiteral("label"), i18n("Publishers")}, {QStringLiteral("value"), pubs.join(QStringLiteral(", "))}});
    const QStringList langs = extra.value(QStringLiteral("languages")).toStringList();
    if (!langs.isEmpty())
        facts.append(QVariantMap{{QStringLiteral("label"), i18n("Languages")}, {QStringLiteral("value"), langs.join(QStringLiteral(", "))}});
    const QStringList isbns = extra.value(QStringLiteral("isbns")).toStringList();
    if (!isbns.isEmpty())
        facts.append(QVariantMap{{QStringLiteral("label"), i18n("ISBN")}, {QStringLiteral("value"), isbns.join(QStringLiteral(", "))}});
    view.insert(QStringLiteral("facts"), facts);
    view.insert(QStringLiteral("subjects"), extra.value(QStringLiteral("subjects")).toStringList());

    QVariantList links;
    if (!result.url.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("Open Library Page")}, {QStringLiteral("url"), result.url}});
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}

QVariantMap mapGitHub(const SearchResult &result, const ResultMetadata &, const ResultContent &, const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("description"), result.description);
    view.insert(QStringLiteral("attribution"), i18n("Data provided by GitHub REST API."));

    QStringList badges;
    badges.append(i18n("Repository"));
    const QString lang = extra.value(QStringLiteral("language")).toString();
    if (!lang.isEmpty()) badges.append(lang);
    const QString license = extra.value(QStringLiteral("license")).toString();
    if (!license.isEmpty()) badges.append(license);
    const QString status = extra.value(QStringLiteral("status")).toString();
    if (!status.isEmpty()) {
        for (const QString &flag : status.split(QLatin1Char(','), Qt::SkipEmptyParts))
            badges.append(flag.trimmed());
    }
    view.insert(QStringLiteral("badges"), badges);

    QVariantList metrics;
    auto addCount = [&](const QString &label, const QString &key) {
        if (extra.contains(key)) {
            metrics.append(QVariantMap{
                {QStringLiteral("label"), label},
                {QStringLiteral("value"), QString::number(extra.value(key).toInt())},
                {QStringLiteral("detail"), QString()},
            });
        }
    };
    addCount(i18n("Stars"), QStringLiteral("stars"));
    addCount(i18n("Forks"), QStringLiteral("forks"));
    addCount(i18n("Open Issues"), QStringLiteral("openIssues"));
    addCount(i18n("Watchers"), QStringLiteral("watchers"));
    view.insert(QStringLiteral("metrics"), metrics);

    QVariantList facts;
    const QString updated = extra.value(QStringLiteral("updatedAt")).toString();
    if (!updated.isEmpty()) facts.append(QVariantMap{{QStringLiteral("label"), i18n("Updated")}, {QStringLiteral("value"), updated}});
    const QString pushed = extra.value(QStringLiteral("pushedAt")).toString();
    if (!pushed.isEmpty()) facts.append(QVariantMap{{QStringLiteral("label"), i18n("Last pushed")}, {QStringLiteral("value"), pushed}});
    view.insert(QStringLiteral("facts"), facts);
    view.insert(QStringLiteral("topics"), extra.value(QStringLiteral("topics")).toStringList());

    QVariantList links;
    if (!result.url.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("GitHub Repository")}, {QStringLiteral("url"), result.url}});
    const QString homepage = extra.value(QStringLiteral("homepage")).toString();
    if (!homepage.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("Homepage")}, {QStringLiteral("url"), homepage}});
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}

QVariantMap mapSpotify(const SearchResult &result, const ResultMetadata &metadata, const ResultContent &, const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("artwork_url")).toString());
    view.insert(QStringLiteral("attribution"),
                metadata.attribution.isEmpty() ? i18n("Data provided by Spotify Web API.")
                                               : metadata.attribution.join(QStringLiteral(" · ")));

    QStringList badges;
    if (!result.type.isEmpty()) badges.append(result.type);
    QVariantList facts;
    QStringList genres;
    const QString genresRaw = extra.value(QStringLiteral("genres")).toString();
    if (!genresRaw.isEmpty()) {
        for (const QString &g : genresRaw.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString trimmed = g.trimmed();
            if (!trimmed.isEmpty() && !genres.contains(trimmed))
                genres.append(trimmed);
        }
    }
    QStringList tracks;
    QStringList subtitleParts;

    for (const auto &sec : metadata.sections) {
        if (sec.label == QLatin1String("Overview")) {
            for (const auto &c : sec.children) {
                QStringList vals;
                for (const auto &v : c.values)
                    if (!v.text.trimmed().isEmpty()) vals.append(v.text.trimmed());
                if (!vals.isEmpty())
                    facts.append(QVariantMap{{QStringLiteral("label"), c.label}, {QStringLiteral("value"), vals.join(QStringLiteral(", "))}});
            }
        } else if (sec.label == QLatin1String("Associations")) {
            for (const auto &c : sec.children) {
                if (c.label == QLatin1String("Genres")) {
                    for (const auto &v : c.values) {
                        const QString g = v.text.trimmed();
                        if (!g.isEmpty() && !genres.contains(g))
                            genres.append(g);
                    }
                } else if (c.label == QLatin1String("Album")) {
                    if (!c.values.isEmpty())
                        subtitleParts.append(c.values.first().text.trimmed());
                } else if (!c.label.isEmpty() && !subtitleParts.contains(c.label)) {
                    subtitleParts.append(c.label);
                }
            }
        } else if (sec.label == QLatin1String("Tracks")) {
            for (const auto &c : sec.children) {
                QString line = c.label;
                if (!c.values.isEmpty() && !c.values.first().text.trimmed().isEmpty())
                    line += QStringLiteral(" — ") + c.values.first().text.trimmed();
                if (!line.isEmpty())
                    tracks.append(line);
            }
        }
    }

    view.insert(QStringLiteral("subtitle"), subtitleParts.join(QStringLiteral(" · ")));
    view.insert(QStringLiteral("badges"), badges);
    view.insert(QStringLiteral("facts"), facts);
    view.insert(QStringLiteral("genres"), genres);
    view.insert(QStringLiteral("tracks"), tracks);

    QVariantList links = StructuredPresentationModel::metadataLinks(metadata);
    QVariantList filtered;
    const QString artUrl = extra.value(QStringLiteral("artwork_url")).toString();
    for (const QVariant &lv : links) {
        const QVariantMap lm = lv.toMap();
        if (lm.value(QStringLiteral("url")).toString() != artUrl)
            filtered.append(lm);
    }
    if (!result.url.isEmpty()) {
        bool hasCanonical = false;
        for (const QVariant &lv : filtered) {
            if (lv.toMap().value(QStringLiteral("url")).toString() == result.url) {
                hasCanonical = true;
                break;
            }
        }
        if (!hasCanonical)
            filtered.prepend(QVariantMap{{QStringLiteral("label"), i18n("Open in Spotify")}, {QStringLiteral("url"), result.url}});
    }
    view.insert(QStringLiteral("externalLinks"), filtered);
    return view;
}

QVariantMap mapCheapShark(const SearchResult &result, const ResultMetadata &, const ResultContent &, const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("cover_url")).toString());
    view.insert(QStringLiteral("attribution"), i18n("PC game deal data provided by CheapShark (USD)."));

    QStringList badges;
    badges.append(i18n("PC Game Deal"));
    const QString store = extra.value(QStringLiteral("store")).toString();
    if (!store.isEmpty()) badges.append(store);
    const int meta = extra.value(QStringLiteral("metacritic_score")).toInt();
    if (meta > 0) badges.append(i18n("Metacritic %1", meta));
    view.insert(QStringLiteral("badges"), badges);

    QVariantList metrics;
    if (extra.contains(QStringLiteral("sale_price_usd"))) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Sale Price")},
            {QStringLiteral("value"), QStringLiteral("USD %1").arg(QString::number(extra.value(QStringLiteral("sale_price_usd")).toDouble(), 'f', 2))},
            {QStringLiteral("detail"), QString()},
        });
    }
    if (extra.contains(QStringLiteral("regular_price_usd"))) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Regular")},
            {QStringLiteral("value"), QStringLiteral("USD %1").arg(QString::number(extra.value(QStringLiteral("regular_price_usd")).toDouble(), 'f', 2))},
            {QStringLiteral("detail"), QString()},
        });
    }
    const double savings = extra.value(QStringLiteral("savings_percent")).toDouble();
    if (savings > 0.0) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Savings")},
            {QStringLiteral("value"), QStringLiteral("%1%").arg(formatDecimal(savings, 0))},
            {QStringLiteral("detail"), QString()},
        });
    }
    if (extra.contains(QStringLiteral("lowest_price_usd"))) {
        metrics.append(QVariantMap{
            {QStringLiteral("label"), i18n("Lowest Recorded")},
            {QStringLiteral("value"), QStringLiteral("USD %1").arg(QString::number(extra.value(QStringLiteral("lowest_price_usd")).toDouble(), 'f', 2))},
            {QStringLiteral("detail"), QString()},
        });
    }
    view.insert(QStringLiteral("metrics"), metrics);

    QVariantList facts;
    const qint64 relTs = extra.value(QStringLiteral("release_timestamp")).toLongLong();
    if (relTs > 0) {
        const QString dateStr = QDateTime::fromSecsSinceEpoch(relTs, QTimeZone::UTC).date().toString(Qt::ISODate);
        facts.append(QVariantMap{{QStringLiteral("label"), i18n("Release Date")}, {QStringLiteral("value"), dateStr}});
    }
    if (!store.isEmpty())
        facts.append(QVariantMap{{QStringLiteral("label"), i18n("Store")}, {QStringLiteral("value"), store}});
    view.insert(QStringLiteral("facts"), facts);

    QVariantList links;
    if (!result.url.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("Open CheapShark Deal")}, {QStringLiteral("url"), result.url}});
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}

QVariantMap mapLyricsOvh(const SearchResult &result, const ResultMetadata &, const ResultContent &, const QString &)
{
    const auto &extra = result.additionalData;
    QVariantMap view;
    view.insert(QStringLiteral("title"), result.title);
    view.insert(QStringLiteral("canonicalUrl"), result.url);
    view.insert(QStringLiteral("artworkUrl"), extra.value(QStringLiteral("cover_url")).toString());
    view.insert(QStringLiteral("attribution"), i18n("Song suggestions provided by Lyrics.ovh / Deezer."));

    const QString artist = extra.value(QStringLiteral("artist")).toString();
    view.insert(QStringLiteral("subtitle"), artist);

    QStringList badges;
    badges.append(i18n("Song"));
    if (extra.value(QStringLiteral("explicit_lyrics")).toBool())
        badges.append(i18n("Explicit"));
    const int dur = extra.value(QStringLiteral("duration")).toInt();
    if (dur > 0) {
        badges.append(QStringLiteral("%1:%2").arg(dur / 60).arg(dur % 60, 2, 10, QLatin1Char('0')));
    }
    view.insert(QStringLiteral("badges"), badges);

    QVariantList facts;
    if (!artist.isEmpty()) facts.append(QVariantMap{{QStringLiteral("label"), i18n("Artist")}, {QStringLiteral("value"), artist}});
    const QString album = extra.value(QStringLiteral("album")).toString();
    if (!album.isEmpty()) facts.append(QVariantMap{{QStringLiteral("label"), i18n("Album")}, {QStringLiteral("value"), album}});
    view.insert(QStringLiteral("facts"), facts);

    QVariantList links;
    if (!result.url.isEmpty())
        links.append(QVariantMap{{QStringLiteral("label"), i18n("Open on Deezer")}, {QStringLiteral("url"), result.url}});
    view.insert(QStringLiteral("externalLinks"), links);
    return view;
}
} // namespace

void ProviderMappers::registerBuiltinExperimentalSpecs()
{
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("mangadex");
        spec.providerId = QStringLiteral("mangadex");
        spec.displayName = i18n("MangaDex (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/MangaDexView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("manga")};
        spec.mapper = mapMangaDex;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("mangaupdates");
        spec.providerId = QStringLiteral("mangaupdates");
        spec.displayName = i18n("MangaUpdates (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/MangaUpdatesView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("manga")};
        spec.mapper = mapMangaUpdates;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("myanimelist");
        spec.providerId = QStringLiteral("myanimelist");
        spec.displayName = i18n("MyAnimeList (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/AnimeDetailView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("anime")};
        spec.mapper = [](const SearchResult &r, const ResultMetadata &m, const ResultContent &c, const QString &p) {
            return mapAnimeDetail(r, m, c, p, false);
        };
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("anilist");
        spec.providerId = QStringLiteral("anilist");
        spec.displayName = i18n("AniList (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/AnimeDetailView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("anime")};
        spec.mapper = [](const SearchResult &r, const ResultMetadata &m, const ResultContent &c, const QString &p) {
            return mapAnimeDetail(r, m, c, p, true);
        };
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("themoviedb");
        spec.providerId = QStringLiteral("themoviedb");
        spec.displayName = i18n("TheMovieDB (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/ScreenMediaView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("movie"), QStringLiteral("tvshow")};
        spec.mapper = mapTmdb;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("omdb");
        spec.providerId = QStringLiteral("omdb");
        spec.displayName = i18n("OMDb (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/ScreenMediaView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("movie"), QStringLiteral("series")};
        spec.mapper = mapOmdb;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("tvmaze");
        spec.providerId = QStringLiteral("tvmaze");
        spec.displayName = i18n("TVMaze (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/TvMazeView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("tvshow")};
        spec.mapper = mapTvMaze;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("openlibrary");
        spec.providerId = QStringLiteral("openlibrary");
        spec.displayName = i18n("OpenLibrary (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/BookDetailView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("book")};
        spec.mapper = mapOpenLibrary;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("github");
        spec.providerId = QStringLiteral("github");
        spec.displayName = i18n("GitHub (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/GitHubRepoView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("repository")};
        spec.mapper = mapGitHub;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("spotify");
        spec.providerId = QStringLiteral("spotify");
        spec.displayName = i18n("Spotify (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/SpotifyView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("track"), QStringLiteral("album"), QStringLiteral("artist"), QStringLiteral("playlist")};
        spec.mapper = mapSpotify;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("cheapshark");
        spec.providerId = QStringLiteral("cheapshark");
        spec.displayName = i18n("CheapShark (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/DealPricingView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("game")};
        spec.mapper = mapCheapShark;
        PresentationRegistry::registerSpec(std::move(spec));
    }
    {
        ProviderPresentationSpec spec;
        spec.id = QStringLiteral("lyrics_ovh");
        spec.providerId = QStringLiteral("lyrics_ovh");
        spec.displayName = i18n("Lyrics.ovh (Experimental QML)");
        spec.qmlResource = QStringLiteral("qrc:/klookup/qml/SongSuggestionView.qml");
        spec.tier = PresentationTier::Experimental;
        spec.resultTypes = {QStringLiteral("song")};
        spec.mapper = mapLyricsOvh;
        PresentationRegistry::registerSpec(std::move(spec));
    }
}
