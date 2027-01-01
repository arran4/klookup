// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mangabakaexperimentalmodel.h"
#include "languagepreferences.h"
#include "structuredpresentationmodel.h"
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QBuffer>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QImage>
#include <QMap>
#include <QNetworkRequest>
#include <QSet>
#include <QTimer>
#include <QUrl>
#include <algorithm>

namespace
{

constexpr int kMaxArtworkBytes = 4 * 1024 * 1024;
constexpr int kMaxArtworkDimension = 2048;
constexpr int kArtworkTimeoutMs = 15000;

QHash<QString, MangaBakaExperimentalModel::DisplayPreferences> &sessionPerResultPrefs()
{
    static QHash<QString, MangaBakaExperimentalModel::DisplayPreferences> map;
    return map;
}

bool groupHasDisplayPrefs(const KConfigGroup &group)
{
    if (!group.exists())
        return false;
    static const char *const keys[] = {
        "ExpandAlternateTitles",
        "MinimumTagWeight",
        "IncludeUnweightedTags",
        "ShowLowerTagTiers",
        "ShowImpliedTags",
        "RevealSpoilers",
        "AutoLoadArtwork",
        "ArtworkPolicy",
        "CompactLayout",
    };
    for (const char *k : keys) {
        if (group.hasKey(k))
            return true;
    }
    return false;
}

MangaBakaExperimentalModel::DisplayPreferences readPrefsGroup(const KConfigGroup &group,
                                                            const MangaBakaExperimentalModel::DisplayPreferences &fallback)
{
    MangaBakaExperimentalModel::DisplayPreferences prefs = fallback;
    prefs.expandAlternateTitles = group.readEntry(QStringLiteral("ExpandAlternateTitles"), fallback.expandAlternateTitles);
    if (group.hasKey(QStringLiteral("MinimumTagWeight"))) {
        const QString weight = group.readEntry(QStringLiteral("MinimumTagWeight"), fallback.minimumTagWeight);
        // An explicit "inherit" retains the provider group and its other choices,
        // while allowing the tag threshold itself to follow the global default.
        if (weight != QLatin1String("inherit"))
            prefs.minimumTagWeight = MangaBakaExperimentalModel::normalizeMinimumWeight(weight);
    } else if (group.hasKey(QStringLiteral("ShowLowerTagTiers"))) {
        prefs.minimumTagWeight = group.readEntry(QStringLiteral("ShowLowerTagTiers"), false)
                                     ? QStringLiteral("all")
                                     : QStringLiteral("defining");
    }
    prefs.showImpliedTags = group.readEntry(QStringLiteral("ShowImpliedTags"), fallback.showImpliedTags);
    prefs.includeUnweightedTags = group.readEntry(QStringLiteral("IncludeUnweightedTags"), fallback.includeUnweightedTags);
    prefs.revealSpoilers = group.readEntry(QStringLiteral("RevealSpoilers"), fallback.revealSpoilers);
    prefs.autoLoadArtwork = group.readEntry(QStringLiteral("AutoLoadArtwork"), fallback.autoLoadArtwork);
    if (group.hasKey(QStringLiteral("ArtworkPolicy"))) {
        const QString mode = group.readEntry(QStringLiteral("ArtworkPolicy")).trimmed().toLower();
        if (mode == QLatin1String("never") || mode == QLatin1String("disabled") || mode == QLatin1String("click"))
            prefs.autoLoadArtwork = false;
        else if (mode == QLatin1String("always") || mode == QLatin1String("auto"))
            prefs.autoLoadArtwork = true;
    }
    prefs.compactLayout = group.readEntry(QStringLiteral("CompactLayout"), fallback.compactLayout);
    return prefs;
}

void writePrefsGroup(KConfigGroup &group, const MangaBakaExperimentalModel::DisplayPreferences &prefs)
{
    group.writeEntry(QStringLiteral("ExpandAlternateTitles"), prefs.expandAlternateTitles);
    group.writeEntry(QStringLiteral("MinimumTagWeight"),
                     MangaBakaExperimentalModel::normalizeMinimumWeight(prefs.minimumTagWeight));
    group.writeEntry(QStringLiteral("IncludeUnweightedTags"), prefs.includeUnweightedTags);
    group.deleteEntry(QStringLiteral("ShowLowerTagTiers"));
    group.writeEntry(QStringLiteral("ShowImpliedTags"), prefs.showImpliedTags);
    group.writeEntry(QStringLiteral("RevealSpoilers"), prefs.revealSpoilers);
    group.writeEntry(QStringLiteral("AutoLoadArtwork"), prefs.autoLoadArtwork);
    group.writeEntry(QStringLiteral("CompactLayout"), prefs.compactLayout);
    group.sync();
}

MangaBakaExperimentalModel::DisplayPreferences loadEffectivePreferencesWithScope(
    const QString &providerId,
    MangaBakaExperimentalModel::PreferenceScope *outScope)
{
    MangaBakaExperimentalModel::PreferenceScope scope = MangaBakaExperimentalModel::PreferenceScope::BuiltInDefault;
    MangaBakaExperimentalModel::DisplayPreferences prefs;
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    const KConfigGroup globalGroup(config, QStringLiteral("DisplayPreferences"));
    if (groupHasDisplayPrefs(globalGroup)) {
        prefs = readPrefsGroup(globalGroup, prefs);
        scope = MangaBakaExperimentalModel::PreferenceScope::GlobalDefault;
    }
    if (!providerId.isEmpty()) {
        const KConfigGroup provGroup(config, QStringLiteral("DisplayPreferences-") + providerId);
        if (groupHasDisplayPrefs(provGroup)) {
            prefs = readPrefsGroup(provGroup, prefs);
            scope = MangaBakaExperimentalModel::PreferenceScope::ProviderDefault;
        } else if (providerId == QLatin1String("mangabaka")) {
            const KConfigGroup legacyGroup(config, QStringLiteral("DisplayPreferences-mangabaka_experimental"));
            if (groupHasDisplayPrefs(legacyGroup)) {
                prefs = readPrefsGroup(legacyGroup, prefs);
                scope = MangaBakaExperimentalModel::PreferenceScope::ProviderDefault;
            }
        }
    }
    if (outScope)
        *outScope = scope;
    return prefs;
}

// Use the same canonical/legacy precedence as loadEffectivePreferencesWithScope.
// Editing the one setting must not create a canonical group that hides the other
// saved preferences of an existing legacy MangaBaka presentation.
KConfigGroup mangaBakaTagDefaultsGroup(const KSharedConfig::Ptr &config)
{
    KConfigGroup canonical(config, QStringLiteral("DisplayPreferences-mangabaka"));
    KConfigGroup legacy(config, QStringLiteral("DisplayPreferences-mangabaka_experimental"));
    if (!groupHasDisplayPrefs(canonical) && groupHasDisplayPrefs(legacy))
        return legacy;
    return canonical;
}

QString prettyWeightLabel(const QString &weightText)
{
    const QString trimmed = weightText.trimmed();
    const QString lower = trimmed.toLower();
    if (lower == QLatin1String("core"))
        return i18n("Core");
    if (lower == QLatin1String("defining"))
        return i18n("Defining");
    if (lower == QLatin1String("recurrent"))
        return i18n("Recurrent");
    if (lower == QLatin1String("incidental"))
        return i18n("Incidental");
    if (lower == QLatin1String("unweighted"))
        return i18n("Unweighted");
    return trimmed;
}

} // namespace

