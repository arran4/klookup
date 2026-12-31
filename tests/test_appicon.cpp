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
        light.setColor(QPalette::WindowText, QColor(12, 20, 26));
        QPalette dark;
        dark.setColor(QPalette::WindowText, QColor(245, 248, 250));
        QVERIFY(QFile::exists(QStringLiteral(":/icons/org.kde.klookup-symbolic.svg")));

        // Inspect the actual icon supplied to a tray host, not just a theme
        // name or a non-null pixmap. The host can use the opposite palette.
        QSystemTrayIcon tray;
        for (const auto &palette : {light, dark}) {
            tray.setIcon(trayIconForPalette(palette));
            for (const int size : {16, 22, 24, 32, 48, 64, 96}) {
                const QImage image = tray.icon().pixmap(size, size).toImage();
                QVERIFY(!image.isNull());
                QCOMPARE(image.size(), QSize(size, size));
                int transparent = 0;
                int darkPixels = 0;
                int lightPixels = 0;
                for (int y = 0; y < image.height(); ++y) {
                    for (int x = 0; x < image.width(); ++x) {
                        const QColor pixel = image.pixelColor(x, y);
                        if (pixel.alpha() == 0) ++transparent;
                        if (pixel.alpha() < 250) continue;
                        const int luminance = qGray(pixel.rgb());
                        if (luminance < 100) ++darkPixels;
                        if (luminance > 155) ++lightPixels;
                    }
                }
                QVERIFY(transparent > 0);
                // Both ink and keyline must survive small-size rasterisation.
                QVERIFY(darkPixels >= size / 2);
                QVERIFY(lightPixels >= size / 2);
                if (palette.color(QPalette::WindowText).lightness() < 128)
                    QVERIFY(darkPixels > lightPixels);
                else
                    QVERIFY(lightPixels > darkPixels);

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
                    QVERIFY(contrasting >= size / 2);
                }
            }
            const auto highDpi = tray.icon().pixmap(QSize(32, 32), 2.0);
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
