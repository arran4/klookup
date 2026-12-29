// SPDX-FileCopyrightText: 2026 KLookup contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PRESENTATIONPOLICY_H
#define PRESENTATIONPOLICY_H

#include "resultcontent.h"
#include "resultmetadata.h"
#include "searchprovider.h"
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <functional>
#include <optional>

enum class PresentationTier {
    ProductionDefault,
    Experimental,
};

enum class PresentationOverride {
    Default,
    CustomQml,
    Generic,
};

struct ProviderPresentationSpec {
    QString id;
    QString providerId;
    QString displayName;
    QString qmlResource;
    PresentationTier tier = PresentationTier::Experimental;
    QStringList resultTypes;
    bool usesDedicatedMangaBakaHost = false;
    std::function<QVariantMap(const SearchResult &,
                              const ResultMetadata &,
                              const ResultContent &,
                              const QString &providerName)> mapper;
    std::function<bool(const QString &providerId, const SearchResult &result)> matcher;
};

namespace PresentationPolicy
{
bool isQmlCompiledIn();
bool experimentalEnabled();
void setExperimentalEnabled(bool enabled);

PresentationOverride providerOverride(const QString &providerId);
void setProviderOverride(const QString &providerId, PresentationOverride mode);
QString overrideToConfigString(PresentationOverride mode);
PresentationOverride overrideFromConfigString(const QString &value);

// Precedence: build QML support -> session per-result override -> per-provider override -> tier default.
// ProductionDefault always defaults to true independently of experimentalEnabled().
bool effectiveUseQml(const QString &providerId,
                     PresentationTier tier,
                     std::optional<bool> sessionOverride = std::nullopt);
} // namespace PresentationPolicy

namespace PresentationRegistry
{
bool isValidPresentationId(const QString &id);
const QList<ProviderPresentationSpec> &specs();
const ProviderPresentationSpec *findById(const QString &id);
const ProviderPresentationSpec *findForResult(const QString &providerId, const SearchResult &result = {});
bool hasPresentationForProvider(const QString &providerId);
void registerSpec(ProviderPresentationSpec spec);
void clearRegisteredSpecsForTesting();
void ensureBuiltinsRegistered();
} // namespace PresentationRegistry

#endif // PRESENTATIONPOLICY_H
