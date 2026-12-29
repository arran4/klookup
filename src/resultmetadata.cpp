#include "resultmetadata.h"
#include "sourceurl.h"
#include <KLocalizedString>
#include <QVariant>
#include <functional>

QUrl Metadata::safeWebUrl(const QString &text)
{
    return validatedSourceUrl(text);
}

bool Metadata::isSensitiveField(const QString &key)
{
    const QString lower = key.toLower();
    return lower.contains(QLatin1String("token")) || lower.contains(QLatin1String("secret")) ||
           lower.contains(QLatin1String("password")) || lower.contains(QLatin1String("authorization")) ||
           lower.contains(QLatin1String("api_key")) || lower.contains(QLatin1String("apikey")) ||
           lower.contains(QLatin1String("cookie"));
}

MetadataNode Metadata::text(const QString &label, const QStringList &values)
{
    MetadataNode node;
    node.label = label;
    for (const auto &value : values) {
        if (!value.isEmpty())
            node.values.append(MetadataValue{value, {}, MetadataValue::Kind::Text});
    }
    return node;
}

namespace
{
QString boundedText(const QString &text)
{
    return text.size() > 16384 ? text.left(16384) + QStringLiteral(" [metadata display limit]") : text;
}
MetadataNode convertVariant(const QString &label, const QVariant &value, int depth, int &remaining)
{
    MetadataNode node;
    node.label = label.left(1024);
    if (remaining-- <= 0 || depth >= 12)
        return Metadata::text(node.label, {QStringLiteral("Further nested data omitted at metadata limit")});
    if (value.metaType().id() == QMetaType::QVariantMap) {
        const auto map = value.toMap();
        int count = 0;
        for (auto it = map.cbegin(); it != map.cend() && count++ < 200 && remaining > 0; ++it)
            node.children.append(convertVariant(it.key(), it.value(), depth + 1, remaining));
        if (map.size() > 200 || remaining <= 0)
            node.children.append(Metadata::text(QStringLiteral("Display limit"), {QStringLiteral("Additional metadata omitted")}));
    } else if (value.metaType().id() == QMetaType::QVariantList || value.metaType().id() == QMetaType::QStringList) {
        const auto list = value.toList();
        for (int i = 0; i < list.size() && i < 200 && remaining > 0; ++i) {
            if (list[i].metaType().id() == QMetaType::QVariantMap || list[i].metaType().id() == QMetaType::QVariantList ||
                list[i].metaType().id() == QMetaType::QStringList)
                node.children.append(convertVariant(QString::number(i + 1), list[i], depth + 1, remaining));
            else if (!list[i].isNull()) {
                --remaining;
                node.values.append(MetadataValue{boundedText(list[i].toString()), {}, MetadataValue::Kind::Text});
            }
        }
        if (list.size() > 200 || remaining <= 0)
            node.children.append(Metadata::text(QStringLiteral("Display limit"), {QStringLiteral("Additional metadata omitted")}));
    } else if (!value.isNull())
        node.values.append(MetadataValue{boundedText(value.toString()), {}, MetadataValue::Kind::Text});
    return node;
}
} // namespace
MetadataNode Metadata::fromVariant(const QString &label, const QVariant &value, int depth)
{
    int remaining = 4000;
    return convertVariant(label, value, depth, remaining);
}

QString Metadata::renderMetadataHtml(const ResultMetadata &metadata)
{
    QString html;
    constexpr int maxChars = 256 * 1024;
    int remaining = 500;
    bool omitted = false;
    std::function<void(const MetadataNode &, int)> append = [&](const MetadataNode &node, int depth) {
        if (remaining <= 0 || depth > 12 || html.size() >= maxChars) {
            omitted = true;
            return;
        }
        if (node.values.isEmpty() && node.children.isEmpty())
            return;
        --remaining;
        html += QStringLiteral("<li><b>%1</b>").arg(node.label.left(1024).toHtmlEscaped());
        if (isSensitiveField(node.label)) {
            html += QStringLiteral(" [REDACTED]</li>");
            return;
        }
        int count = 0;
        for (const auto &value : node.values) {
            if (++count > 200 || html.size() >= maxChars) {
                omitted = true;
                break;
            }
            const auto url = safeWebUrl(value.url.toString(QUrl::FullyEncoded));
            const QString label = boundedText(value.text.isEmpty() ? url.toDisplayString() : value.text).toHtmlEscaped();
            if (value.kind != MetadataValue::Kind::Text && !url.isEmpty()) {
                html += QStringLiteral(" <a href=\"%1\">%2</a>").arg(QString::fromUtf8(url.toEncoded()).toHtmlEscaped(), label);
            } else {
                html += QStringLiteral(" %1").arg(label);
            }
        }
        if (!node.children.isEmpty()) {
            html += QStringLiteral("<ul>");
            for (const auto &child : node.children) {
                append(child, depth + 1);
                if (remaining <= 0 || html.size() >= maxChars)
                    break;
            }
            html += QStringLiteral("</ul>");
        }
        html += QStringLiteral("</li>");
    };
    if (!metadata.sections.isEmpty()) {
        html += QStringLiteral("<h3>%1</h3><ul>").arg(i18n("Details").toHtmlEscaped());
        for (const auto &section : metadata.sections) {
            append(section, 0);
            if (remaining <= 0 || html.size() >= maxChars)
                break;
        }
        if (omitted || remaining <= 0 || html.size() >= maxChars)
            html += QStringLiteral("<li>%1</li>").arg(i18n("Additional metadata omitted at display limit.").toHtmlEscaped());
        html += QStringLiteral("</ul>");
    }
    if (!metadata.attribution.isEmpty()) {
        // Attribution must remain visible even if the field budget was consumed.
        html += QStringLiteral("<h3>%1</h3><ul>").arg(i18n("Attribution").toHtmlEscaped());
        const auto values = metadata.attribution.mid(0, 20);
        for (const auto &value : values)
            html += QStringLiteral("<li>%1</li>").arg(value.left(2048).toHtmlEscaped());
        html += QStringLiteral("</ul>");
    }
    return html;
}
