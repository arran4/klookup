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
};

int main(int argc, char **argv)
{
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == QLatin1String("offscreen") && !qEnvironmentVariableIsSet("QQUICK_BACKEND"))
        qputenv("QQUICK_BACKEND", "software");
    return runIsolatedGuiTest<TestQmlPresentations>(argc, argv);
}

#include "test_qml_presentations.moc"