MangaBakaExperimentalModel::MangaBakaExperimentalModel(QObject *parent)
    : QObject(parent)
    , m_palette(QGuiApplication::palette())
    , m_nam(new QNetworkAccessManager(this))
{
    updatePreferenceScopeNote();
}

MangaBakaExperimentalModel::~MangaBakaExperimentalModel()
{
    abortArtworkReply();
}

bool MangaBakaExperimentalModel::isExperimentalResult(const QString &providerId, const SearchResult &result)
{
    return providerId == QLatin1String("mangabaka") ||
           providerId == QLatin1String("mangabaka_experimental") ||
           result.additionalData.contains(QStringLiteral("mangabaka_v2")) ||
           result.additionalData.contains(QStringLiteral("mangabaka_experimental_v2"));
}

MangaBakaExperimentalModel::DisplayPreferences MangaBakaExperimentalModel::loadEffectivePreferences(const QString &providerId)
{
    return loadEffectivePreferencesWithScope(providerId, nullptr);
}

QString MangaBakaExperimentalModel::defaultTagWeightOverride()
{
    const auto group = mangaBakaTagDefaultsGroup(KSharedConfig::openConfig(QStringLiteral("klookuprc")));
    if (group.hasKey(QStringLiteral("MinimumTagWeight"))) {
        const QString weight = group.readEntry(QStringLiteral("MinimumTagWeight"), QString());
        if (weight == QLatin1String("inherit"))
            return {};
        return normalizeMinimumWeight(weight);
    }
    if (group.hasKey(QStringLiteral("ShowLowerTagTiers")))
        return group.readEntry(QStringLiteral("ShowLowerTagTiers"), false)
            ? QStringLiteral("all") : QStringLiteral("defining");
    return {};
}

void MangaBakaExperimentalModel::setDefaultTagWeightOverride(const QString &value)
{
    auto group = mangaBakaTagDefaultsGroup(KSharedConfig::openConfig(QStringLiteral("klookuprc")));
    // Keep an explicit inheritance marker rather than deleting the only
    // canonical preference and accidentally restoring ignored legacy options.
    if (value.isEmpty()) {
        if (defaultTagWeightOverride().isEmpty())
            return;
        group.writeEntry(QStringLiteral("MinimumTagWeight"), QStringLiteral("inherit"));
    } else {
        group.writeEntry(QStringLiteral("MinimumTagWeight"), normalizeMinimumWeight(value));
    }
    group.deleteEntry(QStringLiteral("ShowLowerTagTiers"));
    group.sync();
}

void MangaBakaExperimentalModel::clearSessionOverrides()
{
    sessionPerResultPrefs().clear();
}

int MangaBakaExperimentalModel::weightTierRank(const QString &weightText)
{
    const QString lower = weightText.trimmed().toLower();
    if (lower == QLatin1String("core"))
        return 5;
    if (lower == QLatin1String("defining"))
        return 4;
    if (lower == QLatin1String("recurrent"))
        return 3;
    if (lower == QLatin1String("incidental"))
        return 2;
    if (lower == QLatin1String("unweighted"))
        return 1;
    // Unknown future values are not promoted to a known significance tier.
    return 0;
}

QString MangaBakaExperimentalModel::normalizeMinimumWeight(const QString &weightText)
{
    const QString lower = weightText.trimmed().toLower();
    if (lower == QLatin1String("core") || lower == QLatin1String("defining") ||
        lower == QLatin1String("recurrent") || lower == QLatin1String("incidental") ||
        lower == QLatin1String("unweighted") || lower == QLatin1String("all")) {
        return lower;
    }
    return QStringLiteral("defining");
}

int MangaBakaExperimentalModel::minimumWeightThresholdRank(const QString &threshold)
{
    const QString norm = normalizeMinimumWeight(threshold);
    if (norm == QLatin1String("all"))
        return 0;
    return weightTierRank(norm);
}

void MangaBakaExperimentalModel::setPalette(const QPalette &palette)
{
    m_palette = palette;
    emit themeChanged();
}

void MangaBakaExperimentalModel::setNetworkAccessManager(QNetworkAccessManager *nam)
{
    if (nam && nam != m_nam) {
        const bool wasLoading = (m_artworkReply != nullptr) || (m_artworkState == QLatin1String("loading"));
        abortArtworkReply();
        m_nam = nam;
        if (wasLoading) {
            m_artworkState = m_coverUrl.isEmpty() ? QStringLiteral("none") : QStringLiteral("hidden");
            emit artworkChanged();
        }
    }
}

void MangaBakaExperimentalModel::clear()
{
    abortArtworkReply();
    m_result = {};
    m_metadata = {};
    m_content = {};
    m_providerName.clear();
    m_rawSources.clear();
    m_preferredTitle.clear();
    m_originalTitle.clear();
    m_originalLanguage.clear();
    m_formatLabel.clear();
    m_status.clear();
    m_yearText.clear();
    m_publishedText.clear();
    m_contentRating.clear();
    m_licensingText.clear();
    m_volumeChapterText.clear();
    m_ratingText.clear();
    m_ratingCount = 0;
    m_synopsis.clear();
    m_canonicalUrl.clear();
    m_coverUrl.clear();
    m_artworkState = QStringLiteral("none");
    m_artworkSource.clear();
    m_artworkError.clear();
    m_authors.clear();
    m_artists.clear();
    m_publishers.clear();
    m_sourceRatings.clear();
    m_externalLinks.clear();
    m_allTitles.clear();
    m_allTags.clear();
    m_tagIndexById.clear();
    m_visibleTags.clear();
    m_visibleTagGroups.clear();
    m_weightTierCounts.clear();
    m_hiddenByWeightCount = 0;
    m_unweightedTagCount = 0;
    m_hiddenUnweightedCount = 0;
    m_hiddenImpliedCount = 0;
    m_totalImpliedCount = 0;
    m_spoilerTagCount = 0;
    m_maskedSpoilerCount = 0;
    m_hiddenMatchesBelowWeightCount = 0;
    m_selectedTagIndex = -1;
    m_selectedTagName.clear();
    m_selectedTagPath.clear();
    m_selectedTagDescription.clear();
    m_selectedTagMetaLine.clear();
    m_selectedTagCategory.clear();
    m_selectedTagIsSpoiler = false;
    m_selectedTagIsRevealed = false;
    m_statusFeedback.clear();
    emit dataChanged();
    emit artworkChanged();
    emit tagsChanged();
    emit tagSelectionChanged();
    emit feedbackChanged();
}

