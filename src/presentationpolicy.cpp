// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "presentationpolicy.h"
#include "mangabakaexperimentalmodel.h"
#include "providermappers.h"
#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <QRegularExpression>

namespace
{
QList<ProviderPresentationSpec> &registryStorage()
{
    static QList<ProviderPresentationSpec> list;
    return list;
}

bool &builtinsRegisteredFlag()
{
    static bool initialized = false;
    return initialized;
}
} // namespace

bool PresentationPolicy::isQmlCompiledIn()
{
#ifdef KLOOKUP_HAS_QML_MANGABAKA
    return true;
#else
    return false;
#endif
}

bool PresentationPolicy::experimentalEnabled()
{
    const KConfigGroup general(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
    return general.readEntry(QStringLiteral("EnableExperimentalPresentations"), false);
}

void PresentationPolicy::setExperimentalEnabled(bool enabled)
{
    KConfigGroup general(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("General"));
    general.writeEntry(QStringLiteral("EnableExperimentalPresentations"), enabled);
    general.sync();
}

QString PresentationPolicy::overrideToConfigString(PresentationOverride mode)
{
    switch (mode) {
    case PresentationOverride::CustomQml:
        return QStringLiteral("qml");
    case PresentationOverride::Generic:
        return QStringLiteral("generic");
    case PresentationOverride::Default:
        return QStringLiteral("default");
    }
    return QStringLiteral("default");
}

PresentationOverride PresentationPolicy::overrideFromConfigString(const QString &value)
{
    const QString lower = value.trimmed().toLower();
    if (lower == QLatin1String("qml"))
        return PresentationOverride::CustomQml;
    if (lower == QLatin1String("generic"))
        return PresentationOverride::Generic;
    return PresentationOverride::Default;
}

PresentationOverride PresentationPolicy::providerOverride(const QString &providerId)
{
    if (providerId.isEmpty())
        return PresentationOverride::Default;
    const KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Presentation"));
    return overrideFromConfigString(group.readEntry(providerId + QStringLiteral("_Mode"), QStringLiteral("default")));
}

void PresentationPolicy::setProviderOverride(const QString &providerId, PresentationOverride mode)
{
    if (providerId.isEmpty())
        return;
    KConfigGroup group(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Presentation"));
    const QString key = providerId + QStringLiteral("_Mode");
    if (mode == PresentationOverride::Default)
        group.deleteEntry(key);
    else
        group.writeEntry(key, overrideToConfigString(mode));
    group.sync();
}

bool PresentationPolicy::effectiveUseQml(const QString &providerId,
                                         PresentationTier tier,
                                         std::optional<bool> sessionOverride)
{
    if (!isQmlCompiledIn())
        return false;
    if (sessionOverride.has_value())
        return *sessionOverride;
    const PresentationOverride provMode = providerOverride(providerId);
    if (provMode == PresentationOverride::CustomQml)
        return true;
    if (provMode == PresentationOverride::Generic)
        return false;
    if (tier == PresentationTier::ProductionDefault)
        return true;
    return experimentalEnabled();
}

bool PresentationRegistry::isValidPresentationId(const QString &id)
{
    static const QRegularExpression pattern(QStringLiteral("^[a-z0-9_-]{1,64}$"));
    return pattern.match(id).hasMatch();
}

void PresentationRegistry::ensureBuiltinsRegistered()
{
    if (builtinsRegisteredFlag())
        return;
    builtinsRegisteredFlag() = true;

    ProviderPresentationSpec mangabaka;
    mangabaka.id = QStringLiteral("mangabaka");
    mangabaka.providerId = QStringLiteral("mangabaka");
    mangabaka.displayName = i18n("MangaBaka");
    mangabaka.qmlResource = QStringLiteral("qrc:/klookup/qml/MangaBakaExperimentalView.qml");
    mangabaka.tier = PresentationTier::ProductionDefault;
    mangabaka.usesDedicatedMangaBakaHost = true;
    mangabaka.matcher = [](const QString &providerId, const SearchResult &result) {
        return MangaBakaExperimentalModel::isExperimentalResult(providerId, result);
    };
    registryStorage().append(std::move(mangabaka));
    ProviderMappers::registerBuiltinExperimentalSpecs();
}

const QList<ProviderPresentationSpec> &PresentationRegistry::specs()
{
    ensureBuiltinsRegistered();
    return registryStorage();
}

const ProviderPresentationSpec *PresentationRegistry::findById(const QString &id)
{
    ensureBuiltinsRegistered();
    if (id.isEmpty())
        return nullptr;
    for (const auto &spec : registryStorage()) {
        if (spec.id == id)
            return &spec;
    }
    return nullptr;
}

const ProviderPresentationSpec *PresentationRegistry::findForResult(const QString &providerId, const SearchResult &result)
{
    ensureBuiltinsRegistered();
    // Exact providerId match first
    for (const auto &spec : registryStorage()) {
        if (!providerId.isEmpty() && spec.providerId == providerId) {
            if (!spec.matcher || spec.matcher(providerId, result))
                return &spec;
        }
    }
    // Payload-based matchers (e.g. ResultDetailWindow opened without providerId)
    for (const auto &spec : registryStorage()) {
        if (spec.matcher && spec.matcher(providerId, result))
            return &spec;
    }
    // Package-supplied presentation hint (validated host-compiled ID only)
    const QString hint = result.additionalData.value(QStringLiteral("_hostPresentationId")).toString();
    if (!hint.isEmpty() && isValidPresentationId(hint))
        return findById(hint);
    return nullptr;
}

bool PresentationRegistry::hasPresentationForProvider(const QString &providerId)
{
    ensureBuiltinsRegistered();
    if (providerId.isEmpty())
        return false;
    for (const auto &spec : registryStorage()) {
        if (spec.providerId == providerId)
            return true;
    }
    return false;
}

void PresentationRegistry::registerSpec(ProviderPresentationSpec spec)
{
    ensureBuiltinsRegistered();
    if (spec.id.isEmpty())
        return;
    for (auto &existing : registryStorage()) {
        if (existing.id == spec.id) {
            existing = std::move(spec);
            return;
        }
    }
    registryStorage().append(std::move(spec));
}

void PresentationRegistry::clearRegisteredSpecsForTesting()
{
    registryStorage().clear();
    builtinsRegisteredFlag() = false;
    ensureBuiltinsRegistered();
}
