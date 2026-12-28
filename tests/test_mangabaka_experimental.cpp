// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "isolatedguitest.h"
#include "../providers/mangabaka/provider_mangabaka.h"
#include "../providers/mangabaka/provider_mangabaka_experimental.h"
#include "mangabakaexperimentalmodel.h"
#include "mangabakaexperimentalwidget.h"
#include "providerdefaults.h"
#include "providereligibility.h"
#include "resultdetailwindow.h"
#include "searchtab.h"
#include "settingsdialog.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QBuffer>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#ifdef KLOOKUP_HAS_QML_MANGABAKA
#include <QQuickItem>
#include <QQuickWidget>
#endif
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <QtTest>

namespace
{

class MockReply final : public QNetworkReply
{
public:
    MockReply(const QNetworkRequest &req,
              const QByteArray &body,
              int status = 200,
              const QByteArray &contentType = {},
              QObject *parent = nullptr)
        : QNetworkReply(parent)
        , m_body(body)
    {
        setRequest(req);
        setUrl(req.url());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        if (!contentType.isEmpty())
            setHeader(QNetworkRequest::ContentTypeHeader, contentType);
        open(QIODevice::ReadOnly);
        QTimer::singleShot(0, this, [this]() {
            setFinished(true);
            emit readyRead();
            emit finished();
        });
    }
    void abort() override { setFinished(true); }
    qint64 bytesAvailable() const override { return m_body.size() + QIODevice::bytesAvailable(); }

protected:
    qint64 readData(char *data, qint64 max) override
    {
        const qint64 n = qMin<qint64>(max, m_body.size() - m_pos);
        if (n <= 0)
            return -1;
        memcpy(data, m_body.constData() + m_pos, n);
        m_pos += n;
        return n;
    }

private:
    QByteArray m_body;
    qint64 m_pos = 0;
};

class CountingMockNam final : public QNetworkAccessManager
{
public:
    explicit CountingMockNam(QObject *parent = nullptr) : QNetworkAccessManager(parent) {}
    int requests = 0;
    QByteArray nextBody;
    int nextStatus = 200;
    QByteArray nextContentType;

protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *) override
    {
        ++requests;
        return new MockReply(request, nextBody, nextStatus, nextContentType, this);
    }
};

class ManualMockReply final : public QNetworkReply
{
public:
    explicit ManualMockReply(const QNetworkRequest &req, QObject *parent = nullptr)
        : QNetworkReply(parent)
    {
        setRequest(req);
        setUrl(req.url());
        open(QIODevice::ReadOnly);
    }

    void finishWith(const QByteArray &body, int status = 200, NetworkError err = NoError)
    {
        if (aborted || isFinished())
            return;
        m_body = body;
        m_pos = 0;
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        if (err != NoError)
            setError(err, QStringLiteral("Simulated network error"));
        setFinished(true);
        emit readyRead();
        emit finished();
    }

    void abort() override
    {
        if (aborted)
            return;
        aborted = true;
        setError(OperationCanceledError, QStringLiteral("Cancelled"));
        setFinished(true);
        emit finished();
    }

    qint64 bytesAvailable() const override { return (m_body.size() - m_pos) + QIODevice::bytesAvailable(); }
    bool aborted = false;

protected:
    qint64 readData(char *data, qint64 max) override
    {
        const qint64 n = qMin<qint64>(max, m_body.size() - m_pos);
        if (n <= 0)
            return -1;
        memcpy(data, m_body.constData() + m_pos, n);
        m_pos += n;
        return n;
    }

private:
    QByteArray m_body;
    qint64 m_pos = 0;
};

class ManualMockNam final : public QNetworkAccessManager
{
public:
    explicit ManualMockNam(QObject *parent = nullptr) : QNetworkAccessManager(parent) {}
    int requests = 0;
    QList<QPointer<ManualMockReply>> replies;

protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *) override
    {
        ++requests;
        auto *reply = new ManualMockReply(request, this);
        replies.append(reply);
        return reply;
    }
};

class HookedMangaBaka final : public ProviderMangaBaka
{
public:
    explicit HookedMangaBaka(QObject *parent = nullptr)
        : ProviderMangaBaka(parent)
    {
        mockNam = new CountingMockNam(this);
        m_nam = mockNam;
        m_forceSharedCacheForTesting = true;
    }
    void setManualNam(ManualMockNam *manual)
    {
        m_nam = manual;
        m_forceSharedCacheForTesting = true;
    }
    CountingMockNam *mockNam = nullptr;
};

class HookedMangaBakaExperimental final : public ProviderMangaBakaExperimental
{
public:
    explicit HookedMangaBakaExperimental(QObject *parent = nullptr)
        : ProviderMangaBakaExperimental(parent)
    {
        mockNam = new CountingMockNam(this);
        m_nam = mockNam;
        m_forceSharedCacheForTesting = true;
    }
    void setManualNam(ManualMockNam *manual)
    {
        m_nam = manual;
        m_forceSharedCacheForTesting = true;
    }
    CountingMockNam *mockNam = nullptr;
};