void MangaBakaExperimentalModel::setResult(const SearchResult &result,
                                           const ResultMetadata &metadata,
                                           const ResultContent &content,
                                           const QString &providerName)
{
    const QString prevResultId = m_result.id;
    const QString prevCoverUrl = m_coverUrl;
    m_result = result;
    m_metadata = metadata;
    m_content = content;
    m_providerName = providerName.isEmpty() ? i18n("MangaBaka") : providerName;
    m_rawSources = Content::extractRawSources(result, metadata);
    m_selectedTagIndex = -1;
    m_selectedTagName.clear();
    m_selectedTagPath.clear();
    m_selectedTagDescription.clear();
    m_selectedTagMetaLine.clear();
    m_selectedTagCategory.clear();
    m_selectedTagIsSpoiler = false;
    m_selectedTagIsRevealed = false;
    m_statusFeedback.clear();

    const QVariantMap payload = result.additionalData.contains(QStringLiteral("mangabaka_v2"))
                                    ? result.additionalData.value(QStringLiteral("mangabaka_v2")).toMap()
                                    : result.additionalData.value(QStringLiteral("mangabaka_experimental_v2")).toMap();

    m_preferredTitle = !result.title.isEmpty() ? result.title : payload.value(QStringLiteral("title")).toString();
    m_originalTitle = result.additionalData.value(QStringLiteral("Original title")).toString();
    m_originalLanguage = payload.value(QStringLiteral("original_language"),
                                       result.additionalData.value(QStringLiteral("Original title language"))).toString();
    m_formatLabel = result.type.isEmpty() ? payload.value(QStringLiteral("type")).toString() : result.type;
    m_status = payload.value(QStringLiteral("status"), result.additionalData.value(QStringLiteral("status"))).toString();

    const int yearInt = payload.value(QStringLiteral("year"), result.additionalData.value(QStringLiteral("year"))).toInt();
    m_yearText = yearInt > 0 ? QString::number(yearInt) : QString();

    const QVariantMap published = payload.value(QStringLiteral("published")).toMap();
    const QString startDate = published.value(QStringLiteral("start_date")).toString();
    const QString endDate = published.value(QStringLiteral("end_date")).toString();
    if (!startDate.isEmpty() && !endDate.isEmpty())
        m_publishedText = QStringLiteral("%1 – %2").arg(startDate, endDate);
    else if (!startDate.isEmpty())
        m_publishedText = QStringLiteral("%1 – present").arg(startDate);
    else
        m_publishedText.clear();

    m_contentRating = payload.value(QStringLiteral("content_rating")).toString();
    if (payload.contains(QStringLiteral("is_licensed")))
        m_licensingText = payload.value(QStringLiteral("is_licensed")).toBool() ? i18n("Licensed") : i18n("Unlicensed / unknown");
    else
        m_licensingText.clear();

    QStringList volChapParts;
    const QString finalVol = payload.value(QStringLiteral("final_volume")).toString();
    const QString totalCh = payload.value(QStringLiteral("total_chapters")).toString();
    if (!finalVol.isEmpty())
        volChapParts.append(i18n("%1 vols", finalVol));
    if (!totalCh.isEmpty())
        volChapParts.append(i18n("%1 chs", totalCh));
    m_volumeChapterText = volChapParts.join(QStringLiteral(" · "));

    if (payload.contains(QStringLiteral("rating"))) {
        const double r = payload.value(QStringLiteral("rating")).toDouble();
        QString formatted = QString::number(r, 'f', 1);
        if (formatted.endsWith(QLatin1String(".0")))
            formatted.chop(2);
        m_ratingText = QStringLiteral("%1 / 100").arg(formatted);
    } else {
        m_ratingText.clear();
    }
    m_ratingCount = payload.value(QStringLiteral("rating_count")).toInt();

    // Always render synopsis strictly as plain text.
    const QString desc = !content.description.isEmpty() ? content.description : payload.value(QStringLiteral("description"), result.description).toString();
    m_synopsis = desc;

    const QUrl safeCan = Metadata::safeWebUrl(payload.value(QStringLiteral("canonical_url"), result.url).toString());
    m_canonicalUrl = safeCan.toString();

    m_authors = payload.value(QStringLiteral("authors")).toStringList();
    m_artists = payload.value(QStringLiteral("artists")).toStringList();
    m_publishers = payload.value(QStringLiteral("publishers")).toList();
    m_sourceRatings = payload.value(QStringLiteral("sources")).toList();
    m_externalLinks = payload.value(QStringLiteral("links")).toList();

    // Titles list (#135, #145)
    m_allTitles.clear();
    const QVariantList rawTitles = payload.value(QStringLiteral("titles")).toList();
    for (const QVariant &tv : rawTitles) {
        const QVariantMap tm = tv.toMap();
        const QString text = tm.value(QStringLiteral("title")).toString();
        if (text.isEmpty())
            continue;
        const QString lang = tm.value(QStringLiteral("language")).toString();
        const QStringList traits = tm.value(QStringLiteral("traits")).toStringList();
        const bool isOriginal = !m_originalLanguage.isEmpty() &&
                                Languages::canonicalTag(lang) == Languages::canonicalTag(m_originalLanguage);
        if (m_originalTitle.isEmpty() && isOriginal && text != m_preferredTitle)
            m_originalTitle = text;
        QVariantMap row;
        row.insert(QStringLiteral("title"), text);
        row.insert(QStringLiteral("language"), lang.isEmpty() ? QStringLiteral("?") : lang);
        row.insert(QStringLiteral("traitsText"), traits.join(QStringLiteral(", ")));
        row.insert(QStringLiteral("isPrimary"), tm.value(QStringLiteral("is_primary")).toBool());
        row.insert(QStringLiteral("isOriginal"), isOriginal);
        row.insert(QStringLiteral("note"), tm.value(QStringLiteral("note")).toString());
        m_allTitles.append(row);
    }
    if (m_allTitles.isEmpty()) {
        const auto fallbackTitles = Languages::fromData(result.additionalData.value(QStringLiteral("localizedTitles")));
        for (const auto &ft : fallbackTitles) {
            QVariantMap row;
            row.insert(QStringLiteral("title"), ft.text);
            row.insert(QStringLiteral("language"), ft.language.isEmpty() ? QStringLiteral("?") : ft.language);
            row.insert(QStringLiteral("traitsText"), QString());
            row.insert(QStringLiteral("isPrimary"), ft.text == m_preferredTitle);
            row.insert(QStringLiteral("isOriginal"), ft.original);
            row.insert(QStringLiteral("note"), QString());
            m_allTitles.append(row);
        }
    }

    // Tags hierarchy, weights, spoilers & explicit/implied (#135)
    m_allTags.clear();
    m_tagIndexById.clear();
    m_spoilerTagCount = 0;
    m_totalImpliedCount = 0;
    int coreCount = 0;
    int definingCount = 0;
    int recurrentCount = 0;
    int incidentalCount = 0;
    int unweightedCount = 0;
    int unknownCount = 0;

    const QVariantList rawTags = payload.value(QStringLiteral("tags")).toList();
    QHash<int, int> preSortIndexById;
    for (const QVariant &tv : rawTags) {
        const QVariantMap tm = tv.toMap();
        const QString tagName = tm.value(QStringLiteral("name")).toString();
        if (tagName.isEmpty())
            continue;
        ParsedTag pt;
        pt.id = tm.value(QStringLiteral("id")).toInt();
        pt.parentId = tm.value(QStringLiteral("parent_id")).toInt();
        pt.level = tm.value(QStringLiteral("level")).toInt();
        pt.seriesCount = tm.value(QStringLiteral("series_count")).toInt();
        pt.name = tagName;
        pt.namePath = tm.value(QStringLiteral("name_path")).toString().trimmed();
        pt.weightLabel = tm.value(QStringLiteral("weight")).toString().trimmed();
        pt.weightRank = weightTierRank(pt.weightLabel);
        const QString lowerWeight = pt.weightLabel.toLower();
        pt.isUnweighted = (lowerWeight == QLatin1String("unweighted"));
        pt.isMissingWeight = pt.weightLabel.isEmpty();
        pt.isUnknownWeight = (!pt.isMissingWeight && pt.weightRank == 0);
        pt.isGenre = tm.value(QStringLiteral("is_genre")).toBool();
        pt.isSpoiler = tm.value(QStringLiteral("is_spoiler")).toBool();
        pt.impliedByIds = tm.value(QStringLiteral("implied_by_tag_ids")).toStringList();
        pt.isExplicit = tm.contains(QStringLiteral("is_explicit"))
                            ? tm.value(QStringLiteral("is_explicit")).toBool()
                            : pt.impliedByIds.isEmpty();
        pt.contentRating = tm.value(QStringLiteral("content_rating")).toString().trimmed();
        pt.description = tm.value(QStringLiteral("description")).toString().trimmed();

        if (pt.isSpoiler)
            ++m_spoilerTagCount;
        if (!pt.isExplicit)
            ++m_totalImpliedCount;
        switch (pt.weightRank) {
        case 5: ++coreCount; break;
        case 4: ++definingCount; break;
        case 3: ++recurrentCount; break;
        case 2: ++incidentalCount; break;
        case 1: ++unweightedCount; break;
        default: ++unknownCount; break;
        }
        if (pt.isUnweighted)
            ++m_unweightedTagCount;
        if (pt.id > 0 && !preSortIndexById.contains(pt.id))
            preSortIndexById.insert(pt.id, m_allTags.size());
        m_allTags.append(pt);
    }

    // Reconstruct missing name_path via parent_id with cycle/depth guards, then derive rootCategory & subPath
    for (int i = 0; i < m_allTags.size(); ++i) {
        auto &pt = m_allTags[i];
        if (pt.namePath.isEmpty() && pt.parentId > 0) {
            QStringList reconstructed;
            QSet<int> visited;
            int currentIdx = i;
            while (currentIdx >= 0 && visited.size() < 12) {
                const auto &node = m_allTags.at(currentIdx);
                if (node.id > 0) {
                    if (visited.contains(node.id))
                        break;
                    visited.insert(node.id);
                }
                if (!node.name.isEmpty())
                    reconstructed.prepend(node.name);
                if (node.parentId <= 0 || !preSortIndexById.contains(node.parentId))
                    break;
                currentIdx = preSortIndexById.value(node.parentId);
            }
            if (reconstructed.size() > 1)
                pt.namePath = reconstructed.join(QStringLiteral(" > "));
        }
        QStringList parts = pt.namePath.split(QStringLiteral(" > "), Qt::SkipEmptyParts);
        if (!parts.isEmpty()) {
            pt.rootCategory = parts.takeFirst().trimmed();
            if (!parts.isEmpty() && parts.last().compare(pt.name, Qt::CaseInsensitive) == 0)
                parts.removeLast();
            pt.subPath = parts.join(QStringLiteral(" › "));
        } else {
            pt.rootCategory = i18n("Other");
        }
    }

    m_weightTierCounts = QVariantMap{
        {QStringLiteral("core"), coreCount},
        {QStringLiteral("defining"), definingCount},
        {QStringLiteral("recurrent"), recurrentCount},
        {QStringLiteral("incidental"), incidentalCount},
        {QStringLiteral("unweighted"), unweightedCount},
        {QStringLiteral("unknown"), unknownCount},
    };

    std::stable_sort(m_allTags.begin(), m_allTags.end(), [](const ParsedTag &a, const ParsedTag &b) {
        if (a.weightRank != b.weightRank)
            return a.weightRank > b.weightRank;
        if (a.isGenre != b.isGenre)
            return a.isGenre && !b.isGenre;
        if (a.isExplicit != b.isExplicit)
            return a.isExplicit && !b.isExplicit;
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });

    for (int i = 0; i < m_allTags.size(); ++i) {
        if (m_allTags.at(i).id > 0 && !m_tagIndexById.contains(m_allTags.at(i).id))
            m_tagIndexById.insert(m_allTags.at(i).id, i);
    }

    if (m_preferredTitle.isEmpty() && !m_allTitles.isEmpty())
        m_preferredTitle = m_allTitles.first().toMap().value(QStringLiteral("title")).toString();

    // Cover artwork URL (#146): preserve state for an unchanged result; abort obsolete replies on change.
    const QUrl safeCover = Metadata::safeWebUrl(payload.value(QStringLiteral("cover_url")).toString());
    const QString newCoverUrl = safeCover.toString();
    const bool sameCoverTarget = !prevResultId.isEmpty() && prevResultId == result.id &&
                                 !newCoverUrl.isEmpty() && prevCoverUrl == newCoverUrl;
    const auto artworkPolicy = StructuredPresentationModel::effectiveArtworkPolicy(QStringLiteral("mangabaka"));

    // Load effective display preferences (#144)
    const QString resultKey = result.id;
    const auto &overrides = sessionPerResultPrefs();
    if (!resultKey.isEmpty() && overrides.contains(resultKey)) {
        m_prefs = overrides.value(resultKey);
        m_preferenceScope = PreferenceScope::PerResultOverride;
    } else {
        m_prefs = loadEffectivePreferencesWithScope(QStringLiteral("mangabaka"), &m_preferenceScope);
    }

    const bool artworkDisabled = (artworkPolicy == StructuredPresentationModel::ArtworkLoadPolicy::Disabled);
    bool shouldAutoLoad = false;
    m_coverUrl = newCoverUrl;
    if (artworkDisabled) {
        abortArtworkReply();
        m_artworkSource.clear();
        m_artworkError.clear();
        m_artworkState = QStringLiteral("none");
    } else if (sameCoverTarget) {
        if (m_artworkState == QLatin1String("none"))
            m_artworkState = QStringLiteral("hidden");
        if (m_artworkState == QLatin1String("hidden") && m_prefs.autoLoadArtwork)
            shouldAutoLoad = true;
    } else {
        abortArtworkReply();
        m_artworkSource.clear();
        m_artworkError.clear();
        m_artworkState = m_coverUrl.isEmpty() ? QStringLiteral("none") : QStringLiteral("hidden");
        if (m_prefs.autoLoadArtwork && !m_coverUrl.isEmpty())
            shouldAutoLoad = true;
    }

    updatePreferenceScopeNote();
    rebuildVisibleTags();

    emit dataChanged();
    emit preferencesChanged();
    emit artworkChanged();
    emit tagSelectionChanged();
    emit feedbackChanged();

    if (shouldAutoLoad)
        loadArtwork();
}

