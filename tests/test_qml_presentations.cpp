// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "isolatedguitest.h"
#include "presentationpolicy.h"
#include "providerpackage.h"
#include "providerpresentationwidget.h"
#include "resultdetailwindow.h"
#include "searchtab.h"
#include "settingsdialog.h"
#include "structuredpresentationmodel.h"
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QListWidget>
#include <QPushButton>
#ifdef KLOOKUP_HAS_QML_MANGABAKA
#include <QQuickItem>
#include <QQuickWidget>
#endif
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QtTest>

namespace
{
class CountingProvider final : public SearchProvider
{
    Q_OBJECT
public:
    explicit CountingProvider(const QString &id, const QString &name, QObject *parent = nullptr)
        : SearchProvider(parent), m_id(id), m_name(name) {}
    QString name() const override { return m_name; }
    QString id() const override { return m_id; }
    void search(const QString &) override { ++searchCalls; }
    SearchProvider *clone(QObject *parent = nullptr) const override { return new CountingProvider(m_id, m_name, parent); }
    int searchCalls = 0;

private:
    QString m_id;
    QString m_name;
};

QPalette makePalette(bool dark)
{
    QPalette pal;
    if (dark) {
        pal.setColor(QPalette::Window, QColor(QStringLiteral("#232629")));
        pal.setColor(QPalette::Base, QColor(QStringLiteral("#1b1e20")));
        pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#2b2f33")));
        pal.setColor(QPalette::Text, QColor(QStringLiteral("#eff0f1")));
        pal.setColor(QPalette::Button, QColor(QStringLiteral("#31363b")));
        pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#eff0f1")));
        pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#3daee9")));
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::Mid, QColor(QStringLiteral("#555a60")));
    } else {
        pal.setColor(QPalette::Window, QColor(QStringLiteral("#eff0f1")));
        pal.setColor(QPalette::Base, QColor(QStringLiteral("#fcfcfc")));
        pal.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#e6e9ec")));
        pal.setColor(QPalette::Text, QColor(QStringLiteral("#232629")));
        pal.setColor(QPalette::Button, QColor(QStringLiteral("#e3e5e7")));
        pal.setColor(QPalette::ButtonText, QColor(QStringLiteral("#232629")));
        pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#3daee9")));
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
        pal.setColor(QPalette::Mid, QColor(QStringLiteral("#b4b8bc")));
    }
    return pal;
}

void writePackage(const QString &dirPath, const QByteArray &manifestJson)
{
    QDir().mkpath(dirPath);
    QFile manifest(dirPath + QStringLiteral("/provider.json"));
    QVERIFY(manifest.open(QIODevice::WriteOnly));
    manifest.write(manifestJson);
    manifest.close();

    QFile script(dirPath + QStringLiteral("/main.mjs"));
    QVERIFY(script.open(QIODevice::WriteOnly));
    script.write("export function search() { return []; }\n");
    script.close();
}
} // namespace