// Modeled directly on live https://api.mangabaka.org/v2/series/{id}?schema=full responses.
QByteArray realApiV2RichSeriesJson()
{
    return QByteArrayLiteral(
        "{"
        "  \"status\": 200,"
        "  \"data\": {"
        "    \"id\": 1995,"
        "    \"state\": \"active\","
        "    \"canonical_url\": \"https://mangabaka.org/manga/1995\","
        "    \"type\": \"manga\","
        "    \"status\": \"releasing\","
        "    \"original_language\": \"ja\","
        "    \"content_rating\": \"safe\","
        "    \"rating\": 89.4455714285714,"
        "    \"rating_count\": 595983,"
        "    \"is_licensed\": true,"
        "    \"final_volume\": \"14\","
        "    \"total_chapters\": \"140\","
        "    \"published\": {\"start_date\": \"2020-04-28\", \"end_date\": null},"
        "    \"description\": \"Beyond the Demon King's defeat.\\nWith <script>alert(1)</script> kept as plain text.\","
        "    \"authors\": [\"Kanehito Yamada\"],"
        "    \"artists\": [\"Tsukasa Abe\"],"
        "    \"publishers\": [{\"id\": 4531, \"name\": \"Shogakukan\", \"language\": \"ja\", \"canonical_url\": \"https://mangabaka.org/publisher/4531\"}],"
        "    \"titles\": ["
        "      {\"language\": \"en\", \"title\": \"Frieren: Beyond Journey's End\", \"traits\": [\"official\"], \"is_primary\": true},"
        "      {\"language\": \"ja\", \"title\": \"葬送のフリーレン\", \"traits\": [\"official\"], \"is_primary\": true},"
        "      {\"language\": \"ja-ro\", \"title\": \"Sousou no Frieren\", \"traits\": [\"official\"], \"is_primary\": false}"
        "    ],"
        "    \"tags\": ["
        "      {\"id\": 37, \"parent_id\": 542, \"level\": 2, \"series_count\": 15000, \"name\": \"Adventure\", \"name_path\": \"Themes > Adventure\", \"weight\": \"core\", \"is_genre\": true, \"is_spoiler\": false, \"is_explicit\": true, \"implied_by_tag_ids\": [], \"content_rating\": \"safe\", \"description\": \"\"},"
        "      {\"id\": 5, \"parent_id\": 542, \"level\": 2, \"series_count\": 9521, \"name\": \"Tragedy\", \"name_path\": \"Themes > Tragedy\", \"weight\": \"defining\", \"is_genre\": true, \"is_spoiler\": true, \"is_explicit\": true, \"implied_by_tag_ids\": [], \"content_rating\": \"safe\", \"description\": null},"
        "      {\"id\": 467, \"parent_id\": 444, \"level\": 3, \"series_count\": 548, \"name\": \"Kuudere\", \"name_path\": \"Character Archetype > Dere Types > Kuudere\", \"weight\": \"defining\", \"is_genre\": false, \"is_spoiler\": false, \"is_explicit\": true, \"implied_by_tag_ids\": [], \"content_rating\": \"safe\", \"description\": \"Characters who appear cool and calm.\"},"
        "      {\"id\": 3179, \"parent_id\": 1671, \"level\": 3, \"series_count\": 228, \"name\": \"Character Death\", \"name_path\": \"Narrative Tropes > Death Tropes > Character Death\", \"weight\": \"core\", \"is_genre\": false, \"is_spoiler\": true, \"is_explicit\": true, \"implied_by_tag_ids\": [], \"content_rating\": \"safe\", \"description\": \"A major character dies.\"},"
        "      {\"id\": 1006, \"parent_id\": 36, \"level\": 3, \"series_count\": 800, \"name\": \"Dark Fantasy\", \"name_path\": \"Settings > Fantasy > Dark Fantasy\", \"weight\": \"recurrent\", \"is_genre\": false, \"is_spoiler\": false, \"is_explicit\": true, \"implied_by_tag_ids\": [], \"content_rating\": \"suggestive\", \"description\": \"Grim fantasy setting.\"},"
        "      {\"id\": 1106, \"parent_id\": 536, \"level\": 3, \"series_count\": 410, \"name\": \"Priests\", \"name_path\": \"Occupations > Clergy > Priests\", \"weight\": \"incidental\", \"is_genre\": false, \"is_spoiler\": false, \"is_explicit\": true, \"implied_by_tag_ids\": [], \"content_rating\": \"safe\", \"description\": null},"
        "      {\"id\": 827, \"parent_id\": 467, \"level\": 4, \"series_count\": 640, \"name\": \"Kuudere Characters\", \"name_path\": \"Character Archetype > Dere Types > Kuudere > Kuudere Characters\", \"weight\": \"unweighted\", \"is_genre\": false, \"is_spoiler\": false, \"is_explicit\": false, \"implied_by_tag_ids\": [467], \"content_rating\": \"safe\", \"description\": null},"
        "      {\"id\": 898, \"parent_id\": 7506, \"level\": 3, \"series_count\": 1836, \"name\": \"Tragic Past\", \"name_path\": \"Narrative Tropes > Backstory > Tragic Past\", \"weight\": \"defining\", \"is_genre\": false, \"is_spoiler\": false, \"is_explicit\": false, \"implied_by_tag_ids\": [3179], \"content_rating\": \"safe\", \"description\": null},"
        "      {\"id\": 9001, \"parent_id\": 542, \"level\": 2, \"series_count\": 12, \"name\": \"Chrono Anchor\", \"name_path\": \"Themes > Chrono Anchor\", \"weight\": \"pivotal\", \"is_genre\": false, \"is_spoiler\": false, \"is_explicit\": true, \"implied_by_tag_ids\": [], \"content_rating\": \"erotica\", \"description\": \"Unknown future weight test.\"},"
        "      {\"id\": 600, \"parent_id\": 0, \"name\": \"Rootless\", \"weight\": \"incidental\", \"is_explicit\": true},"
        "      {\"id\": 601, \"parent_id\": 600, \"name\": \"Reconstructed Leaf\", \"weight\": \"incidental\", \"is_explicit\": true},"
        "      {\"id\": 602, \"parent_id\": 603, \"name\": \"Cycle Alpha\", \"weight\": \"unweighted\", \"is_explicit\": true},"
        "      {\"id\": 603, \"parent_id\": 602, \"name\": \"Cycle Beta\", \"weight\": \"unweighted\", \"is_explicit\": true}"
        "    ],"
        "    \"source\": {\"anilist\": {\"id\": 118586, \"rating\": 8.7, \"rating_normalized\": 87}, \"my_anime_list\": {\"id\": 126287, \"rating\": 8.87, \"rating_normalized\": 89}},"
        "    \"links\": ["
        "      {\"name_display\": \"VIZ\", \"url\": \"https://www.viz.com/frieren\", \"type\": \"webplatform\", \"language\": \"en\"},"
        "      {\"name_display\": \"Unsafe\", \"url\": \"javascript:alert(1)\", \"type\": \"info\"}"
        "    ],"
        "    \"cover\": {\"x250\": \"https://cdn.mangabaka.dev/imgproxy/plain/x250@1/sample\"}"
        "  }"
        "}");
}

QByteArray sparseSeriesJson()
{
    return QByteArrayLiteral(
        "{"
        "  \"status\": 200,"
        "  \"data\": {"
        "    \"id\": 777,"
        "    \"titles\": [{\"language\": \"en\", \"title\": \"Minimal Work\", \"is_primary\": true}]"
        "  }"
        "}");
}

QByteArray createTestPngBytes()
{
    QImage img(120, 170, QImage::Format_RGB32);
    img.fill(QColor(QStringLiteral("#3b4252")));
    QPainter painter(&img);
    painter.setPen(QColor(QStringLiteral("#eceff4")));
    painter.drawText(img.rect(), Qt::AlignCenter, QStringLiteral("COVER"));
    QByteArray out;
    QBuffer buf(&out);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return out;
}