QString MangaBakaExperimentalModel::resolveImpliedByText(const ParsedTag &tag) const
{
    if (tag.impliedByIds.isEmpty())
        return {};
    QStringList resolved;
    for (const QString &rawId : tag.impliedByIds) {
        bool ok = false;
        const int idNum = rawId.toInt(&ok);
        if (ok && m_tagIndexById.contains(idNum)) {
            const ParsedTag &implier = m_allTags.at(m_tagIndexById.value(idNum));
            const bool implierRevealed = !implier.isSpoiler || m_prefs.revealSpoilers || implier.userRevealed || implier.peekRevealed;
            resolved.append(implierRevealed ? implier.name : i18n("a hidden spoiler tag"));
        } else {
            resolved.append(QStringLiteral("#") + rawId);
        }
    }
    return resolved.join(QStringLiteral(", "));
}

void MangaBakaExperimentalModel::rebuildVisibleTags()
{
    m_visibleTags.clear();
    m_visibleTagGroups.clear();
    m_hiddenByWeightCount = 0;
    m_hiddenUnweightedCount = 0;
    m_hiddenImpliedCount = 0;
    m_maskedSpoilerCount = 0;
    m_hiddenMatchesBelowWeightCount = 0;

    const int minVisibleRank = minimumWeightThresholdRank(m_prefs.minimumTagWeight);
    const bool showAllTiers = (m_prefs.minimumTagWeight == QLatin1String("all"));
    const QString needle = m_tagFilterText.trimmed().toLower();

    QVariantList genreItems;
    QMap<QString, QVariantList> categoryItems;

    for (int i = 0; i < m_allTags.size(); ++i) {
        const auto &tag = m_allTags.at(i);
        if (m_tagFilterMode == QLatin1String("genres") && !tag.isGenre)
            continue;
        if (m_tagFilterMode == QLatin1String("explicit") && !tag.isExplicit)
            continue;

        // Unweighted tags are included independently of the minimum weighted-tag
        // threshold when includeUnweightedTags is enabled (default true).
        const bool passesWeight = tag.isUnweighted
                                      ? m_prefs.includeUnweightedTags
                                      : (showAllTiers || tag.weightRank >= minVisibleRank);

        if (!tag.isExplicit && !m_prefs.showImpliedTags) {
            if (passesWeight)
                ++m_hiddenImpliedCount;
            continue;
        }

        const bool revealed = !tag.isSpoiler || m_prefs.revealSpoilers || tag.userRevealed || tag.peekRevealed;
        const bool matchesNeedle = needle.isEmpty() ||
                                   (revealed && (tag.name.toLower().contains(needle) ||
                                                 tag.namePath.toLower().contains(needle) ||
                                                 tag.rootCategory.toLower().contains(needle) ||
                                                 tag.description.toLower().contains(needle)));

        if (!passesWeight) {
            if (tag.isUnweighted) {
                ++m_hiddenUnweightedCount;
            } else {
                ++m_hiddenByWeightCount;
                if (!needle.isEmpty() && matchesNeedle)
                    ++m_hiddenMatchesBelowWeightCount;
            }
            continue;
        }

        if (!needle.isEmpty()) {
            // Do not leak masked spoiler tag names, paths, or descriptions via filter search!
            if (!revealed || !matchesNeedle)
                continue;
        }

        if (tag.isSpoiler && !revealed)
            ++m_maskedSpoilerCount;

        const QString groupCategory = tag.isGenre ? i18n("Genres") : tag.rootCategory;
        const QString impliedNames = revealed ? resolveImpliedByText(tag) : QString();
        const bool advisory = revealed && !tag.contentRating.isEmpty() && tag.contentRating != QLatin1String("safe");

        QVariantMap vm;
        vm.insert(QStringLiteral("index"), i);
        vm.insert(QStringLiteral("id"), tag.id);
        vm.insert(QStringLiteral("name"), revealed ? tag.name : QString());
        vm.insert(QStringLiteral("displayText"), revealed ? tag.name : i18n("Spoiler — reveal"));
        vm.insert(QStringLiteral("rootCategory"), groupCategory);
        vm.insert(QStringLiteral("subPath"), revealed ? tag.subPath : QString());
        vm.insert(QStringLiteral("namePath"), revealed ? tag.namePath : QString());
        vm.insert(QStringLiteral("weightLabel"), tag.weightLabel);
        vm.insert(QStringLiteral("weightDisplay"), prettyWeightLabel(tag.weightLabel));
        vm.insert(QStringLiteral("weightRank"), tag.weightRank);
        vm.insert(QStringLiteral("isUnweighted"), tag.isUnweighted);
        vm.insert(QStringLiteral("isMissingWeight"), tag.isMissingWeight);
        vm.insert(QStringLiteral("isUnknownWeight"), tag.isUnknownWeight);
        vm.insert(QStringLiteral("isGenre"), tag.isGenre);
        vm.insert(QStringLiteral("isSpoiler"), tag.isSpoiler);
        vm.insert(QStringLiteral("isRevealed"), revealed);
        vm.insert(QStringLiteral("isExplicit"), tag.isExplicit);
        vm.insert(QStringLiteral("impliedByText"), impliedNames);
        vm.insert(QStringLiteral("contentRating"), revealed ? tag.contentRating : QString());
        vm.insert(QStringLiteral("isContentAdvisory"), advisory);
        vm.insert(QStringLiteral("description"), revealed ? tag.description : QString());
        vm.insert(QStringLiteral("level"), tag.level);
        vm.insert(QStringLiteral("seriesCount"), tag.seriesCount);
        m_visibleTags.append(vm);

        if (tag.isGenre)
            genreItems.append(vm);
        else
            categoryItems[groupCategory].append(vm);
    }

    auto sortGroupTags = [](QVariantList &list) {
        std::stable_sort(list.begin(), list.end(), [](const QVariant &va, const QVariant &vb) {
            const QVariantMap a = va.toMap();
            const QVariantMap b = vb.toMap();
            const int ra = a.value(QStringLiteral("weightRank")).toInt();
            const int rb = b.value(QStringLiteral("weightRank")).toInt();
            if (ra != rb)
                return ra > rb;
            const bool ea = a.value(QStringLiteral("isExplicit")).toBool();
            const bool eb = b.value(QStringLiteral("isExplicit")).toBool();
            if (ea != eb)
                return ea && !eb;
            return QString::compare(a.value(QStringLiteral("displayText")).toString(),
                                    b.value(QStringLiteral("displayText")).toString(),
                                    Qt::CaseInsensitive) < 0;
        });
    };

    if (!genreItems.isEmpty()) {
        sortGroupTags(genreItems);
        m_visibleTagGroups.append(QVariantMap{
            {QStringLiteral("category"), i18n("Genres")},
            {QStringLiteral("isGenres"), true},
            {QStringLiteral("count"), genreItems.size()},
            {QStringLiteral("tags"), genreItems},
        });
    }

    QStringList categories = categoryItems.keys();
    const QString otherLabel = i18n("Other");
    std::sort(categories.begin(), categories.end(), [&otherLabel](const QString &a, const QString &b) {
        const bool aOther = (a == otherLabel);
        const bool bOther = (b == otherLabel);
        if (aOther != bOther)
            return !aOther;
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    });
    for (const QString &cat : categories) {
        QVariantList list = categoryItems.value(cat);
        sortGroupTags(list);
        m_visibleTagGroups.append(QVariantMap{
            {QStringLiteral("category"), cat},
            {QStringLiteral("isGenres"), false},
            {QStringLiteral("count"), list.size()},
            {QStringLiteral("tags"), list},
        });
    }

    if (m_selectedTagIndex >= 0)
        updateSelectedTagDetails();

    emit tagsChanged();
}