class TestQmlPresentations : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        PresentationRegistry::clearRegisteredSpecsForTesting();
        auto cfg = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
        cfg->deleteGroup(QStringLiteral("General"));
        cfg->deleteGroup(QStringLiteral("Presentation"));
        cfg->deleteGroup(QStringLiteral("DisplayPreferences"));
        cfg->sync();
    }

    void testPolicyPrecedenceAndMangaBakaIndependence()
    {
        QVERIFY(!PresentationPolicy::experimentalEnabled());

#ifdef KLOOKUP_HAS_QML_MANGABAKA
        // ProductionDefault (MangaBaka) is ON regardless of experimental toggle
        QVERIFY(PresentationPolicy::effectiveUseQml(QStringLiteral("mangabaka"), PresentationTier::ProductionDefault));
        // Experimental defaults OFF when global experimental toggle is false
        QVERIFY(!PresentationPolicy::effectiveUseQml(QStringLiteral("demo"), PresentationTier::Experimental));

        // Global experimental opt-in enables experimental views
        PresentationPolicy::setExperimentalEnabled(true);
        QVERIFY(PresentationPolicy::effectiveUseQml(QStringLiteral("demo"), PresentationTier::Experimental));

        // Per-provider Generic override disables even when global experimental is ON
        PresentationPolicy::setProviderOverride(QStringLiteral("demo"), PresentationOverride::Generic);
        QVERIFY(!PresentationPolicy::effectiveUseQml(QStringLiteral("demo"), PresentationTier::Experimental));

        // Per-provider CustomQml override enables even when global experimental is OFF
        PresentationPolicy::setExperimentalEnabled(false);
        PresentationPolicy::setProviderOverride(QStringLiteral("demo"), PresentationOverride::CustomQml);
        QVERIFY(PresentationPolicy::effectiveUseQml(QStringLiteral("demo"), PresentationTier::Experimental));

        // MangaBaka can still be overridden to Generic explicitly per-provider
        PresentationPolicy::setProviderOverride(QStringLiteral("mangabaka"), PresentationOverride::Generic);
        QVERIFY(!PresentationPolicy::effectiveUseQml(QStringLiteral("mangabaka"), PresentationTier::ProductionDefault));

        // Result-local session override has highest precedence
        QVERIFY(PresentationPolicy::effectiveUseQml(QStringLiteral("mangabaka"), PresentationTier::ProductionDefault, true));
        QVERIFY(!PresentationPolicy::effectiveUseQml(QStringLiteral("demo"), PresentationTier::Experimental, false));
#else
        PresentationPolicy::setExperimentalEnabled(true);
        PresentationPolicy::setProviderOverride(QStringLiteral("demo"), PresentationOverride::CustomQml);
        QVERIFY(!PresentationPolicy::effectiveUseQml(QStringLiteral("mangabaka"), PresentationTier::ProductionDefault));
        QVERIFY(!PresentationPolicy::effectiveUseQml(QStringLiteral("demo"), PresentationTier::Experimental, true));
#endif
    }

    void testPackageManifestPresentationValidation()
    {
        QVERIFY(PresentationRegistry::isValidPresentationId(QStringLiteral("anilist")));
        QVERIFY(PresentationRegistry::isValidPresentationId(QStringLiteral("my_view-2")));
        QVERIFY(!PresentationRegistry::isValidPresentationId(QStringLiteral("")));
        QVERIFY(!PresentationRegistry::isValidPresentationId(QStringLiteral("../evil.qml")));
        QVERIFY(!PresentationRegistry::isValidPresentationId(QStringLiteral("file:///tmp/x.qml")));
        QVERIFY(!PresentationRegistry::isValidPresentationId(QStringLiteral("https://example.org/v.qml")));
        QVERIFY(!PresentationRegistry::isValidPresentationId(QStringLiteral("view/sub")));

        QTemporaryDir temp;
        QVERIFY(temp.isValid());

        const QString validDir = temp.filePath(QStringLiteral("valid_pkg"));
        writePackage(validDir, QByteArrayLiteral(
            R"({"id":"valid_pkg","name":"Valid","version":"1.0","runtime":"javascript","entry":"main.mjs","presentation":"openlibrary"})"));
        const ProviderPackage validPkg = ProviderPackage::fromDirectory(validDir);
        QVERIFY2(validPkg.isValid(), qPrintable(validPkg.validationError()));
        QCOMPARE(validPkg.manifest().presentation, QStringLiteral("openlibrary"));

        const QString badDir = temp.filePath(QStringLiteral("bad_pkg"));
        writePackage(badDir, QByteArrayLiteral(
            R"({"id":"bad_pkg","name":"Bad","version":"1.0","runtime":"javascript","entry":"main.mjs","presentation":"../evil.qml"})"));
        const ProviderPackage badPkg = ProviderPackage::fromDirectory(badDir);
        QVERIFY(!badPkg.isValid());
        QVERIFY(badPkg.validationError().contains(QStringLiteral("presentation"), Qt::CaseInsensitive));
    }

    void testSettingsDialogPresentationControls()
    {
        CountingProvider mb(QStringLiteral("mangabaka"), QStringLiteral("MangaBaka"));
        CountingProvider wiki(QStringLiteral("wikipedia"), QStringLiteral("Wikipedia"));
        SettingsDialog dialog({&mb, &wiki});

        auto *expCheck = dialog.findChild<QCheckBox *>(QStringLiteral("enableExperimentalPresentations"));
        auto *modeCombo = dialog.findChild<QComboBox *>(QStringLiteral("providerPresentationMode"));
        auto *list = dialog.findChild<QListWidget *>(QStringLiteral("nativeProviders"));
        QVERIFY(expCheck && modeCombo && list);

#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY(expCheck->isEnabled());
        expCheck->setChecked(true);
        list->setCurrentRow(0); // mangabaka (registered)
        QVERIFY(modeCombo->isEnabled());
        modeCombo->setCurrentIndex(modeCombo->findData(QStringLiteral("generic")));
        list->setCurrentRow(1); // wikipedia (no custom presentation)
        QVERIFY(!modeCombo->isEnabled());
        dialog.button(QDialogButtonBox::Apply)->click();

        QVERIFY(PresentationPolicy::experimentalEnabled());
        QCOMPARE(PresentationPolicy::providerOverride(QStringLiteral("mangabaka")), PresentationOverride::Generic);
#else
        QVERIFY(!expCheck->isEnabled());
        list->setCurrentRow(0);
        QVERIFY(!modeCombo->isEnabled());
#endif
    }

    void testResultLocalToggleZeroNetworkRequests()
    {
        SearchTab tab(QStringLiteral("Query"));
        auto *provider = new CountingProvider(QStringLiteral("mangabaka"), QStringLiteral("MangaBaka"), &tab);
        tab.startProvider(provider);
        QCOMPARE(provider->searchCalls, 1);

        SearchResult res;
        res.id = QStringLiteral("42");
        res.title = QStringLiteral("Switch Test");
        res.description = QStringLiteral("Sample synopsis for view toggle.");
        res.type = QStringLiteral("Manga");
        tab.addResults(QStringLiteral("MangaBaka"), {res}, QStringLiteral("mangabaka"));

        auto *tree = tab.findChild<QTreeWidget *>(QStringLiteral("resultsTree"));
        auto *summaryStack = tab.findChild<QStackedWidget *>(QStringLiteral("detailSummaryStack"));
        auto *detailsView = tab.findChild<QTextBrowser *>(QStringLiteral("detailsView"));
        auto *switchBtn = tab.findChild<QPushButton *>(QStringLiteral("presentationSwitchButton"));
        QVERIFY(tree && summaryStack && detailsView && switchBtn);

        QTreeWidgetItem *item = nullptr;
        auto *group = tree->topLevelItem(0);
        for (int i = 0; group && i < group->childCount(); ++i) {
            if (group->child(i)->data(0, Qt::UserRole).canConvert<SearchResult>()) {
                item = group->child(i);
                break;
            }
        }
        QVERIFY(item != nullptr);
        tree->setCurrentItem(item);
        emit tree->itemClicked(item, 0);

#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY(!switchBtn->isHidden());
        QVERIFY(summaryStack->currentWidget() != detailsView);

        // Toggle to Generic view without triggering any search
        switchBtn->click();
        QCOMPARE(summaryStack->currentWidget(), detailsView);
        QVERIFY(detailsView->toPlainText().contains(QStringLiteral("Sample synopsis for view toggle.")));
        QCOMPARE(provider->searchCalls, 1);

        // Toggle back to Rich QML view without triggering any search
        switchBtn->click();
        QVERIFY(summaryStack->currentWidget() != detailsView);
        QCOMPARE(provider->searchCalls, 1);
#else
        QVERIFY(switchBtn->isHidden());
#endif
    }

    void testDetailScrollPageScrollsAndUpdatesPalette()
    {
        ProviderPresentationWidget host;
        host.resize(440, 220);

        SearchResult res;
        res.id = QStringLiteral("long-1");
        res.title = QStringLiteral("Long Structured Result");
        QString longBody;
        for (int i = 0; i < 40; ++i)
            longBody += QStringLiteral("Paragraph %1 with wrapping structured text for scroll verification. ").arg(i);
        res.description = longBody;

        host.setPalette(makePalette(false));
        // Use MangaBaka host to verify refactored DetailScrollPage component
        res.additionalData.insert(QStringLiteral("mangabaka_v2"), QVariantMap{
            {QStringLiteral("id"), 1},
            {QStringLiteral("title"), res.title},
            {QStringLiteral("description"), longBody},
        });
        host.setResult(QStringLiteral("mangabaka"), res, {}, {}, QStringLiteral("MangaBaka"), true);
        host.show();

#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        auto *quick = host.findChild<QQuickWidget *>(QStringLiteral("mangaBakaExperimentalQuickView"));
        QVERIFY(quick && quick->rootObject());
        auto *root = quick->rootObject();
        auto *viewport = root->property("contentItem").value<QQuickItem *>();
        QVERIFY(viewport);
        QTRY_VERIFY(root->property("contentHeight").toReal() > viewport->height());

        // Keyboard scrollDown via DetailScrollPage helper
        QVERIFY(QMetaObject::invokeMethod(root, "scrollBy", Q_ARG(QVariant, QVariant(120))));
        QTRY_VERIFY(viewport->property("contentY").toReal() > 0);

        // Dark palette propagates dynamically
        host.setPalette(makePalette(true));
        QCoreApplication::processEvents();
        QTest::qWait(30);
        const QImage darkShot = host.grab().toImage();
        QVERIFY(darkShot.pixelColor(2, 2).lightness() < 80);
#else
        QVERIFY(!host.isUsingQml());
#endif
    }

    void testBatch1AnimeMangaViews()
    {
        PresentationPolicy::setExperimentalEnabled(true);

        // 1. MangaDex rich metadata with localized synopses, grouped tags, creators, unsafe link & HTML injection
        {
            SearchResult res;
            res.id = QStringLiteral("md-1");
            res.title = QStringLiteral("Sample MangaDex Series");
            res.url = QStringLiteral("https://mangadex.org/title/md-1");
            res.type = QStringLiteral("manga");
            ResultMetadata md;
            md.sections.append(MetadataNode{QStringLiteral("Series"), {}, {
                {QStringLiteral("Status"), {{QStringLiteral("ongoing"), {}, MetadataValue::Kind::Text}}, {}},
                {QStringLiteral("Year"), {{QStringLiteral("2021"), {}, MetadataValue::Kind::Text}}, {}},
                {QStringLiteral("Content rating"), {{QStringLiteral("safe"), {}, MetadataValue::Kind::Text}}, {}},
            }});
            md.sections.append(MetadataNode{QStringLiteral("Localized synopses"), {}, {
                {QStringLiteral("en"), {{QStringLiteral("English <script>alert(1)</script> synopsis.")}, }, {}},
                {QStringLiteral("ja"), {{QStringLiteral("日本語あらすじ。")}, }, {}},
            }});
            md.sections.append(MetadataNode{QStringLiteral("Tags"), {}, {
                {QStringLiteral("genre"), {}, {{QStringLiteral("Fantasy"), {}, {}}}},
                {QStringLiteral("theme"), {}, {{QStringLiteral("Magic"), {}, {}}}},
            }});
            md.sections.append(MetadataNode{QStringLiteral("Creators and related records"), {}, {
                {QStringLiteral("author"), {{QStringLiteral("Alice Writer"), {}, MetadataValue::Kind::Text}}, {}},
            }});
            md.sections.append(MetadataNode{QStringLiteral("Sources and links"), {}, {
                {QStringLiteral("Cover image"), {{QStringLiteral("Cover"), QUrl(QStringLiteral("https://uploads.mangadex.org/covers/md-1/a.256.jpg")), MetadataValue::Kind::Image}}, {}},
                {QStringLiteral("Unsafe"), {{QStringLiteral("Bad"), QUrl(QStringLiteral("javascript:alert(1)")), MetadataValue::Kind::Link}}, {}},
            }});

            ProviderPresentationWidget host;
            host.resize(640, 480);
            host.setResult(QStringLiteral("mangadex"), res, md, {}, QStringLiteral("MangaDex"), true);
            host.show();
#ifdef KLOOKUP_HAS_QML_MANGABAKA
            QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
            QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("hidden"));
            QVERIFY(host.structuredModel()->externalLinks().size() == 1); // unsafe link stripped, cover excluded
            QVERIFY(host.structuredModel()->description().contains(QStringLiteral("<script>")));
            host.setPalette(makePalette(true));
            QCoreApplication::processEvents();
            QTest::qWait(25);
            QVERIFY(host.grab().toImage().pixelColor(2, 2).lightness() < 80);
#else
            QVERIFY(!host.isUsingQml());
#endif
        }

        // 2. MangaUpdates rich + sparse
        {
            SearchResult res;
            res.id = QStringLiteral("mu-1");
            res.title = QStringLiteral("MU Series");
            res.url = QStringLiteral("https://www.mangaupdates.com/series.html?id=mu-1");
            res.additionalData = QVariantMap{
                {QStringLiteral("year"), QStringLiteral("2019")},
                {QStringLiteral("rating"), 8.42},
                {QStringLiteral("rating_votes"), 1200},
                {QStringLiteral("rank"), 42},
                {QStringLiteral("latest_chapter"), 99},
                {QStringLiteral("format"), QStringLiteral("Manga")},
                {QStringLiteral("full_description"), QStringLiteral("Complete MU synopsis text.")},
                {QStringLiteral("genres"), QStringList{QStringLiteral("Action"), QStringLiteral("Sci-Fi")}},
                {QStringLiteral("categories"), QStringList{QStringLiteral("Mecha")}},
                {QStringLiteral("cover_url"), QStringLiteral("http://insecure.example/mu.jpg")}, // non-HTTPS blocked
            };
            ProviderPresentationWidget host;
            host.resize(640, 480);
            host.setResult(QStringLiteral("mangaupdates"), res, {}, {}, QStringLiteral("MangaUpdates"), true);
            host.show();
#ifdef KLOOKUP_HAS_QML_MANGABAKA
            QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
            QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("none")); // HTTP cover rejected
            QCOMPARE(host.structuredModel()->description(), QStringLiteral("Complete MU synopsis text."));