QPalette makePalette(bool dark)
{
    QPalette pal;
    if (dark) {
        pal.setColor(QPalette::Window, QColor(QStringLiteral("#232629")));
        pal.setColor(QPalette::Base, QColor(QStringLiteral("#1d2023")));
        pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#2a2e32")));
        pal.setColor(QPalette::Text, QColor(QStringLiteral("#eff0f1")));
        pal.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#9ca3af")));
        pal.setColor(QPalette::Button, QColor(QStringLiteral("#31363b")));
        pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#eff0f1")));
        pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#3daee9")));
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::Link, QColor(QStringLiteral("#61afef")));
        pal.setColor(QPalette::Mid, QColor(QStringLiteral("#4d5359")));
    } else {
        pal.setColor(QPalette::Window, QColor(QStringLiteral("#eff0f1")));
        pal.setColor(QPalette::Base, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#f7f7f8")));
        pal.setColor(QPalette::Text, QColor(QStringLiteral("#232629")));
        pal.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#6b7280")));
        pal.setColor(QPalette::Button, QColor(QStringLiteral("#fcfcfc")));
        pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#232629")));
        pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#3daee9")));
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::Link, QColor(QStringLiteral("#2980b9")));
        pal.setColor(QPalette::Mid, QColor(QStringLiteral("#bdc3c7")));
    }
    return pal;
}

} // namespace