void MangaBakaExperimentalModel::toggleSpoilerTag(int index)
{
    if (index < 0 || index >= m_allTags.size())
        return;
    if (!m_allTags[index].isSpoiler)
        return;
    m_allTags[index].userRevealed = !m_allTags[index].userRevealed;
    rebuildVisibleTags();
}

void MangaBakaExperimentalModel::peekSpoilerTag(int index, bool active)
{
    if (index < 0 || index >= m_allTags.size())
        return;
    if (!m_allTags[index].isSpoiler)
        return;
    if (m_allTags[index].peekRevealed == active)
        return;
    m_allTags[index].peekRevealed = active;
    rebuildVisibleTags();
}

void MangaBakaExperimentalModel::updateSelectedTagDetails()
{
    if (m_selectedTagIndex < 0 || m_selectedTagIndex >= m_allTags.size()) {
        m_selectedTagIndex = -1;
        m_selectedTagName.clear();
        m_selectedTagPath.clear();
        m_selectedTagDescription.clear();
        m_selectedTagMetaLine.clear();
        m_selectedTagCategory.clear();
        m_selectedTagIsSpoiler = false;
        m_selectedTagIsRevealed = false;
        emit tagSelectionChanged();
        return;
    }

    const auto &tag = m_allTags.at(m_selectedTagIndex);
    const bool revealed = !tag.isSpoiler || m_prefs.revealSpoilers || tag.userRevealed || tag.peekRevealed;
    m_selectedTagIsSpoiler = tag.isSpoiler;
    m_selectedTagIsRevealed = revealed;

    if (!revealed) {
        m_selectedTagName = i18n("Hidden spoiler tag");
        m_selectedTagPath.clear();
        m_selectedTagMetaLine.clear();
        m_selectedTagCategory.clear();
        m_selectedTagDescription = i18n("Click the tag or press Space/Enter to reveal this spoiler tag.");
    } else {
        m_selectedTagName = tag.name;
        m_selectedTagPath = tag.namePath;
        m_selectedTagCategory = tag.isGenre ? i18n("Genres") : tag.rootCategory;
        QStringList meta;
        const QString wLabel = prettyWeightLabel(tag.weightLabel);
        if (!wLabel.isEmpty())
            meta.append(i18n("Significance: %1", wLabel));
        else if (tag.isMissingWeight)
            meta.append(i18n("Significance: not specified"));
        if (tag.isGenre)
            meta.append(i18n("Genre"));
        const QString impliedNames = resolveImpliedByText(tag);
        meta.append(tag.isExplicit
                        ? i18n("Explicitly assigned")
                        : (impliedNames.isEmpty() ? i18n("Implied tag") : i18n("Implied by %1", impliedNames)));
        if (tag.level > 0)
            meta.append(i18n("Tree level %1", tag.level));
        if (tag.seriesCount > 0)
            meta.append(i18n("%1 series", tag.seriesCount));
        if (!tag.contentRating.isEmpty() && tag.contentRating != QLatin1String("safe"))
            meta.append(i18n("Content rating: %1", tag.contentRating));
        m_selectedTagMetaLine = meta.join(QStringLiteral(" · "));
        m_selectedTagDescription = !tag.description.isEmpty()
                                       ? tag.description
                                       : i18n("No tag description provided by MangaBaka.");
    }
    emit tagSelectionChanged();
}

