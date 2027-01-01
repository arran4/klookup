#include "../src/appicon.h"
#include <QImage>
#include <QPalette>
#include <QPainter>
#include <QSystemTrayIcon>
#include <QtTest>

class AppIconTest : public QObject
{
    Q_OBJECT
private slots:
    void embeddedFallbackRendersWithoutInstalledTheme()
    {
        QIcon::setThemeSearchPaths({});
        QIcon::setThemeName(QStringLiteral("nonexistent-klookup-test-theme"));
        const QIcon icon = applicationIcon();
        QVERIFY(!icon.isNull());
        QVERIFY(QFile::exists(QStringLiteral(":/icons/org.kde.klookup.svg")));
        QVERIFY(QFile::exists(QStringLiteral(":/icons/org.kde.klookup.png")));
        for (int size : {16, 22, 32, 64, 128, 256}) {
            const auto pixmap = icon.pixmap(QSize(size, size));
            QVERIFY(!pixmap.isNull());
            QCOMPARE(pixmap.size(), QSize(size, size));
            const auto image = pixmap.toImage();
            QVERIFY(image.pixelColor(size / 2, size / 2).alpha() > 0);
        }
        const auto highDpi = icon.pixmap(QSize(32, 32), 2.0);
        QVERIFY(!highDpi.isNull());
        QCOMPARE(highDpi.size(), QSize(64, 64));
        QCOMPARE(highDpi.devicePixelRatio(), 2.0);
    }
    void symbolicTraySurvivesIndependentPanelColours()
    {
        QPalette light;
        light.setColor(QPalette::WindowText, QColor(32, 48, 64));
        QPalette dark;
        dark.setColor(QPalette::WindowText, QColor(195, 215, 235));
        QVERIFY(QFile::exists(QStringLiteral(":/icons/org.kde.klookup-symbolic.svg")));
        const QImage embeddedMask(QStringLiteral(":/icons/org.kde.klookup-symbolic.png"));
        QVERIFY(!embeddedMask.isNull());
        QCOMPARE(embeddedMask.size(), QSize(256, 256));
        QVERIFY(embeddedMask.hasAlphaChannel());
        // The tray uses this mask, not the raster launcher's opaque tile.
        QVERIFY(embeddedMask.pixelColor(0, 0).alpha() == 0);

        // Inspect the actual icon supplied to a tray host, not just a theme
        // name or a non-null pixmap. The host can use the opposite palette.
        QSystemTrayIcon lightTray;
        QSystemTrayIcon darkTray;
        lightTray.setIcon(trayIconForPalette(light));
        darkTray.setIcon(trayIconForPalette(dark));
        for (const int size : {16, 22, 24, 32, 48, 64, 96}) {
            const QImage lightInk = lightTray.icon().pixmap(size, size).toImage();
            const QImage darkInk = darkTray.icon().pixmap(size, size).toImage();
            QVERIFY(!lightInk.isNull());
            QVERIFY(!darkInk.isNull());
            QCOMPARE(lightInk.size(), QSize(size, size));
            QCOMPARE(darkInk.size(), QSize(size, size));

            // Compare the two rendered icons pixel by pixel at the same size.
            // Qt's icon pipeline need not preserve exact palette RGB values.
            // The book strokes and keyline must independently reverse their
            // luminance when the application's palette changes.
            int strokes = 0;
            int keyline = 0;
            int transparent = 0;
            for (int y = 0; y < size; ++y) {
                for (int x = 0; x < size; ++x) {
                    const QColor lightPixel = lightInk.pixelColor(x, y);
                    const QColor darkPixel = darkInk.pixelColor(x, y);
                    if (lightPixel.alpha() == 0 && darkPixel.alpha() == 0)
                        ++transparent;
                    if (lightPixel.alpha() < 250 || darkPixel.alpha() < 250)
                        continue;
                    const int lightValue = qGray(lightPixel.rgb());
                    const int darkValue = qGray(darkPixel.rgb());
                    if (lightValue < 100 && darkValue > 155)
                        ++strokes;
                    if (lightValue > 155 && darkValue < 100)
                        ++keyline;
                }
            }
            const QString rasterContext = QStringLiteral("size %1: reversed stroke pixels %2, reversed keyline pixels %3, transparent pixels %4")
                .arg(size).arg(strokes).arg(keyline).arg(transparent);
            QVERIFY2(transparent > 0, qPrintable(rasterContext));
            QVERIFY2(strokes >= size / 2, qPrintable(rasterContext));
            QVERIFY2(keyline >= size / 2, qPrintable(rasterContext));

            for (const QImage &image : {lightInk, darkInk}) {
                for (const QColor &panel : {QColor(30, 32, 35), QColor(240, 241, 243)}) {
                    QImage composited(size, size, QImage::Format_RGB32);
                    composited.fill(panel);
                    {
                        QPainter painter(&composited);
                        painter.drawImage(0, 0, image);
                    }
                    int contrasting = 0;
                    for (int y = 0; y < size; ++y) {
                        for (int x = 0; x < size; ++x) {
                            if (qAbs(qGray(composited.pixel(x, y)) - qGray(panel.rgb())) > 120)
                                ++contrasting;
                        }
                    }
                    QVERIFY2(contrasting >= size / 2, qPrintable(rasterContext
                        + QStringLiteral(", panel %1, contrasting pixels %2").arg(panel.name()).arg(contrasting)));
                }
            }
        }

        for (const QIcon &icon : {lightTray.icon(), darkTray.icon()}) {
            const auto highDpi = icon.pixmap(QSize(32, 32), 2.0);
            QVERIFY(!highDpi.isNull());
            QCOMPARE(highDpi.size(), QSize(64, 64));
            QCOMPARE(highDpi.devicePixelRatio(), 2.0);
        }
    }

    void fixedSizeAssets()
    {
        for (int size : {16, 22, 24, 32, 48, 64, 128, 256}) {
            QImage image(QStringLiteral(ICON_SOURCE_DIR "/%1x%1/apps/org.kde.klookup.png").arg(size));
            QVERIFY(!image.isNull());
            QCOMPARE(image.size(), QSize(size, size));
            QVERIFY(image.hasAlphaChannel());
        }
    }
};
QTEST_MAIN(AppIconTest)
#include "test_appicon.moc"
