#include "appicon.h"
#include <QResource>
#include <QImage>
#include <QPixmap>
#include <QPalette>
#include <QPainter>
#include <algorithm>

QIcon applicationIcon()
{
    // Explicitly reference the resource initializer: the core is a static library.
    static const bool registered = [] {
        Q_INIT_RESOURCE(klookup_icons);
        return true;
    }();
    Q_UNUSED(registered);
    QIcon fallback(QStringLiteral(":/icons/org.kde.klookup.png"));
    fallback.addFile(QStringLiteral(":/icons/org.kde.klookup.svg"));
    return QIcon::fromTheme(QStringLiteral("org.kde.klookup"), fallback);
}

QIcon trayIconForPalette(const QPalette &palette)
{
    // A tray host can use a different colour scheme from this application.
    // QSystemTrayIcon can transmit raster pixmaps which cannot be recoloured
    // with the panel's currentColor. Keep the palette-coloured foreground,
    // but provide a contrasting keyline so either panel scheme is legible.
    applicationIcon(); // register the statically linked Qt resources
    // The raster alpha mask is generated from the installed symbolic SVG.
    // Do not depend on Qt's optional SVG icon-engine plugin being available:
    // the full-colour launcher fallback cannot be recoloured into this shape.
    const QImage symbolic(QStringLiteral(":/icons/org.kde.klookup-symbolic.png"));
    if (symbolic.isNull())
        return QIcon(QStringLiteral(":/icons/org.kde.klookup.png"));
    const QColor ink = palette.color(QPalette::Active, QPalette::WindowText);
    const int luminance = qGray(ink.rgb());
    const QColor outline = luminance < 128 ? QColor(Qt::white) : QColor(Qt::black);

    QIcon trayIcon;
    for (const int size : {16, 22, 24, 32, 48, 64, 96}) {
        const int stroke = std::max(1, size / 24);
        const int contentSize = size - 2 * stroke;
        const QImage source = symbolic.scaled(contentSize, contentSize,
            Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

        // Leave room for the keyline even along the magnifier's handle.
        QImage mask(size, size, QImage::Format_ARGB32);
        mask.fill(Qt::transparent);
        {
            QPainter painter(&mask);
            painter.drawImage(stroke, stroke, source);
        }

        QImage background(size, size, QImage::Format_ARGB32);
        QImage foreground(size, size, QImage::Format_ARGB32);
        for (int y = 0; y < size; ++y) {
            auto *back = reinterpret_cast<QRgb *>(background.scanLine(y));
            auto *front = reinterpret_cast<QRgb *>(foreground.scanLine(y));
            for (int x = 0; x < size; ++x) {
                int expandedAlpha = 0;
                for (int sy = std::max(0, y - stroke); sy <= std::min(size - 1, y + stroke); ++sy) {
                    for (int sx = std::max(0, x - stroke); sx <= std::min(size - 1, x + stroke); ++sx) {
                        // A circular dilation avoids excessively square corners.
                        if ((sx - x) * (sx - x) + (sy - y) * (sy - y) <= stroke * stroke)
                            expandedAlpha = std::max(expandedAlpha, qAlpha(mask.pixel(sx, sy)));
                    }
                }
                back[x] = qRgba(outline.red(), outline.green(), outline.blue(), expandedAlpha);
                front[x] = qRgba(ink.red(), ink.green(), ink.blue(), qAlpha(mask.pixel(x, y)));
            }
        }
        {
            QPainter painter(&background);
            painter.drawImage(0, 0, foreground);
        }
        trayIcon.addPixmap(QPixmap::fromImage(background), QIcon::Normal, QIcon::Off);
    }

    return trayIcon;
}