void MangaBakaExperimentalModel::selectTag(int index)
{
    if (index < 0 || index >= m_allTags.size()) {
        clearSelectedTag();
        return;
    }
    m_selectedTagIndex = index;
    updateSelectedTagDetails();
}

void MangaBakaExperimentalModel::clearSelectedTag()
{
    if (m_selectedTagIndex < 0 && m_selectedTagName.isEmpty())
        return;
    m_selectedTagIndex = -1;
    updateSelectedTagDetails();
}

void MangaBakaExperimentalModel::filterByCategory(const QString &category)
{
    const QString trimmed = category.trimmed();
    if (trimmed.isEmpty())
        return;
    if (trimmed.compare(i18n("Genres"), Qt::CaseInsensitive) == 0) {
        setTagFilterMode(QStringLiteral("genres"));
        return;
    }
    setTagFilterMode(QStringLiteral("all"));
    setTagFilterText(trimmed);
}

void MangaBakaExperimentalModel::abortArtworkReply()
{
    if (m_artworkReply) {
        disconnect(m_artworkReply, nullptr, this, nullptr);
        m_artworkReply->abort();
        m_artworkReply->deleteLater();
        m_artworkReply.clear();
    }
}

void MangaBakaExperimentalModel::abortArtworkIfDifferentResult(const QString &resultId)
{
    if (m_result.id == resultId)
        return;
    if (m_artworkReply) {
        abortArtworkReply();
        m_artworkState = m_coverUrl.isEmpty() ? QStringLiteral("none") : QStringLiteral("hidden");
        emit artworkChanged();
    }
}