#endif
        }

        // 3. MyAnimeList + AniList (shared AnimeDetailView with warning banner)
        {
            SearchResult mal;
            mal.id = QStringLiteral("5114");
            mal.title = QStringLiteral("Fullmetal Alchemist: Brotherhood");
            mal.url = QStringLiteral("https://myanimelist.net/anime/5114");
            mal.additionalData = QVariantMap{
                {QStringLiteral("title_japanese"), QStringLiteral("鋼の錬金術師")},
                {QStringLiteral("format"), QStringLiteral("TV")},
                {QStringLiteral("episodes"), 64},
                {QStringLiteral("score"), 9.1},
                {QStringLiteral("scored_by"), 2000000},
                {QStringLiteral("rank"), 1},
                {QStringLiteral("studios"), QStringList{QStringLiteral("Bones")}},
                {QStringLiteral("genres"), QStringList{QStringLiteral("Action"), QStringLiteral("Adventure")}},
            };
            ProviderPresentationWidget host;
            host.resize(640, 480);
            host.setResult(QStringLiteral("myanimelist"), mal, {}, {}, QStringLiteral("MyAnimeList"), true);
            host.show();
#ifdef KLOOKUP_HAS_QML_MANGABAKA
            QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
            QVERIFY(host.structuredModel()->subtitle().contains(QStringLiteral("鋼の錬金術師")));
#endif

            SearchResult ani;
            ani.id = QStringLiteral("42");
            ani.title = QStringLiteral("AniList Sample");
            ani.url = QStringLiteral("https://anilist.co/anime/42");
            ani.additionalData = QVariantMap{
                {QStringLiteral("score"), 82},
                {QStringLiteral("episodes"), 12},
                {QStringLiteral("status"), QStringLiteral("FINISHED")},
                {QStringLiteral("api_warning"), QStringLiteral("Partial AniList response")},
                {QStringLiteral("cover_url"), QStringLiteral("https://s4.anilist.co/file/anilistcdn/media/anime/cover/small/42.jpg")},
            };
            host.setResult(QStringLiteral("anilist"), ani, {}, {}, QStringLiteral("AniList"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
            QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
            QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("hidden"));
            QCOMPARE(host.structuredModel()->viewData().value(QStringLiteral("warning")).toString(),
                     QStringLiteral("Partial AniList response"));
#endif
        }

        // 4. Result-local toggle for experimental provider in SearchTab (zero duplicate requests)
        SearchTab tab(QStringLiteral("AniList"));
        auto *provider = new CountingProvider(QStringLiteral("anilist"), QStringLiteral("AniList"), &tab);
        tab.startProvider(provider);
        SearchResult aniRes;
        aniRes.id = QStringLiteral("99");
        aniRes.title = QStringLiteral("Toggle Anime");
        aniRes.description = QStringLiteral("Fallback synopsis text.");
        aniRes.url = QStringLiteral("https://anilist.co/anime/99");
        tab.addResults(QStringLiteral("AniList"), {aniRes}, QStringLiteral("anilist"));
        auto *tree = tab.findChild<QTreeWidget *>(QStringLiteral("resultsTree"));
        auto *summaryStack = tab.findChild<QStackedWidget *>(QStringLiteral("detailSummaryStack"));
        auto *detailsView = tab.findChild<QTextBrowser *>(QStringLiteral("detailsView"));
        auto *switchBtn = tab.findChild<QPushButton *>(QStringLiteral("presentationSwitchButton"));
        QTreeWidgetItem *item = nullptr;
        for (int i = 0; i < tree->topLevelItem(0)->childCount(); ++i) {
            if (tree->topLevelItem(0)->child(i)->data(0, Qt::UserRole).canConvert<SearchResult>()) {
                item = tree->topLevelItem(0)->child(i);
                break;
            }
        }
        QVERIFY(item);
        tree->setCurrentItem(item);
        emit tree->itemClicked(item, 0);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY(!switchBtn->isHidden());
        QVERIFY(summaryStack->currentWidget() != detailsView);
        switchBtn->click();
        QCOMPARE(summaryStack->currentWidget(), detailsView);
        QVERIFY(detailsView->toPlainText().contains(QStringLiteral("Fallback synopsis text.")));
        QCOMPARE(provider->searchCalls, 1);
#endif
    }

    void testBatch2FilmTvBookViews()
    {
        PresentationPolicy::setExperimentalEnabled(true);
        ProviderPresentationWidget host;
        host.resize(640, 480);
        host.show();

        // TMDb
        SearchResult tmdb;
        tmdb.id = QStringLiteral("603");
        tmdb.title = QStringLiteral("The Matrix");
        tmdb.type = QStringLiteral("movie");
        tmdb.url = QStringLiteral("https://www.themoviedb.org/movie/603");
        tmdb.description = QStringLiteral("A hacker learns reality is a simulation.");
        tmdb.additionalData = QVariantMap{
            {QStringLiteral("original_title"), QStringLiteral("The Matrix")},
            {QStringLiteral("original_language"), QStringLiteral("en")},
            {QStringLiteral("release_date"), QStringLiteral("1999-03-31")},
            {QStringLiteral("vote_average"), 8.2},
            {QStringLiteral("vote_count"), 24000},
            {QStringLiteral("popularity"), 91.5},
            {QStringLiteral("genres"), QStringList{QStringLiteral("Action"), QStringLiteral("Sci-Fi")}},
            {QStringLiteral("cover_url"), QStringLiteral("https://image.tmdb.org/t/p/w342/matrix.jpg")},
        };
        host.setResult(QStringLiteral("themoviedb"), tmdb, {}, {}, QStringLiteral("TMDB"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("hidden"));
#endif

        // OMDb
        SearchResult omdb;
        omdb.id = QStringLiteral("tt0133093");
        omdb.title = QStringLiteral("The Matrix");
        omdb.type = QStringLiteral("movie");
        omdb.url = QStringLiteral("https://www.imdb.com/title/tt0133093");
        omdb.additionalData = QVariantMap{
            {QStringLiteral("year"), QStringLiteral("1999")},
            {QStringLiteral("imdb_id"), QStringLiteral("tt0133093")},
            {QStringLiteral("imdb_rating"), QStringLiteral("8.7")},
            {QStringLiteral("metascore"), QStringLiteral("73")},
            {QStringLiteral("director"), QStringLiteral("Lana Wachowski, Lilly Wachowski")},
        };
        host.setResult(QStringLiteral("omdb"), omdb, {}, {}, QStringLiteral("OMDb"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("none"));
#endif

        // TVMaze
        SearchResult tv;
        tv.id = QStringLiteral("82");
        tv.title = QStringLiteral("Game of Thrones");
        tv.type = QStringLiteral("tvshow");
        tv.url = QStringLiteral("https://www.tvmaze.com/shows/82");
        tv.additionalData = QVariantMap{
            {QStringLiteral("status"), QStringLiteral("Ended")},
            {QStringLiteral("language"), QStringLiteral("English")},
            {QStringLiteral("premiered"), QStringLiteral("2011-04-17")},
            {QStringLiteral("ended"), QStringLiteral("2019-05-19")},
            {QStringLiteral("runtime"), 60},
            {QStringLiteral("rating"), 8.9},
            {QStringLiteral("network"), QStringLiteral("HBO")},
            {QStringLiteral("schedule_days"), QStringList{QStringLiteral("Sunday")}},
            {QStringLiteral("schedule_time"), QStringLiteral("21:00")},
            {QStringLiteral("genres"), QStringList{QStringLiteral("Drama"), QStringLiteral("Fantasy")}},
            {QStringLiteral("official_site"), QStringLiteral("https://www.hbo.com")},
            {QStringLiteral("full_summary"), QStringLiteral("Nine noble families fight for control.")},
        };
        host.setResult(QStringLiteral("tvmaze"), tv, {}, {}, QStringLiteral("TVMaze"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        QCOMPARE(host.structuredModel()->externalLinks().size(), 2);
#endif

        // OpenLibrary
        SearchResult book;
        book.id = QStringLiteral("/works/OL45804W");
        book.title = QStringLiteral("Fantastic Mr. Fox");
        book.type = QStringLiteral("book");
        book.url = QStringLiteral("https://openlibrary.org/works/OL45804W");
        book.additionalData = QVariantMap{
            {QStringLiteral("authors"), QStringList{QStringLiteral("Roald Dahl")}},
            {QStringLiteral("first_publish_year"), 1970},
            {QStringLiteral("edition_count"), 120},
            {QStringLiteral("publishers"), QStringList{QStringLiteral("Allen & Unwin")}},
            {QStringLiteral("languages"), QStringList{QStringLiteral("eng")}},
            {QStringLiteral("isbns"), QStringList{QStringLiteral("9780142410349")}},
            {QStringLiteral("subjects"), QStringList{QStringLiteral("Foxes"), QStringLiteral("Children's fiction")}},
            {QStringLiteral("cover_url"), QStringLiteral("https://covers.openlibrary.org/b/id/12345-M.jpg")},
        };
        host.setResult(QStringLiteral("openlibrary"), book, {}, {}, QStringLiteral("OpenLibrary"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("hidden"));
        QVERIFY(host.structuredModel()->subtitle().contains(QStringLiteral("Roald Dahl")));
        host.setPalette(makePalette(true));
        QCoreApplication::processEvents();
        QTest::qWait(25);
        QVERIFY(host.grab().toImage().pixelColor(2, 2).lightness() < 80);
#endif
    }

    void testBatch3SoftwareMusicGameViewsAndTextOnlyAudit()
    {
        PresentationPolicy::setExperimentalEnabled(true);
        ProviderPresentationWidget host;
        host.resize(640, 480);
        host.show();

        // GitHub
        SearchResult gh;
        gh.id = QStringLiteral("42");
        gh.title = QStringLiteral("arran4/klookup");
        gh.type = QStringLiteral("repository");
        gh.url = QStringLiteral("https://github.com/arran4/klookup");
        gh.description = QStringLiteral("KDE Plasma quick lookup tool.");
        gh.additionalData = QVariantMap{
            {QStringLiteral("stars"), 128},
            {QStringLiteral("forks"), 14},
            {QStringLiteral("openIssues"), 9},
            {QStringLiteral("watchers"), 12},
            {QStringLiteral("language"), QStringLiteral("C++")},
            {QStringLiteral("license"), QStringLiteral("GPL-3.0-or-later")},
            {QStringLiteral("status"), QStringLiteral("Archived, Fork")},
            {QStringLiteral("updatedAt"), QStringLiteral("2026-12-01")},
            {QStringLiteral("homepage"), QStringLiteral("https://klookup.example.org")},
            {QStringLiteral("topics"), QStringList{QStringLiteral("kde"), QStringLiteral("qt6")}},
        };
        host.setResult(QStringLiteral("github"), gh, {}, {}, QStringLiteral("GitHub"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        QCOMPARE(host.structuredModel()->externalLinks().size(), 2);
#endif

        // Spotify
        SearchResult sp;
        sp.id = QStringLiteral("alb-1");
        sp.title = QStringLiteral("Discovery");
        sp.type = QStringLiteral("album");
        sp.url = QStringLiteral("https://open.spotify.com/album/alb-1");
        sp.additionalData = QVariantMap{
            {QStringLiteral("artwork_url"), QStringLiteral("https://i.scdn.co/image/sample")},
            {QStringLiteral("genres"), QStringLiteral("Electronic, French House")},
        };
        ResultMetadata spMeta;
        spMeta.sections.append(MetadataNode{QStringLiteral("Overview"), {}, {
            {QStringLiteral("Release date"), {{QStringLiteral("2001-03-12")}}, {}},
        }});
        spMeta.sections.append(MetadataNode{QStringLiteral("Tracks"), {}, {
            {QStringLiteral("1. One More Time"), {{QStringLiteral("5:20")}}, {}},
            {QStringLiteral("2. Aerodynamic"), {{QStringLiteral("3:27")}}, {}},
        }});
        host.setResult(QStringLiteral("spotify"), sp, spMeta, {}, QStringLiteral("Spotify"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("hidden"));
        QCOMPARE(host.structuredModel()->viewData().value(QStringLiteral("tracks")).toStringList().size(), 2);
#endif

        // CheapShark
        SearchResult cs;
        cs.id = QStringLiteral("deal123");
        cs.title = QStringLiteral("Hollow Knight");
        cs.type = QStringLiteral("game");
        cs.url = QStringLiteral("https://www.cheapshark.com/redirect?dealID=deal123");
        cs.additionalData = QVariantMap{
            {QStringLiteral("store"), QStringLiteral("Steam")},
            {QStringLiteral("sale_price_usd"), 7.49},
            {QStringLiteral("regular_price_usd"), 14.99},
            {QStringLiteral("savings_percent"), 50.0},
            {QStringLiteral("lowest_price_usd"), 5.99},
            {QStringLiteral("metacritic_score"), 87},
            {QStringLiteral("release_timestamp"), 1487894400},
            {QStringLiteral("cover_url"), QStringLiteral("https://cdn.example.org/hk.jpg")},
        };
        host.setResult(QStringLiteral("cheapshark"), cs, {}, {}, QStringLiteral("CheapShark"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("hidden"));
#endif

        // Lyrics.ovh
        SearchResult ly;
        ly.id = QStringLiteral("3135556");
        ly.title = QStringLiteral("Harder, Better, Faster, Stronger");
        ly.type = QStringLiteral("song");
        ly.url = QStringLiteral("https://www.deezer.com/track/3135556");
        ly.additionalData = QVariantMap{
            {QStringLiteral("artist"), QStringLiteral("Daft Punk")},
            {QStringLiteral("album"), QStringLiteral("Discovery")},
            {QStringLiteral("duration"), 224},
            {QStringLiteral("explicit_lyrics"), false},
            {QStringLiteral("cover_url"), QStringLiteral("https://e-cdns-images.dzcdn.net/images/cover/abc.jpg")},
        };
        host.setResult(QStringLiteral("lyrics_ovh"), ly, {}, {}, QStringLiteral("Lyrics.ovh"), true);
#ifdef KLOOKUP_HAS_QML_MANGABAKA
        QVERIFY2(host.isUsingQml(), qPrintable(host.qmlErrors().join(QLatin1Char('\n'))));
        QCOMPARE(host.structuredModel()->artworkState(), QStringLiteral("hidden"));
        QCOMPARE(host.structuredModel()->subtitle(), QStringLiteral("Daft Punk"));
        host.setPalette(makePalette(true));
        QCoreApplication::processEvents();
        QTest::qWait(25);
        QVERIFY(host.grab().toImage().pixelColor(2, 2).lightness() < 80);
#endif

        // Text / document providers must remain on the sanitized generic renderer
        for (const QString &genericId : {QStringLiteral("wikipedia"), QStringLiteral("duckduckgo"), QStringLiteral("localdocs")}) {
            QVERIFY2(!PresentationRegistry::hasPresentationForProvider(genericId), qPrintable(genericId));
            SearchResult textRes;
            textRes.id = QStringLiteral("t1");
            textRes.title = QStringLiteral("Text Result");
            textRes.description = QStringLiteral("Plain <b>text</b> result.");
            host.setResult(genericId, textRes, {}, {}, genericId, true);
            QVERIFY(!host.isUsingQml());
            QCOMPARE(host.activeKind(), ProviderPresentationWidget::ActiveKind::Generic);
        }
    }
};

int main(int argc, char **argv)
{
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen") && !qEnvironmentVariableIsSet("QQUICK_BACKEND"))
        qputenv("QQUICK_BACKEND", "software");
    return runIsolatedGuiTest<TestQmlPresentations>(argc, argv);
}

#include "test_qml_presentations.moc"