class TestMangaBakaExperimental : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        ProviderMangaBaka::clearSharedCache();
        MangaBakaExperimentalModel::clearSessionOverrides();
        auto cfg = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
        cfg->deleteGroup(QStringLiteral("DisplayPreferences"));
        cfg->deleteGroup(QStringLiteral("DisplayPreferences-mangabaka_experimental"));
        cfg->deleteGroup(QStringLiteral("Languages"));
        cfg->deleteGroup(QStringLiteral("Providers"));
        cfg->deleteGroup(QStringLiteral("ProviderGroups"));
        cfg->deleteGroup(QStringLiteral("Provider-mangabaka"));
        cfg->deleteGroup(QStringLiteral("Provider-mangabaka_experimental"));
        cfg->sync();
    }

    void testCoexistenceDefaultPolicyAndIndependentOptions()
    {
        ProviderMangaBaka standard;
        ProviderMangaBakaExperimental exp;
        QCOMPARE(standard.id(), QStringLiteral("mangabaka"));
        QCOMPARE(exp.id(), QStringLiteral("mangabaka_experimental"));
        QVERIFY(standard.name() != exp.name());

        QVERIFY(ProviderDefaults::enabled(QStringLiteral("mangabaka")));
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY(ProviderDefaults::enabled(QStringLiteral("mangabaka_experimental")));
#else
        QVERIFY(!ProviderDefaults::enabled(QStringLiteral("mangabaka_experimental")));
#endif

        // Explicit user disablement persists through ProviderDefaults & ProviderEligibility
        KConfigGroup providerSettings(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Providers"));
        providerSettings.writeEntry(QStringLiteral("mangabaka_experimental_Enabled"), false);
        providerSettings.sync();
        QVERIFY(!ProviderDefaults::enabled(providerSettings, QStringLiteral("mangabaka_experimental")));
        const auto decision = ProviderEligibility::resolve(
            providerSettings,
            KConfigGroup(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("ProviderGroups")),
            QStringLiteral("mangabaka_experimental"),
            ProviderClassification::builtin(QStringLiteral("mangabaka_experimental")));
        QVERIFY(!decision.enabled);
        QVERIFY(!ProviderDefaults::reason(QStringLiteral("mangabaka_experimental")).isEmpty());

        // Format options are saved independently per provider in SettingsDialog
        SettingsDialog dialog({&standard, &exp});
        auto *list = dialog.findChild<QListWidget *>(QStringLiteral("nativeProviders"));
        QVERIFY(list != nullptr);
        list->setCurrentRow(0);
        QGroupBox *stdBox = nullptr;
        for (auto *box : dialog.findChildren<QGroupBox *>()) {
            if (box->title() == QStringLiteral("MangaBaka formats"))
                stdBox = box;
        }
        QVERIFY(stdBox != nullptr);
        auto *stdAll = stdBox->findChild<QCheckBox *>(QStringLiteral("allFormats"));
        auto *stdNovel = stdBox->findChild<QCheckBox *>(QStringLiteral("format_novel"));
        QVERIFY(stdAll && stdNovel);
        stdAll->setChecked(false);
        stdNovel->setChecked(true);
        dialog.button(QDialogButtonBox::Apply)->click();

        QCOMPARE(standard.formats(), QStringList({QStringLiteral("novel")}));
        QVERIFY(exp.formats().isEmpty());
        ProviderMangaBaka reloadedStd;
        ProviderMangaBakaExperimental reloadedExp;
        QCOMPARE(reloadedStd.formats(), QStringList({QStringLiteral("novel")}));
        QVERIFY(reloadedExp.formats().isEmpty());
    }

    void testRealApiV2TagsWeightsHierarchySpoilersAndFiltering()
    {
        HookedMangaBakaExperimental provider;
        provider.mockNam->nextBody = realApiV2RichSeriesJson();

        QSignalSpy detailSpy(&provider, &SearchProvider::detailsCompleted);
        provider.requestDetails(QStringLiteral("1995"), QString(), 7);
        QTRY_COMPARE(detailSpy.count(), 1);
        const SearchDetails details = detailSpy.first().at(1).value<SearchDetails>();
        QCOMPARE(details.result.id, QStringLiteral("1995"));
        QVERIFY(MangaBakaExperimentalModel::isExperimentalResult(provider.id(), details.result));

        MangaBakaExperimentalModel model;
        CountingMockNam artworkNam;
        artworkNam.nextBody = createTestPngBytes();
        model.setNetworkAccessManager(&artworkNam);
        model.setResult(details.result, details.metadata, details.content, provider.name());

        // Privacy-first artwork policy & precision-trimmed rating
        QCOMPARE(artworkNam.requests, 0);
        QCOMPARE(model.artworkState(), QStringLiteral("hidden"));
        QCOMPARE(model.ratingText(), QStringLiteral("89.4 / 100"));
        QCOMPARE(model.ratingCount(), 595983);
        QCOMPARE(model.preferredTitle(), QStringLiteral("Frieren: Beyond Journey's End"));
        QVERIFY(!model.originalTitle().isEmpty());
        QVERIFY(model.synopsis().contains(QStringLiteral("<script>alert(1)</script>")));
        QCOMPARE(model.externalLinks().size(), 1);
        QCOMPARE(model.allTitles().size(), 3);
        QVERIFY(model.hasMoreTitles());

        // Official weight counts across all 5 official weights + 1 unknown future weight
        QCOMPARE(model.totalTagCount(), 13);
        const QVariantMap tierCounts = model.weightTierCounts();
        QCOMPARE(tierCounts.value(QStringLiteral("core")).toInt(), 2);
        QCOMPARE(tierCounts.value(QStringLiteral("defining")).toInt(), 3);
        QCOMPARE(tierCounts.value(QStringLiteral("recurrent")).toInt(), 1);
        QCOMPARE(tierCounts.value(QStringLiteral("incidental")).toInt(), 3);
        QCOMPARE(tierCounts.value(QStringLiteral("unweighted")).toInt(), 3);
        QCOMPARE(tierCounts.value(QStringLiteral("unknown")).toInt(), 1);

        // Default: minimumTagWeight == "defining", showImpliedTags == false, revealSpoilers == false
        QCOMPARE(model.minimumTagWeight(), QStringLiteral("defining"));
        QVERIFY(!model.showImpliedTags());
        QVERIFY(!model.revealSpoilers());
        QCOMPARE(model.hiddenImpliedCount(), 1); // Tragic Past (defining, implied)
        QCOMPARE(model.visibleTagCount(), 4);    // Adventure, Tragedy (spoiler genre), Character Death (spoiler), Kuudere

        // Grouped hierarchy: Genres first, then sorted taxonomy categories with subPath
        const QVariantList groups = model.visibleTagGroups();
        QCOMPARE(groups.size(), 3);
        QCOMPARE(groups.at(0).toMap().value(QStringLiteral("category")).toString(), QStringLiteral("Genres"));
        QCOMPARE(groups.at(0).toMap().value(QStringLiteral("tags")).toList().size(), 2);
        QCOMPARE(groups.at(1).toMap().value(QStringLiteral("category")).toString(), QStringLiteral("Character Archetype"));
        const QVariantMap kuudere = groups.at(1).toMap().value(QStringLiteral("tags")).toList().first().toMap();
        QCOMPARE(kuudere.value(QStringLiteral("subPath")).toString(), QStringLiteral("Dere Types"));
        QCOMPARE(groups.at(2).toMap().value(QStringLiteral("category")).toString(), QStringLiteral("Narrative Tropes"));

        // Spoiler masking: Tragedy & Character Death are masked, never leaked by selectTag or text filter
        int charDeathIdx = -1;
        int tragicPastIdx = -1;
        for (const QVariant &tv : model.visibleTags()) {
            const QVariantMap tm = tv.toMap();
            if (tm.value(QStringLiteral("id")).toInt() == 3179) {
                charDeathIdx = tm.value(QStringLiteral("index")).toInt();
                QVERIFY(!tm.value(QStringLiteral("isRevealed")).toBool());
                QCOMPARE(tm.value(QStringLiteral("displayText")).toString(), QStringLiteral("Spoiler — reveal"));
                QVERIFY(tm.value(QStringLiteral("name")).toString().isEmpty());
                QVERIFY(tm.value(QStringLiteral("description")).toString().isEmpty());
            }
        }
        QVERIFY(charDeathIdx >= 0);

        model.selectTag(charDeathIdx);
        QCOMPARE(model.selectedTagName(), QStringLiteral("Hidden spoiler tag"));
        QVERIFY(model.selectedTagPath().isEmpty());
        QVERIFY(model.selectedTagIsSpoiler());
        QVERIFY(!model.selectedTagIsRevealed());

        model.setTagFilterText(QStringLiteral("Character Death"));
        QCOMPARE(model.visibleTagCount(), 0);
        model.setTagFilterText(QStringLiteral("Tragedy"));
        QCOMPARE(model.visibleTagCount(), 0);
        model.setTagFilterText({});

        // Enabling implied tags shows Tragic Past, without leaking masked implier Character Death
        model.setShowImpliedTags(true);
        QCOMPARE(model.visibleTagCount(), 5);
        for (const QVariant &tv : model.visibleTags()) {
            const QVariantMap tm = tv.toMap();
            if (tm.value(QStringLiteral("id")).toInt() == 898) {
                tragicPastIdx = tm.value(QStringLiteral("index")).toInt();
                QVERIFY(tm.value(QStringLiteral("impliedByText")).toString().contains(QStringLiteral("hidden spoiler tag")));
            }
        }
        QVERIFY(tragicPastIdx >= 0);

        // Deliberate spoiler reveal reveals Character Death, updates implier text & allows text filter match
        model.toggleSpoilerTag(charDeathIdx);
        model.selectTag(charDeathIdx);
        QCOMPARE(model.selectedTagName(), QStringLiteral("Character Death"));
        QVERIFY(model.selectedTagMetaLine().contains(QStringLiteral("228 series")));
        QCOMPARE(model.selectedTagDescription(), QStringLiteral("A major character dies."));
        model.selectTag(tragicPastIdx);
        QVERIFY(model.selectedTagMetaLine().contains(QStringLiteral("Character Death")));

        model.setTagFilterText(QStringLiteral("Character Death"));
        QCOMPARE(model.visibleTagCount(), 1);
        model.setTagFilterText({});

        // Text filter does NOT bypass implied filter
        model.setShowImpliedTags(false);
        model.setTagFilterText(QStringLiteral("Tragic Past"));
        QCOMPARE(model.visibleTagCount(), 0);
        model.setTagFilterText({});

        // Selectable minimum-weight levels across all 5 official tiers + All (including unknown)
        model.setShowImpliedTags(true);
        model.setMinimumTagWeight(QStringLiteral("core"));
        QCOMPARE(model.visibleTagCount(), 2);

        // Text filter does NOT bypass minimumTagWeight; instead reports hiddenMatchesBelowWeightCount
        model.setTagFilterText(QStringLiteral("Dark Fantasy"));
        QCOMPARE(model.visibleTagCount(), 0);
        QCOMPARE(model.hiddenMatchesBelowWeightCount(), 1);
        model.setTagFilterText({});

        model.setMinimumTagWeight(QStringLiteral("defining"));
        QCOMPARE(model.visibleTagCount(), 5);
        model.setMinimumTagWeight(QStringLiteral("recurrent"));
        QCOMPARE(model.visibleTagCount(), 6);
        model.setMinimumTagWeight(QStringLiteral("incidental"));
        QCOMPARE(model.visibleTagCount(), 9);
        model.setMinimumTagWeight(QStringLiteral("unweighted"));
        QCOMPARE(model.visibleTagCount(), 12);
        model.setMinimumTagWeight(QStringLiteral("all"));
        QCOMPARE(model.visibleTagCount(), 13);

        // Verify unknown weight, content advisory, reconstructed parent_id path, and ranking order
        bool sawUnknown = false;
        bool sawReconstructed = false;
        bool sawAdvisory = false;
        QMap<QString, int> ranks;
        for (const QVariant &tv : model.visibleTags()) {
            const QVariantMap tm = tv.toMap();
            ranks.insert(tm.value(QStringLiteral("weightLabel")).toString(),
                         tm.value(QStringLiteral("weightRank")).toInt());
            if (tm.value(QStringLiteral("id")).toInt() == 9001) {
                sawUnknown = true;
                QCOMPARE(tm.value(QStringLiteral("weightRank")).toInt(), 0);
                QCOMPARE(tm.value(QStringLiteral("weightDisplay")).toString(), QStringLiteral("pivotal"));
                QVERIFY(tm.value(QStringLiteral("isContentAdvisory")).toBool());
            }
            if (tm.value(QStringLiteral("id")).toInt() == 601) {
                sawReconstructed = (tm.value(QStringLiteral("namePath")).toString() == QStringLiteral("Rootless > Reconstructed Leaf"));
            }
            if (tm.value(QStringLiteral("id")).toInt() == 1006) {
                sawAdvisory = tm.value(QStringLiteral("isContentAdvisory")).toBool() &&
                              tm.value(QStringLiteral("contentRating")).toString() == QStringLiteral("suggestive");
            }
        }
        QVERIFY(sawUnknown);
        QVERIFY(sawReconstructed);
        QVERIFY(sawAdvisory);
        QCOMPARE(ranks.value(QStringLiteral("core")), 5);
        QCOMPARE(ranks.value(QStringLiteral("defining")), 4);
        QCOMPARE(ranks.value(QStringLiteral("recurrent")), 3);
        QCOMPARE(ranks.value(QStringLiteral("incidental")), 2);
        QCOMPARE(ranks.value(QStringLiteral("unweighted")), 1);
        QCOMPARE(ranks.value(QStringLiteral("pivotal")), 0);

        // Also validate existing repository fixture mangabaka-full.json
        QFile fixture(QStringLiteral(FIXTURE_DIR "/mangabaka-full.json"));
        QVERIFY(fixture.open(QIODevice::ReadOnly));
        provider.mockNam->nextBody = fixture.readAll();
        QSignalSpy fixtureSpy(&provider, &SearchProvider::detailsCompleted);
        provider.requestDetails(QStringLiteral("84926"), QString(), 8);
        QTRY_COMPARE(fixtureSpy.count(), 1);
        const SearchDetails fixtureDetails = fixtureSpy.last().at(1).value<SearchDetails>();
        MangaBakaExperimentalModel fixtureModel;
        fixtureModel.setResult(fixtureDetails.result, fixtureDetails.metadata, fixtureDetails.content, provider.name());
        QCOMPARE(fixtureModel.totalTagCount(), 7);
        QCOMPARE(fixtureModel.visibleTagCount(), 1); // only Travel is defining
        fixtureModel.setMinimumTagWeight(QStringLiteral("all"));
        QCOMPARE(fixtureModel.visibleTagCount(), 7);
    }

    void testSparseMetadataAndPreferencesHierarchy()
    {
        HookedMangaBakaExperimental provider;
        provider.mockNam->nextBody = sparseSeriesJson();
        QSignalSpy spy(&provider, &SearchProvider::detailsCompleted);
        provider.requestDetails(QStringLiteral("777"), QString(), 1);
        QTRY_COMPARE(spy.count(), 1);
        const SearchDetails details = spy.first().at(1).value<SearchDetails>();

        MangaBakaExperimentalModel model;
        model.setResult(details.result, details.metadata, details.content, provider.name());
        QCOMPARE(model.preferredTitle(), QStringLiteral("Minimal Work"));
        QCOMPARE(model.artworkState(), QStringLiteral("none"));
        QCOMPARE(model.totalTagCount(), 0);
        QCOMPARE(model.visibleTagCount(), 0);
        QVERIFY(model.synopsis().isEmpty());
        QVERIFY(model.externalLinks().isEmpty());

        // Built-in -> Global -> Provider -> Per-result preference precedence (#144)
        QCOMPARE(model.minimumTagWeight(), QStringLiteral("defining"));
        QVERIFY(!model.showImpliedTags());

        model.setMinimumTagWeight(QStringLiteral("incidental"));
        model.saveAsGlobalDefault();
        model.setMinimumTagWeight(QStringLiteral("recurrent"));
        model.setShowImpliedTags(true);
        model.saveAsProviderDefault();

        MangaBakaExperimentalModel fresh;
        fresh.setResult(details.result, details.metadata, details.content, provider.name());
        QCOMPARE(fresh.minimumTagWeight(), QStringLiteral("recurrent"));
        QVERIFY(fresh.showImpliedTags());

        // Per-result override is temporary until promoted or reset
        fresh.setMinimumTagWeight(QStringLiteral("core"));
        QCOMPARE(fresh.minimumTagWeight(), QStringLiteral("core"));
        fresh.resetPerResultOverrides();
        QCOMPARE(fresh.minimumTagWeight(), QStringLiteral("recurrent"));

        // Clearing provider default falls back to saved global default ("incidental")
        fresh.clearProviderDefault();
        QCOMPARE(fresh.minimumTagWeight(), QStringLiteral("incidental"));
        QVERIFY(!fresh.showImpliedTags());
    }

    void testArtworkPolicyAndSecurity()
    {
        HookedMangaBakaExperimental provider;
        provider.mockNam->nextBody = realApiV2RichSeriesJson();
        QSignalSpy spy(&provider, &SearchProvider::detailsCompleted);
        provider.requestDetails(QStringLiteral("1995"), QString(), 1);
        QTRY_COMPARE(spy.count(), 1);
        const SearchDetails details = spy.first().at(1).value<SearchDetails>();

        MangaBakaExperimentalModel model;
        CountingMockNam artworkNam;
        artworkNam.nextBody = createTestPngBytes();
        artworkNam.nextContentType = QByteArrayLiteral("image/png");
        model.setNetworkAccessManager(&artworkNam);
        model.setResult(details.result, details.metadata, details.content, provider.name());

        QCOMPARE(artworkNam.requests, 0);
        QCOMPARE(model.artworkState(), QStringLiteral("hidden"));

        // Explicit click-to-load PNG succeeds
        model.loadArtwork();
        QTRY_COMPARE(model.artworkState(), QStringLiteral("loaded"));
        QCOMPARE(artworkNam.requests, 1);
        QVERIFY(model.artworkSource().startsWith(QStringLiteral("data:image/png;base64,")));

        // Clear artwork returns to privacy-masked hidden state
        model.clearArtwork();
        QCOMPARE(model.artworkState(), QStringLiteral("hidden"));
        QVERIFY(model.artworkSource().isEmpty());

        // Reject SVG MIME type
        artworkNam.nextContentType = QByteArrayLiteral("image/svg+xml");
        artworkNam.nextBody = QByteArrayLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\"></svg>");
        model.loadArtwork();
        QTRY_COMPARE(model.artworkState(), QStringLiteral("error"));
        QVERIFY(model.artworkError().contains(QStringLiteral("MIME"), Qt::CaseInsensitive));

        // Reject non-HTTPS cover URL
        SearchResult httpCover = details.result;
        QVariantMap payload = httpCover.additionalData.value(QStringLiteral("mangabaka_experimental_v2")).toMap();
        payload.insert(QStringLiteral("cover_url"), QStringLiteral("http://insecure.example.org/cover.jpg"));
        httpCover.additionalData.insert(QStringLiteral("mangabaka_experimental_v2"), payload);
        model.setResult(httpCover, details.metadata, details.content, provider.name());
        model.loadArtwork();
        QCOMPARE(model.artworkState(), QStringLiteral("error"));
        QCOMPARE(artworkNam.requests, 2); // no new request launched for http:// URL
    }

    void testSearchTabQmlLightDarkAndFallback()
    {
        SearchTab tab(QStringLiteral("Frieren"));
        HookedMangaBakaExperimental expProv;
        expProv.mockNam->nextBody = realApiV2RichSeriesJson();
        QSignalSpy spy(&expProv, &SearchProvider::detailsCompleted);
        expProv.requestDetails(QStringLiteral("1995"), QString(), 9);
        QTRY_COMPARE(spy.count(), 1);
        const auto expDetails = spy.first().at(1).value<SearchDetails>();

        SearchResult stdResult;
        stdResult.id = QStringLiteral("100");
        stdResult.title = QStringLiteral("Standard MangaBaka");
        stdResult.description = QStringLiteral("Standard HTML summary.");
        stdResult.type = QStringLiteral("Manga");

        tab.addResults(QStringLiteral("MangaBaka"), {stdResult}, QStringLiteral("mangabaka"));
        tab.addResults(QStringLiteral("MangaBaka Experimental"), {expDetails.result}, QStringLiteral("mangabaka_experimental"));

        auto *tree = tab.findChild<QTreeWidget *>(QStringLiteral("resultsTree"));
        auto *summaryStack = tab.findChild<QStackedWidget *>(QStringLiteral("detailSummaryStack"));
        auto *stdView = tab.findChild<QTextBrowser *>(QStringLiteral("detailsView"));
        auto *expView = tab.findChild<MangaBakaExperimentalWidget *>(QStringLiteral("mangaBakaExperimentalSurface"));
        QVERIFY(tree && summaryStack && stdView && expView);

        // Selecting standard MangaBaka uses unchanged QTextBrowser page
        auto *stdItem = tree->topLevelItem(0)->child(0);
        tree->setCurrentItem(stdItem);
        emit tree->itemClicked(stdItem, 0);
        QCOMPARE(summaryStack->currentWidget(), stdView);
        QVERIFY(stdView->toPlainText().contains(QStringLiteral("Standard HTML summary.")));

        // Selecting MangaBaka Experimental activates QML or HTML fallback cleanly
        auto *expItem = tree->topLevelItem(1)->child(0);
        tree->setCurrentItem(expItem);
        emit tree->itemClicked(expItem, 0);
        QCOMPARE(summaryStack->currentWidget(), expView);
        QVERIFY(tab.findChild<QWidget *>(QStringLiteral("detailSplitter")) == nullptr);
        QVERIFY(tab.findChild<QWidget *>(QStringLiteral("structuredMetadata")) == nullptr);
        QCOMPARE(summaryStack->parentWidget(), tab.findChild<QWidget *>(QStringLiteral("detailContainer")));

#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(expView->isUsingQml(), qPrintable(expView->qmlErrors().join(QLatin1Char('\n'))));
        auto *quickWidget = expView->findChild<QQuickWidget *>(QStringLiteral("mangaBakaExperimentalQuickView"));
        QVERIFY(quickWidget != nullptr);
        QQuickItem *rootObj = quickWidget->rootObject();
        QVERIFY(rootObj != nullptr);

        for (const char *name : {"weightFilter_core", "weightFilter_defining", "weightFilter_recurrent",
                                 "weightFilter_incidental", "weightFilter_all", "tagFilterInput",
                                 "toggleImpliedTagsButton", "toggleSpoilersButton", "externalLinksCard"}) {
            QVERIFY2(rootObj->findChild<QQuickItem *>(QString::fromLatin1(name)) != nullptr, name);
        }

        // Verify QML minimum-weight button updates model
        auto *allBtn = rootObj->findChild<QQuickItem *>(QStringLiteral("weightFilter_all"));
        QVERIFY(QMetaObject::invokeMethod(allBtn, "click"));
        QCOMPARE(expView->model()->minimumTagWeight(), QStringLiteral("all"));
#else
        QVERIFY(!expView->isUsingQml());
        auto *fallbackBrowser = expView->findChild<QTextBrowser *>(QStringLiteral("mangaBakaExperimentalFallbackView"));
        QVERIFY(fallbackBrowser != nullptr);
        QVERIFY(fallbackBrowser->toPlainText().contains(QStringLiteral("Adventure")));
        QVERIFY(!fallbackBrowser->toPlainText().contains(QStringLiteral("Character Death")));
#endif

        // Light and Dark theme rendering in ResultDetailWindow
        ResultDetailWindow win(expDetails.result, QStringLiteral("MangaBaka Experimental"), expDetails.metadata, expDetails.content);
        win.resize(920, 760);
        auto *winExp = win.findChild<MangaBakaExperimentalWidget *>(QStringLiteral("mangaBakaExperimentalSurface"));
        QVERIFY(winExp != nullptr);
        winExp->model()->setArtworkImageDataForTesting(createTestPngBytes());

        const QString captureDir = qEnvironmentVariable("KLOOKUP_CAPTURE_SCREENSHOT_DIR");
        for (bool dark : {false, true}) {
            win.setPalette(makePalette(dark));
            winExp->setPalette(makePalette(dark));
            win.show();
            QCoreApplication::processEvents();
            QTest::qWait(40);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
            QVERIFY2(winExp->isUsingQml(), qPrintable(winExp->qmlErrors().join(QLatin1Char('\n'))));
            QCOMPARE(winExp->model()->colorWindow(), dark ? QStringLiteral("#232629") : QStringLiteral("#eff0f1"));
            const QPixmap shot = winExp->grab();
            QVERIFY(!shot.isNull());
            const QImage img = shot.toImage();
            const QColor corner = img.pixelColor(2, 2);
            QVERIFY(dark ? (corner.lightness() < 80) : (corner.lightness() > 180));
            if (!captureDir.isEmpty()) {
                QDir().mkpath(captureDir);
                img.save(captureDir + (dark ? QStringLiteral("/mangabaka-exp-dark.png")
                                           : QStringLiteral("/mangabaka-exp-light.png")));
            }
#else
            QVERIFY(!winExp->isUsingQml());
#endif
        }
    }

    void testExperimentalDetailScrollsToFooter()
    {
#ifndef KLOOKUP_HAS_QML_MANGABAKA
        QSKIP("Qt Quick presentation is not built");
#else
        HookedMangaBakaExperimental provider;
        provider.mockNam->nextBody = realApiV2RichSeriesJson();
        QSignalSpy spy(&provider, &SearchProvider::detailsCompleted);
        provider.requestDetails(QStringLiteral("1995"), QString(), 9);
        QTRY_COMPARE(spy.count(), 1);
        const auto details = spy.first().at(1).value<SearchDetails>();
        MangaBakaExperimentalWidget widget;
        widget.resize(440, 260);
        widget.setResult(details.result, details.metadata, details.content, QStringLiteral("MangaBaka Experimental"));
        widget.show();
        QVERIFY2(widget.isUsingQml(), qPrintable(widget.qmlErrors().join(QLatin1Char('\n'))));
        auto *quick = widget.findChild<QQuickWidget *>(QStringLiteral("mangaBakaExperimentalQuickView"));
        QVERIFY(quick && quick->rootObject());
        auto *root = quick->rootObject();
        auto *column = root->findChild<QQuickItem *>(QStringLiteral("mangaBakaDetailColumn"));
        auto *footer = root->findChild<QQuickItem *>(QStringLiteral("mangaBakaAttributionFooter"));
        QVERIFY(column && footer);
        auto *viewport = root->property("contentItem").value<QQuickItem *>();
        QVERIFY(viewport);
        QTRY_VERIFY(viewport->height() > 0 && column->implicitHeight() > viewport->height());
        QTRY_VERIFY(qAbs(root->property("contentHeight").toReal() - (column->implicitHeight() + 24)) < 1);
        const qreal end = viewport->property("originY").toReal() + root->property("contentHeight").toReal() - viewport->height();
        QVERIFY(end > viewport->property("originY").toReal());
        QVERIFY(viewport->setProperty("contentY", end));
        QTRY_VERIFY(footer->mapToItem(viewport, QPointF(0, footer->height())).y() <= viewport->height() + 1);
        QVERIFY(footer->mapToItem(viewport, QPointF(0, 0)).y() >= 0);

        // On widening the viewport the vertical extent is recomputed from the
        // wrapping layout, not frozen at the initial or background size.
        widget.resize(900, 400);
        QTRY_VERIFY(quick->width() >= 850);
        QTRY_VERIFY(qAbs(root->property("contentHeight").toReal() - (column->implicitHeight() + 24)) < 1);
        QTRY_VERIFY(qAbs(root->property("contentWidth").toReal() - root->property("availableWidth").toReal()) < 1);
#endif
    }

    void testSharedCacheCoalescingCancellationTtlAndBounds()
    {
        HookedMangaBaka standard;
        HookedMangaBakaExperimental experimental;
        ManualMockNam manualNam;
        standard.setManualNam(&manualNam);
        experimental.setManualNam(&manualNam);

        const QByteArray searchJson =
            QByteArrayLiteral("{\"data\":[{\"id\":1995,\"titles\":[{\"language\":\"en\",\"title\":\"Frieren\",\"is_primary\":true}],\"type\":\"manga\"}]}");

        // 1. Concurrent identical search requests coalesce to 1 HTTP request while preserving independent decoration
        QSignalSpy stdSearchSpy(&standard, &SearchProvider::pageCompleted);
        QSignalSpy expSearchSpy(&experimental, &SearchProvider::pageCompleted);
        standard.requestPage(QStringLiteral("frieren"), QString(), 1);
        experimental.requestPage(QStringLiteral("frieren"), QString(), 2);
        QCOMPARE(manualNam.requests, 1);
        QCOMPARE(ProviderMangaBaka::sharedCacheNetworkRequestCount(), 1);
        manualNam.replies.last()->finishWith(searchJson);
        QTRY_COMPARE(stdSearchSpy.count(), 1);
        QTRY_COMPARE(expSearchSpy.count(), 1);
        QCOMPARE(manualNam.requests, 1);
        QVERIFY(!MangaBakaExperimentalModel::isExperimentalResult(standard.id(), stdSearchSpy.first().at(1).value<SearchPage>().results.first()));
        QVERIFY(MangaBakaExperimentalModel::isExperimentalResult(experimental.id(), expSearchSpy.first().at(1).value<SearchPage>().results.first()));

        // 2. Concurrent identical detail requests coalesce to 1 HTTP request
        QSignalSpy stdDetailSpy(&standard, &SearchProvider::detailsCompleted);
        QSignalSpy expDetailSpy(&experimental, &SearchProvider::detailsCompleted);
        standard.requestDetails(QStringLiteral("1995"), QString(), 3);
        experimental.requestDetails(QStringLiteral("1995"), QString(), 4);
        QCOMPARE(manualNam.requests, 2);
        manualNam.replies.last()->finishWith(realApiV2RichSeriesJson());
        QTRY_COMPARE(stdDetailSpy.count(), 1);
        QTRY_COMPARE(expDetailSpy.count(), 1);
        QVERIFY(!MangaBakaExperimentalModel::isExperimentalResult(standard.id(), stdDetailSpy.first().at(1).value<SearchDetails>().result));
        QVERIFY(MangaBakaExperimentalModel::isExperimentalResult(experimental.id(), expDetailSpy.first().at(1).value<SearchDetails>().result));

        // 3. Cancel one concurrent waiter mid-flight: remaining waiter still receives result
        QSignalSpy stdCancelSpy(&standard, &SearchProvider::pageCompleted);
        QSignalSpy expSurviveSpy(&experimental, &SearchProvider::pageCompleted);
        standard.requestPage(QStringLiteral("concurrent-partial-cancel"), QString(), 5);
        experimental.requestPage(QStringLiteral("concurrent-partial-cancel"), QString(), 6);
        QCOMPARE(manualNam.requests, 3);
        auto *partialReply = manualNam.replies.last().data();
        standard.cancelRequests();
        QVERIFY(!partialReply->aborted);
        partialReply->finishWith(searchJson);
        QTRY_COMPARE(expSurviveSpy.count(), 1);
        QCoreApplication::processEvents();
        QCOMPARE(stdCancelSpy.count(), 0);

        // 4. Cancel ALL concurrent waiters mid-flight: underlying QNetworkReply is aborted
        QSignalSpy stdAllCancelSpy(&standard, &SearchProvider::pageCompleted);
        QSignalSpy expAllCancelSpy(&experimental, &SearchProvider::pageCompleted);
        standard.requestPage(QStringLiteral("concurrent-full-cancel"), QString(), 7);
        experimental.requestPage(QStringLiteral("concurrent-full-cancel"), QString(), 8);
        QCOMPARE(manualNam.requests, 4);
        QPointer<ManualMockReply> fullCancelReply = manualNam.replies.last();
        standard.cancelRequests();
        QVERIFY(fullCancelReply && !fullCancelReply->aborted);
        experimental.cancelRequests();
        QVERIFY(!fullCancelReply || fullCancelReply->aborted);
        QCoreApplication::processEvents();
        QCOMPARE(stdAllCancelSpy.count(), 0);
        QCOMPARE(expAllCancelSpy.count(), 0);

        // 5. Stale cached response guard: cancel queued cache hit before event loop ticks
        QSignalSpy staleCancelSpy(&experimental, &SearchProvider::pageCompleted);
        experimental.requestPage(QStringLiteral("frieren"), QString(), 9);
        experimental.cancelRequests();
        QCoreApplication::processEvents();
        QTest::qWait(20);
        QCOMPARE(staleCancelSpy.count(), 0);

        // Superseding a queued cache hit with a different query emits only the newer query
        QSignalSpy supersedeSpy(&experimental, &SearchProvider::pageCompleted);
        experimental.requestPage(QStringLiteral("frieren"), QString(), 10);
        experimental.requestPage(QStringLiteral("supersede-query"), QString(), 11);
        QCOMPARE(manualNam.requests, 5);
        manualNam.replies.last()->finishWith(
            QByteArrayLiteral("{\"data\":[{\"id\":2020,\"titles\":[{\"language\":\"en\",\"title\":\"Newer\",\"is_primary\":true}],\"type\":\"manga\"}]}"));
        QTRY_COMPARE(supersedeSpy.count(), 1);
        QCOMPARE(supersedeSpy.first().at(0).toULongLong(), quint64(11));

        // 6. TTL expiration evicts stale cache entry
        ProviderMangaBaka::clearSharedCache();
        CountingMockNam countingNam;
        countingNam.nextBody = searchJson;
        HookedMangaBaka countingStd;
        countingStd.mockNam->nextBody = searchJson;
        HookedMangaBakaExperimental countingExp;
        countingExp.mockNam->nextBody = searchJson;
        ProviderMangaBaka::setSharedCacheTtlMsForTesting(25);

        QSignalSpy ttlSpy(&countingStd, &SearchProvider::pageCompleted);
        countingStd.requestPage(QStringLiteral("ttl-check"), QString(), 12);
        QTRY_COMPARE(ttlSpy.count(), 1);
        QCOMPARE(ProviderMangaBaka::sharedCacheNetworkRequestCount(), 1);
        QTest::qWait(50);

        QSignalSpy ttlExpiredSpy(&countingExp, &SearchProvider::pageCompleted);
        countingExp.requestPage(QStringLiteral("ttl-check"), QString(), 13);
        QTRY_COMPARE(ttlExpiredSpy.count(), 1);
        QCOMPARE(ProviderMangaBaka::sharedCacheNetworkRequestCount(), 2);

        // 7. Search cache size bound (32 entries): 35 unique queries evict oldest 3, keep newest
        ProviderMangaBaka::clearSharedCache();
        ProviderMangaBaka::setSharedCacheTtlMsForTesting(60000);
        for (int i = 0; i < 35; ++i) {
            QSignalSpy fillSpy(&countingStd, &SearchProvider::pageCompleted);
            countingStd.requestPage(QStringLiteral("bound-%1").arg(i), QString(), 100 + i);
            QTRY_COMPARE(fillSpy.count(), 1);
        }
        QCOMPARE(ProviderMangaBaka::sharedCacheNetworkRequestCount(), 35);

        QSignalSpy newestHitSpy(&countingExp, &SearchProvider::pageCompleted);
        countingExp.requestPage(QStringLiteral("bound-34"), QString(), 200);
        QTRY_COMPARE(newestHitSpy.count(), 1);
        QCOMPARE(ProviderMangaBaka::sharedCacheNetworkRequestCount(), 35); // cache hit!

        QSignalSpy oldestMissSpy(&countingExp, &SearchProvider::pageCompleted);
        countingExp.requestPage(QStringLiteral("bound-0"), QString(), 201);
        QTRY_COMPARE(oldestMissSpy.count(), 1);
        QCOMPARE(ProviderMangaBaka::sharedCacheNetworkRequestCount(), 36); // evicted!

        ProviderMangaBaka::clearSharedCache();
        QCOMPARE(ProviderMangaBaka::sharedCacheNetworkRequestCount(), 0);
    }
};

int main(int argc, char **argv)
{
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen") && !qEnvironmentVariableIsSet("QQUICK_BACKEND"))
        qputenv("QQUICK_BACKEND", "software");
    return runIsolatedGuiTest<TestMangaBakaExperimental>(argc, argv);
}

#include "test_mangabaka_experimental.moc"