void MangaBakaExperimentalModel::loadArtwork()
{
    if (m_coverUrl.isEmpty() || !m_nam)
        return;
    if (StructuredPresentationModel::effectiveArtworkPolicy(QStringLiteral("mangabaka")) ==
        StructuredPresentationModel::ArtworkLoadPolicy::Disabled) {
        abortArtworkReply();
        m_artworkSource.clear();
        m_artworkError.clear();
        m_artworkState = QStringLiteral("none");
        emit artworkChanged();
        return;
    }
    if (m_artworkState == QLatin1String("loading") && m_artworkReply)
        return;
    const QUrl url = Metadata::safeWebUrl(m_coverUrl);
    if (url.isEmpty() || url.scheme() != QLatin1String("https")) {
        m_artworkState = QStringLiteral("error");
        m_artworkError = i18n("Blocked non-HTTPS or unsafe cover URL.");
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
    req.setRawHeader("User-Agent", "KLookup/0.1 (MangaBaka Experimental Artwork Loader)");
    QNetworkReply *reply = m_nam->get(req);
    m_artworkReply = reply;

    auto *timeoutTimer = new QTimer(reply);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, reply, &QNetworkReply::abort);
    timeoutTimer->start(kArtworkTimeoutMs);

    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64 total) {
        if (received > kMaxArtworkBytes || total > kMaxArtworkBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        if (m_artworkReply != reply) {
            reply->deleteLater();
            return;
        }
        m_artworkReply.clear();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status >= 400) {
            m_artworkState = QStringLiteral("error");
            m_artworkError = reply->errorString().isEmpty() ? i18n("Artwork request failed (HTTP %1).", status) : reply->errorString();
            reply->deleteLater();
            emit artworkChanged();
            return;
        }
        if (reply->url().isValid() && reply->url().scheme() != QLatin1String("https")) {
            m_artworkState = QStringLiteral("error");
            m_artworkError = i18n("Blocked non-HTTPS artwork redirect.");
            reply->deleteLater();
            emit artworkChanged();
            return;
        }
        const QString contentType =
            reply->header(QNetworkRequest::ContentTypeHeader).toString().section(QLatin1Char(';'), 0, 0).trimmed().toLower();
        if (!contentType.isEmpty() && (!contentType.startsWith(QLatin1String("image/")) || contentType.contains(QLatin1String("svg")))) {
            m_artworkState = QStringLiteral("error");
            m_artworkError = i18n("Blocked unsupported artwork MIME type: %1", contentType);
            reply->deleteLater();
            emit artworkChanged();
            return;
        }
        const QByteArray data = reply->read(kMaxArtworkBytes + 1);
        reply->deleteLater();
        if (!setArtworkImageDataForTesting(data)) {
            emit artworkChanged();
        }
    });
}

bool MangaBakaExperimentalModel::setArtworkImageDataForTesting(const QByteArray &imageBytes)
{
    if (imageBytes.isEmpty() || imageBytes.size() > kMaxArtworkBytes) {
        m_artworkState = QStringLiteral("error");
        m_artworkError = i18n("Cover image exceeded safety size limit or was empty.");
        return false;
    }
    QImage img = QImage::fromData(imageBytes);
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

void MangaBakaExperimentalModel::clearArtwork()
{
    abortArtworkReply();
    m_artworkSource.clear();
    m_artworkError.clear();
    m_artworkState = m_coverUrl.isEmpty() ? QStringLiteral("none") : QStringLiteral("hidden");
    emit artworkChanged();
}

void MangaBakaExperimentalModel::openCanonicalSource()
{
    const QUrl safe = Metadata::safeWebUrl(m_canonicalUrl);
    if (!safe.isEmpty())
        QDesktopServices::openUrl(safe);
}

void MangaBakaExperimentalModel::openSafeLink(const QString &url)
{
    const QUrl safe = Metadata::safeWebUrl(url);
    if (!safe.isEmpty())
        QDesktopServices::openUrl(safe);
}

void MangaBakaExperimentalModel::openRawData()
{
    if (m_rawSources.isEmpty())
        return;
    Content::showRawSourceDialog(m_rawSources.first(), nullptr);
}

void MangaBakaExperimentalModel::openAllTitlesDialog()
{
    const auto titles = Languages::fromData(m_result.additionalData.value(QStringLiteral("localizedTitles")));
    if (!titles.isEmpty())
        Languages::showAllTitles(titles, nullptr);
}

void MangaBakaExperimentalModel::applyPerResultOverride()
{
    if (!m_result.id.isEmpty())
        sessionPerResultPrefs().insert(m_result.id, m_prefs);
    m_preferenceScope = PreferenceScope::PerResultOverride;
    updatePreferenceScopeNote();
    emit preferencesChanged();
}

void MangaBakaExperimentalModel::updatePreferenceScopeNote()
{
    switch (m_preferenceScope) {
    case PreferenceScope::PerResultOverride:
        m_preferenceScopeNote = i18n("Scope: This result (temporary override)");
        break;
    case PreferenceScope::ProviderDefault:
        m_preferenceScopeNote = i18n("Scope: Saved MangaBaka default");
        break;
    case PreferenceScope::GlobalDefault:
        m_preferenceScopeNote = i18n("Scope: Saved global default");
        break;
    case PreferenceScope::BuiltInDefault:
        m_preferenceScopeNote = i18n("Scope: Built-in defaults");
        break;
    }
}

void MangaBakaExperimentalModel::setExpandAlternateTitles(bool value)
{
    if (m_prefs.expandAlternateTitles == value)
        return;
    m_prefs.expandAlternateTitles = value;
    applyPerResultOverride();
}

void MangaBakaExperimentalModel::setMinimumTagWeight(const QString &value)
{
    const QString normalized = normalizeMinimumWeight(value);
    if (m_prefs.minimumTagWeight == normalized)
        return;
    m_prefs.minimumTagWeight = normalized;
    applyPerResultOverride();
    rebuildVisibleTags();
}

void MangaBakaExperimentalModel::setShowLowerTagTiers(bool value)
{
    setMinimumTagWeight(value ? QStringLiteral("all") : QStringLiteral("defining"));
}

void MangaBakaExperimentalModel::setIncludeUnweightedTags(bool value)
{
    if (m_prefs.includeUnweightedTags == value)
        return;
    m_prefs.includeUnweightedTags = value;
    applyPerResultOverride();
    rebuildVisibleTags();
}

void MangaBakaExperimentalModel::setShowImpliedTags(bool value)
{
    if (m_prefs.showImpliedTags == value)
        return;
    m_prefs.showImpliedTags = value;
    applyPerResultOverride();
    rebuildVisibleTags();
}

void MangaBakaExperimentalModel::setRevealSpoilers(bool value)
{
    if (m_prefs.revealSpoilers == value)
        return;
    m_prefs.revealSpoilers = value;
    applyPerResultOverride();
    rebuildVisibleTags();
}

void MangaBakaExperimentalModel::setAutoLoadArtwork(bool value)
{
    if (m_prefs.autoLoadArtwork == value)
        return;
    m_prefs.autoLoadArtwork = value;
    applyPerResultOverride();
    if (value && m_artworkState == QLatin1String("hidden"))
        loadArtwork();
}

void MangaBakaExperimentalModel::setCompactLayout(bool value)
{
    if (m_prefs.compactLayout == value)
        return;
    m_prefs.compactLayout = value;
    applyPerResultOverride();
}

void MangaBakaExperimentalModel::setTagFilterText(const QString &value)
{
    if (m_tagFilterText == value)
        return;
    m_tagFilterText = value;
    rebuildVisibleTags();
}

void MangaBakaExperimentalModel::setTagFilterMode(const QString &value)
{
    const QString normalized = (value == QLatin1String("genres") || value == QLatin1String("explicit")) ? value : QStringLiteral("all");
    if (m_tagFilterMode == normalized)
        return;
    m_tagFilterMode = normalized;
    rebuildVisibleTags();
}

void MangaBakaExperimentalModel::saveAsProviderDefault()
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    KConfigGroup group(config, QStringLiteral("DisplayPreferences-mangabaka"));
    writePrefsGroup(group, m_prefs);
    if (!m_result.id.isEmpty())
        sessionPerResultPrefs().remove(m_result.id);
    m_preferenceScope = PreferenceScope::ProviderDefault;
    updatePreferenceScopeNote();
    m_statusFeedback = i18n("Saved as MangaBaka default.");
    emit preferencesChanged();
    emit feedbackChanged();
}

void MangaBakaExperimentalModel::saveAsGlobalDefault()
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    KConfigGroup group(config, QStringLiteral("DisplayPreferences"));
    writePrefsGroup(group, m_prefs);
    if (!m_result.id.isEmpty())
        sessionPerResultPrefs().remove(m_result.id);
    m_preferenceScope = PreferenceScope::GlobalDefault;
    updatePreferenceScopeNote();
    m_statusFeedback = i18n("Saved as global display default.");
    emit preferencesChanged();
    emit feedbackChanged();
}

void MangaBakaExperimentalModel::clearProviderDefault()
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    config->deleteGroup(QStringLiteral("DisplayPreferences-mangabaka"));
    config->deleteGroup(QStringLiteral("DisplayPreferences-mangabaka_experimental"));
    config->sync();
    if (!m_result.id.isEmpty())
        sessionPerResultPrefs().remove(m_result.id);
    m_prefs = loadEffectivePreferencesWithScope(QStringLiteral("mangabaka"), &m_preferenceScope);
    updatePreferenceScopeNote();
    m_statusFeedback = i18n("Cleared saved MangaBaka default.");
    rebuildVisibleTags();
    emit preferencesChanged();
    emit feedbackChanged();
}

void MangaBakaExperimentalModel::resetPerResultOverrides()
{
    if (!m_result.id.isEmpty())
        sessionPerResultPrefs().remove(m_result.id);
    m_prefs = loadEffectivePreferencesWithScope(QStringLiteral("mangabaka"), &m_preferenceScope);
    updatePreferenceScopeNote();
    m_statusFeedback = i18n("Reverted to provider/global defaults.");
    rebuildVisibleTags();
    emit preferencesChanged();
    emit feedbackChanged();
}

QString MangaBakaExperimentalModel::renderFallbackHtml() const
{
    QString html = QStringLiteral("<html><body>");
    html += QStringLiteral("<h2>%1").arg(m_preferredTitle.toHtmlEscaped());
    if (!m_formatLabel.isEmpty())
        html += QStringLiteral(" <small>(%1)</small>").arg(m_formatLabel.toHtmlEscaped());
    html += QStringLiteral("</h2>");
    if (!m_originalTitle.isEmpty())
        html += QStringLiteral("<p><i>%1</i></p>").arg(m_originalTitle.toHtmlEscaped());
    QStringList facts;
    if (!m_status.isEmpty()) facts.append(m_status.toHtmlEscaped());
    if (!m_ratingText.isEmpty()) facts.append(m_ratingText.toHtmlEscaped());
    if (!m_contentRating.isEmpty()) facts.append(m_contentRating.toHtmlEscaped());
    if (!m_publishedText.isEmpty()) facts.append(m_publishedText.toHtmlEscaped());
    if (!facts.isEmpty())
        html += QStringLiteral("<p><b>%1</b></p>").arg(facts.join(QStringLiteral(" · ")));
    if (!m_synopsis.isEmpty())
        html += QStringLiteral("<p>%1</p>").arg(m_synopsis.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br/>")));
    if (!m_visibleTagGroups.isEmpty()) {
        for (const QVariant &gv : m_visibleTagGroups) {
            const QVariantMap gm = gv.toMap();
            const QString cat = gm.value(QStringLiteral("category")).toString();
            const QVariantList tags = gm.value(QStringLiteral("tags")).toList();
            QStringList tagLabels;
            for (const QVariant &tv : tags) {
                const QVariantMap tm = tv.toMap();
                QString label = tm.value(QStringLiteral("displayText")).toString().toHtmlEscaped();
                if (tm.value(QStringLiteral("isRevealed")).toBool()) {
                    const QString subPath = tm.value(QStringLiteral("subPath")).toString();
                    if (!subPath.isEmpty())
                        label = subPath.toHtmlEscaped() + QStringLiteral(" › ") + label;
                    const QString w = tm.value(QStringLiteral("weightDisplay")).toString();
                    if (!w.isEmpty())
                        label += QStringLiteral(" [%1]").arg(w.toHtmlEscaped());
                }
                tagLabels.append(label);
            }
            html += QStringLiteral("<p><b>%1:</b> %2</p>").arg(cat.toHtmlEscaped(), tagLabels.join(QStringLiteral(", ")));
        }
    }
    html += QStringLiteral("</body></html>");
    return html;
}
