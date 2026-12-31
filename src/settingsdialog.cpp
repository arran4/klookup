#include "providerdefaults.h"
#include "presentationpolicy.h"
#include "mangabakaexperimentalmodel.h"
#include "settingssplitter.h"
#include <QScrollArea>
#include <QGridLayout>
#include "providereligibility.h"
#include <QSignalBlocker>
#include <QPair>
#include <KLocalizedString>
#include "settingsdialog.h"
#include "languagepreferences.h"
#include "providerdiagnostics.h"
#include <QPlainTextEdit>
#include <QJsonDocument>
#include "autostartmanager.h"
#include "searchprovider.h"
#include "providerauthmanager.h"
#include <QLineEdit>
#include "clipboardpolicy.h"
#include <QComboBox>
#include <QFormLayout>
#include "provideroptions.h"
#include "providerapiv1.h"
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QCheckBox>
#include <QSpinBox>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QSettings>
#include <KSharedConfig>
#include <KConfigGroup>
#include <QTabWidget>
#include <QWidget>
#include <QLabel>

#ifndef Q_OS_WASM
#include <KWallet>
#endif

SettingsDialog::SettingsDialog(const QList<SearchProvider*> &providers, QWidget *parent, ProviderAuthManager *authentication, const QList<ProviderPackageStatus> &packages)
    : KPageDialog(parent), m_providers(providers), m_packages(packages), m_authentication(authentication)
    , m_autostartManager(std::make_unique<AutostartManager>())
{


    if (!m_authentication) {
        for (auto *provider : providers) {
            if (authenticationDescriptorV2(provider).mode == AuthenticationMode::OAuth2Pkce) { m_authentication = new ProviderAuthManager(this, this); break; }
        }
    }
    setWindowTitle(QStringLiteral("Configure KLookup"));
    setFaceType(KPageDialog::Tabbed);
    setStandardButtons(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel);

    // Providers Tab
    QWidget *providersWidget = new QWidget(this);
    QVBoxLayout *providersLayout = new QVBoxLayout(providersWidget);
    m_listWidget = new QListWidget(this);
    m_listWidget->setObjectName(QStringLiteral("nativeProviders"));
    for (SearchProvider *provider : m_providers) {
        if (qobject_cast<ProviderApiV1::ProviderV1ToLegacyAdapter *>(provider)) continue;
        QListWidgetItem *item = new QListWidgetItem(provider->name(), m_listWidget);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(provider->isEnabled() ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole + 1, provider->isEnabled());
        item->setToolTip(ProviderDefaults::reason(provider->id()));
        item->setData(Qt::UserRole, QVariant::fromValue(provider));
        item->setToolTip(provider->classification().description().toHtmlEscaped());
    }
    auto *providerDetails = new QWidget(providersWidget);
    auto *providerDetailsLayout = new QVBoxLayout(providerDetails);
    auto *providerScroll = new QScrollArea(providersWidget);
    providerScroll->setObjectName(QStringLiteral("providerDetailsScroll"));
    providerScroll->setWidgetResizable(true); providerScroll->setWidget(providerDetails);
    providersLayout->addWidget(new SettingsSplitter(QStringLiteral("SettingsProvidersSplitter"),
        i18n("Provider list and details separator"), m_listWidget, providerScroll, providersWidget));
    auto *options = new QStackedWidget(providersWidget);
    options->addWidget(new QWidget(options)); // no options for unrelated providers
    for (auto *provider : m_providers) {
        if (auto *capability = qobject_cast<SearchProviderOptions *>(provider)) {
            auto *widget = capability->createOptionsWidget(options);
            if (widget) { m_providerOptions.insert(provider, widget); options->addWidget(widget); }
        }
    }
    providerDetailsLayout->addWidget(options);
    auto *classification = new QLabel(providerDetails);
    classification->setObjectName(QStringLiteral("providerClassification"));
    classification->setTextFormat(Qt::PlainText);
    classification->setWordWrap(true);
    providerDetailsLayout->addWidget(classification);

    m_providerPresentationMode = new QComboBox(providerDetails);
    m_providerPresentationMode->setObjectName(QStringLiteral("providerPresentationMode"));
    m_providerPresentationMode->addItem(i18n("Default"), QStringLiteral("default"));
    m_providerPresentationMode->addItem(i18n("Custom QML"), QStringLiteral("qml"));
    m_providerPresentationMode->addItem(i18n("Generic"), QStringLiteral("generic"));
    auto *presentationForm = new QFormLayout;
    presentationForm->addRow(i18n("Presentation:"), m_providerPresentationMode);
    // MangaBaka is currently the only built-in presentation with this ordered
    // weight scale; do not imply the same semantics for unrelated providers.
    m_mangaBakaTagWeightDefault = new QComboBox(providerDetails);
    m_mangaBakaTagWeightDefault->setObjectName(QStringLiteral("mangaBakaDefaultTagWeight"));
    const QString inheritedWeight = MangaBakaExperimentalModel::loadEffectivePreferences(QString()).minimumTagWeight;
    const QList<QPair<QString, QString>> weightChoices{
        {QStringLiteral("core"), i18n("Core")},
        {QStringLiteral("defining"), i18n("Defining+")},
        {QStringLiteral("recurrent"), i18n("Recurrent+")},
        {QStringLiteral("incidental"), i18n("Incidental+")},
        {QStringLiteral("unweighted"), i18n("Unweighted+")},
        {QStringLiteral("all"), i18n("All")},
    };
    QString inheritedLabel;
    for (const auto &choice : weightChoices)
        if (choice.first == inheritedWeight)
            inheritedLabel = choice.second;
    m_mangaBakaTagWeightDefault->addItem(i18n("Inherit display default (%1)", inheritedLabel), QString());
    for (const auto &choice : weightChoices)
        m_mangaBakaTagWeightDefault->addItem(choice.second, choice.first);
    m_mangaBakaTagWeightInitial = MangaBakaExperimentalModel::defaultTagWeightOverride();
    const int weightIndex = m_mangaBakaTagWeightDefault->findData(m_mangaBakaTagWeightInitial);
    m_mangaBakaTagWeightDefault->setCurrentIndex(weightIndex >= 0 ? weightIndex : 0);
    m_mangaBakaTagWeightDefault->setToolTip(i18n("The starting tag detail level for MangaBaka results. Changes made in an individual result remain temporary unless saved as a default. Other providers are unaffected."));
    auto *weightLabel = new QLabel(i18n("Default tag weight:"), providerDetails);
    weightLabel->setBuddy(m_mangaBakaTagWeightDefault);
    presentationForm->addRow(weightLabel, m_mangaBakaTagWeightDefault);
    weightLabel->hide();
    m_mangaBakaTagWeightDefault->hide();
    providerDetailsLayout->addLayout(presentationForm);

    auto loadPresentationCombo = [this](QComboBox *combo, const QString &providerId) {
        if (!combo)
            return;
        const bool supported = !providerId.isEmpty() && PresentationRegistry::hasPresentationForProvider(providerId);
        combo->setEnabled(supported && PresentationPolicy::isQmlCompiledIn());
        const QSignalBlocker blocker(combo);
        const QString mode = m_presentationDrafts.contains(providerId)
                                 ? m_presentationDrafts.value(providerId)
                                 : PresentationPolicy::overrideToConfigString(PresentationPolicy::providerOverride(providerId));
        const int idx = combo->findData(mode);
        combo->setCurrentIndex(idx >= 0 ? idx : 0);
    };
    connect(m_providerPresentationMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        auto *item = m_listWidget->currentItem();
        auto *provider = item ? item->data(Qt::UserRole).value<SearchProvider *>() : nullptr;
        if (!provider || idx < 0)
            return;
        m_presentationDrafts.insert(provider->id(), m_providerPresentationMode->itemData(idx).toString());
    });
    connect(m_listWidget, &QListWidget::currentRowChanged, this, [this, classification, loadPresentationCombo, weightLabel](int row) {
        const auto *item = m_listWidget->item(row);
        auto *provider = item ? item->data(Qt::UserRole).value<SearchProvider *>() : nullptr;
        classification->setText(provider ? provider->classification().description() : QString());
        loadPresentationCombo(m_providerPresentationMode, provider ? provider->id() : QString());
        const bool mangaBaka = provider && provider->id() == QLatin1String("mangabaka");
        weightLabel->setVisible(mangaBaka);
        m_mangaBakaTagWeightDefault->setVisible(mangaBaka);
    });
    connect(m_listWidget, &QListWidget::currentRowChanged, options, [this, options](int row) {
        auto *item = m_listWidget->item(row);
        auto *provider = item ? item->data(Qt::UserRole).value<SearchProvider *>() : nullptr;
        options->setCurrentWidget(m_providerOptions.value(provider, options->widget(0)));
    });

    m_authMode = new QLabel(this);
    m_authMode->setObjectName(QStringLiteral("providerAuthMode"));
    m_authMode->setTextFormat(Qt::PlainText);
    m_authStatus = new QLabel(this);
    m_authStatus->setObjectName(QStringLiteral("providerAuthStatus"));
    m_authStatus->setTextFormat(Qt::PlainText);
    m_authStatus->setWordWrap(true);
    m_oauthDetails = new QLabel(this);
    m_oauthDetails->setTextFormat(Qt::PlainText);
    m_oauthDetails->setWordWrap(true);
    m_clientId = new QLineEdit(this);
    m_clientId->setObjectName(QStringLiteral("oauthClientId"));
    m_clientId->setPlaceholderText(QStringLiteral("Public developer application client ID"));
    m_rememberAuth = new QCheckBox(QStringLiteral("Save credentials securely in KWallet"), this);
    m_rememberAuth->setObjectName(QStringLiteral("rememberAuthentication"));
    m_rememberAuth->setChecked(true);
    auto *authForm = new QFormLayout;
    authForm->addRow(QStringLiteral("Authentication:"), m_authMode);
    m_clientIdLabel = new QLabel(QStringLiteral("OAuth client ID:"), this);
    m_clientIdLabel->setBuddy(m_clientId);
    authForm->addRow(m_clientIdLabel, m_clientId);
    providerDetailsLayout->addLayout(authForm);
    providerDetailsLayout->addWidget(m_oauthDetails);
    providerDetailsLayout->addWidget(m_authStatus);
    providerDetailsLayout->addWidget(m_rememberAuth);
    m_loginButton = new QPushButton(QStringLiteral("Authenticate Selected Provider…"), this);
    m_loginButton->setObjectName(QStringLiteral("connectProvider"));
    m_loginButton->setIcon(QIcon::fromTheme(QStringLiteral("dialog-password")));
    m_restoreAuth = new QPushButton(QStringLiteral("Restore saved credentials…"), this);
    m_restoreAuth->setObjectName(QStringLiteral("restoreProviderAuthentication"));
    m_disconnectAuth = new QPushButton(QStringLiteral("Disconnect / forget saved credentials…"), this);
    m_disconnectAuth->setObjectName(QStringLiteral("disconnectProvider"));
    m_cancelAuth = new QPushButton(QStringLiteral("Cancel authorization"), this);
    m_cancelAuth->setObjectName(QStringLiteral("cancelProviderAuthorization"));
    auto *authButtons = new QGridLayout;
    int authButtonIndex = 0;
    for (auto *button : {m_loginButton, m_restoreAuth, m_disconnectAuth, m_cancelAuth}) authButtons->addWidget(button, authButtonIndex / 2, authButtonIndex % 2), ++authButtonIndex;
    providerDetailsLayout->addLayout(authButtons);
    connect(m_listWidget, &QListWidget::currentRowChanged, this, &SettingsDialog::updateAuthenticationUi);
    connect(m_clientId, &QLineEdit::textEdited, this, [this](const QString &text) { if (!m_authProviderId.isEmpty()) m_clientDrafts[m_authProviderId] = text; });
    for (auto *provider : providers) {
        KConfigGroup auth(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Authentication-") + provider->id());
        const auto descriptor = authenticationDescriptorV2(provider);
        if (descriptor.usable() && descriptor.mode == AuthenticationMode::OAuth2Pkce && descriptor.publicClientId.isEmpty())
            m_clientDrafts.insert(provider->id(), auth.readEntry(QStringLiteral("ClientId"), QString()));
        if (m_authentication) {
            if (auto *session = m_authentication->sessionFor(provider)) connect(session, &ProviderAuthSession::changed, this, &SettingsDialog::updateAuthenticationUi);
        }
    }
    connect(m_restoreAuth, &QPushButton::clicked, this, [this] {
        auto *item = m_listWidget->currentItem();
        auto *provider = item ? item->data(Qt::UserRole).value<SearchProvider *>() : nullptr;
        const auto descriptor = authenticationDescriptorV2(provider);
        const QString clientId = descriptor.publicClientId.isEmpty() ? m_clientId->text() : descriptor.publicClientId;
        if (m_authentication && provider) if (auto *session = m_authentication->sessionFor(provider)) session->restore(clientId);
    });
    connect(m_disconnectAuth, &QPushButton::clicked, this, [this] {
        auto *item = m_listWidget->currentItem();
        auto *provider = item ? item->data(Qt::UserRole).value<SearchProvider *>() : nullptr;
        if (m_authentication && provider) if (auto *session = m_authentication->sessionFor(provider)) session->disconnectProvider();
    });
    connect(m_cancelAuth, &QPushButton::clicked, this, [this] {
        auto *item = m_listWidget->currentItem();
        auto *provider = item ? item->data(Qt::UserRole).value<SearchProvider *>() : nullptr;
        if (m_authentication && provider) if (auto *session = m_authentication->sessionFor(provider)) session->cancel();
    });
    updateAuthenticationUi();
    m_providersPage = addPage(providersWidget, QStringLiteral("Providers"));

    // Package metadata remains available even when no provider can be created.
    auto *packagePage = new QWidget(this);
    auto *packageLayout = new QVBoxLayout(packagePage);
    m_packageList = new QListWidget(packagePage);
    m_packageList->setObjectName(QStringLiteral("scriptedPackages"));
    for (const auto &record : m_packages) {
        auto *item = new QListWidgetItem(record.package.name() + QStringLiteral(" — ") + record.status, m_packageList);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(record.package.isEnabled() ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole + 1, record.package.isEnabled());
        item->setToolTip(ProviderDefaults::reason(record.package.id()));
    }
    auto *packageDetails = new QWidget(packagePage);
    auto *packageDetailsLayout = new QVBoxLayout(packageDetails);
    auto *packageScroll = new QScrollArea(packagePage);
    packageScroll->setObjectName(QStringLiteral("packageDetailsScroll"));
    packageScroll->setWidgetResizable(true); packageScroll->setWidget(packageDetails);
    packageLayout->addWidget(new SettingsSplitter(QStringLiteral("SettingsPackagesSplitter"),
        i18n("Script package list and details separator"), m_packageList, packageScroll, packagePage));
    auto *identity = new QLabel(packagePage);
    identity->setObjectName(QStringLiteral("packageIdentity"));
    identity->setTextFormat(Qt::PlainText);
    identity->setWordWrap(true);
    identity->setTextInteractionFlags(Qt::TextSelectableByMouse);
    packageDetailsLayout->addWidget(identity);

    m_packagePresentationMode = new QComboBox(packageDetails);
    m_packagePresentationMode->setObjectName(QStringLiteral("packagePresentationMode"));
    m_packagePresentationMode->addItem(i18n("Default"), QStringLiteral("default"));
    m_packagePresentationMode->addItem(i18n("Custom QML"), QStringLiteral("qml"));
    m_packagePresentationMode->addItem(i18n("Generic"), QStringLiteral("generic"));
    auto *pkgPresentationForm = new QFormLayout;
    pkgPresentationForm->addRow(i18n("Presentation:"), m_packagePresentationMode);
    packageDetailsLayout->addLayout(pkgPresentationForm);
    connect(m_packagePresentationMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        const int row = m_packageList->currentRow();
        if (row < 0 || row >= m_packages.size() || idx < 0)
            return;
        m_presentationDrafts.insert(m_packages[row].package.id(), m_packagePresentationMode->itemData(idx).toString());
    });
    auto *approve = new QPushButton(QStringLiteral("Review and approve…"), packagePage);
    approve->setObjectName(QStringLiteral("approvePackage"));
    auto *revoke = new QPushButton(QStringLiteral("Revoke approval"), packagePage);
    revoke->setObjectName(QStringLiteral("revokePackage"));
    auto *retry = new QPushButton(QStringLiteral("Apply and retry discovery"), packagePage);
    retry->setObjectName(QStringLiteral("retryPackages"));
    auto *packageButtons = new QGridLayout;
    int packageButtonIndex = 0;
    for (auto *b : {approve, revoke, retry}) packageButtons->addWidget(b, packageButtonIndex / 2, packageButtonIndex % 2), ++packageButtonIndex;
    packageDetailsLayout->addLayout(packageButtons);

    auto *dirGroupLabel = new QLabel(QStringLiteral("Configured user provider directories (manual rescan only):"), packagePage);
    packageDetailsLayout->addWidget(dirGroupLabel);
    m_providerDirectoriesList = new QListWidget(packagePage);
    m_providerDirectoriesList->setObjectName(QStringLiteral("providerDirectoriesList"));
    packageDetailsLayout->addWidget(m_providerDirectoriesList);
    {
        KSharedConfig::Ptr cfg = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
        m_providerDirectories = ProviderPackageDiscovery::readConfiguredDirectories(
            KConfigGroup(cfg, QStringLiteral("ProviderDirectories")));
        for (const auto &dirEntry : m_providerDirectories) {
            const QString labelText = dirEntry.label.isEmpty() ? QStringLiteral("User directory") : dirEntry.label;
            auto *dirItem = new QListWidgetItem(QStringLiteral("[%1] %2").arg(labelText, dirEntry.path), m_providerDirectoriesList);
            dirItem->setFlags(dirItem->flags() | Qt::ItemIsUserCheckable);
            dirItem->setCheckState(dirEntry.enabled ? Qt::Checked : Qt::Unchecked);
            dirItem->setData(Qt::UserRole, dirEntry.path);
            dirItem->setData(Qt::UserRole + 1, dirEntry.label);
        }
    }
    auto *addDirBtn = new QPushButton(QStringLiteral("Add directory…"), packagePage);
    addDirBtn->setObjectName(QStringLiteral("addProviderDirectoryButton"));
    auto *labelDirBtn = new QPushButton(QStringLiteral("Set provenance label…"), packagePage);
    labelDirBtn->setObjectName(QStringLiteral("editProviderDirectoryLabelButton"));
    auto *removeDirBtn = new QPushButton(QStringLiteral("Remove directory"), packagePage);
    removeDirBtn->setObjectName(QStringLiteral("removeProviderDirectoryButton"));
    auto *dirButtons = new QHBoxLayout;
    dirButtons->addWidget(addDirBtn);
    dirButtons->addWidget(labelDirBtn);
    dirButtons->addWidget(removeDirBtn);
    packageDetailsLayout->addLayout(dirButtons);

    connect(m_providerDirectoriesList, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        const int row = m_providerDirectoriesList->row(item);
        if (row >= 0 && row < m_providerDirectories.size()) {
            m_providerDirectories[row].enabled = (item->checkState() == Qt::Checked);
            m_directoriesChanged = true;
        }
    });
    connect(addDirBtn, &QPushButton::clicked, this, [this] {
        const QString dirPath = QFileDialog::getExistingDirectory(this, QStringLiteral("Select provider directory"));
        if (dirPath.isEmpty())
            return;
        bool ok = false;
        const QString label = QInputDialog::getText(this, QStringLiteral("Provenance label"),
                                                    QStringLiteral("Optional provenance label (e.g. User / Dotfiles / Nix):"),
                                                    QLineEdit::Normal, QStringLiteral("User"), &ok);
        ConfiguredProviderDirectory entry{dirPath, ok ? label.trimmed() : QString(), true};
        m_providerDirectories.append(entry);
        const QString displayLabel = entry.label.isEmpty() ? QStringLiteral("User directory") : entry.label;
        auto *item = new QListWidgetItem(QStringLiteral("[%1] %2").arg(displayLabel, entry.path), m_providerDirectoriesList);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setData(Qt::UserRole, entry.path);
        item->setData(Qt::UserRole + 1, entry.label);
        m_directoriesChanged = true;
    });
    connect(labelDirBtn, &QPushButton::clicked, this, [this] {
        const int row = m_providerDirectoriesList->currentRow();
        if (row < 0 || row >= m_providerDirectories.size())
            return;
        bool ok = false;
        const QString next = QInputDialog::getText(this, QStringLiteral("Provenance label"),
                                                   QStringLiteral("Provenance label:"),
                                                   QLineEdit::Normal, m_providerDirectories[row].label, &ok);
        if (!ok)
            return;
        m_providerDirectories[row].label = next.trimmed();
        const QString displayLabel = m_providerDirectories[row].label.isEmpty() ? QStringLiteral("User directory") : m_providerDirectories[row].label;
        auto *item = m_providerDirectoriesList->item(row);
        const QSignalBlocker blocker(m_providerDirectoriesList);
        item->setText(QStringLiteral("[%1] %2").arg(displayLabel, m_providerDirectories[row].path));
        item->setData(Qt::UserRole + 1, m_providerDirectories[row].label);
        m_directoriesChanged = true;
    });
    connect(removeDirBtn, &QPushButton::clicked, this, [this] {
        const int row = m_providerDirectoriesList->currentRow();
        if (row < 0 || row >= m_providerDirectories.size())
            return;
        m_providerDirectories.removeAt(row);
        delete m_providerDirectoriesList->takeItem(row);
        m_directoriesChanged = true;
    });

    auto updatePackage = [this, identity, approve, revoke, loadPresentationCombo](int row) {
        const bool selected = row >= 0 && row < m_packages.size();
        approve->setEnabled(selected && m_packages[row].package.isValid());
        revoke->setEnabled(selected);
        if (!selected) { identity->clear(); loadPresentationCombo(m_packagePresentationMode, {}); return; }
        loadPresentationCombo(m_packagePresentationMode, m_packages[row].package.id());
        const auto &record = m_packages[row];
        const auto &pkg = record.package;
        QString symlinkLine;
        if (pkg.isSymlinkBacked() && pkg.displayPath() != pkg.canonicalPath())
            symlinkLine = QStringLiteral("\nResolved target: %1").arg(pkg.canonicalPath());
        QString shadowLine;
        if (!pkg.shadowedBy().isEmpty())
            shadowLine = QStringLiteral("\nShadowed by: %1").arg(pkg.shadowedBy());
        identity->setText(pkg.manifest().classification.description() + QLatin1Char('\n') + ProviderDefaults::reason(pkg.id()) + QLatin1Char('\n') + (pkg.manifest().authentication.mode == AuthenticationMode::None ? QStringLiteral("No authentication required") : QStringLiteral("Declared authentication: %1 — script credential execution is unavailable (issue #85)").arg(pkg.manifest().authentication.methods().join(QStringLiteral(", ")))) + QLatin1Char('\n') + QStringLiteral("%1 (%2)\nVersion: %3\nSource: %4 (%5)%6%7\nOrigins: %8\nSecret capabilities: %9\nStatus: %10\nApproval fingerprint: %11")
            .arg(pkg.name(), pkg.id(), pkg.manifest().version, pkg.displayPath(), pkg.provenanceLabel(),
                 symlinkLine, shadowLine,
                 pkg.manifest().permissions.origins.join(QStringLiteral(", ")),
                 pkg.manifest().permissions.secrets.join(QStringLiteral(", ")), record.status,
                 QString::fromLatin1(pkg.approvalFingerprint())));
    };
    connect(m_packageList, &QListWidget::currentRowChanged, this, updatePackage);
    connect(m_packageList, &QListWidget::itemChanged, this, [this] { m_packagesChanged = true; });
    connect(approve, &QPushButton::clicked, this, [this, identity] {
        const int row = m_packageList->currentRow();
        if (row < 0) return;
        if (QMessageBox::question(this, QStringLiteral("Approve trusted in-process code"),
            identity->text() + QStringLiteral("\n\nThis code runs inside KLookup. Approve these exact contents and permissions?"),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
        m_approvalDrafts[m_packages[row].package.id()] = true;
        m_packagesChanged = true;
        m_packageList->item(row)->setText(m_packages[row].package.name() + QStringLiteral(" — Approval pending Apply"));
    });
    connect(revoke, &QPushButton::clicked, this, [this] {
        const int row = m_packageList->currentRow();
        if (row < 0) return;
        m_approvalDrafts[m_packages[row].package.id()] = false;
        m_packagesChanged = true;
        m_packageList->item(row)->setText(m_packages[row].package.name() + QStringLiteral(" — Revocation pending Apply"));
    });
    connect(retry, &QPushButton::clicked, this, [this] { m_packagesChanged = true; m_retryPackages = true; saveSettings(); });
    updatePackage(-1);
    m_packagesPage = addPage(packagePage, QStringLiteral("Script packages"));

    auto *health = new QWidget(this);
    auto *healthLayout = new QVBoxLayout(health);
    auto *healthList = new QListWidget(health);
    healthList->setObjectName(QStringLiteral("diagnosticProviders"));
    const auto diagnosticSources = ProviderDiagnostics::forSettings(m_providers, m_packages);
    for (const auto &source : diagnosticSources) healthList->addItem(source.id + QStringLiteral(" (") + source.type + QStringLiteral(")"));
    auto *healthDetails = new QWidget(health);
    auto *healthDetailsLayout = new QVBoxLayout(healthDetails);
    auto *healthScroll = new QScrollArea(health);
    healthScroll->setObjectName(QStringLiteral("healthDetailsScroll"));
    healthScroll->setWidgetResizable(true); healthScroll->setWidget(healthDetails);
    healthLayout->addWidget(new SettingsSplitter(QStringLiteral("SettingsHealthSplitter"),
        i18n("Provider health list and details separator"), healthList, healthScroll, health));
    auto *mode = new QComboBox(health);
    mode->addItems({QStringLiteral("Passive preflight"), QStringLiteral("Offline fixtures (execute approved code)"), QStringLiteral("Live probes (allow network, no credentials)")});
    mode->setObjectName(QStringLiteral("diagnosticMode"));
    healthDetailsLayout->addWidget(mode);
    auto *output = new QPlainTextEdit(health); output->setReadOnly(true);
    output->setObjectName(QStringLiteral("diagnosticOutput")); healthDetailsLayout->addWidget(output);
    auto *buttons = new QGridLayout;
    auto *one = new QPushButton(QStringLiteral("Check selected / Retry"), health);
    auto *all = new QPushButton(QStringLiteral("Check all providers"), health);
    auto *stop = new QPushButton(QStringLiteral("Cancel checks"), health);
    one->setObjectName(QStringLiteral("checkProvider")); all->setObjectName(QStringLiteral("checkAllProviders"));
    buttons->addWidget(one, 0, 0); buttons->addWidget(all, 0, 1); buttons->addWidget(stop, 1, 0); healthDetailsLayout->addLayout(buttons);
    auto *diagnostics = new ProviderDiagnostics(health);
    connect(one, &QPushButton::clicked, this, [=] {
        const int row = healthList->currentRow();
        if (row >= 0 && row < diagnosticSources.size()) { output->clear(); diagnostics->run({diagnosticSources[row]}, static_cast<ProviderDiagnostics::Mode>(mode->currentIndex())); }
    });
    connect(all, &QPushButton::clicked, this, [=] { output->clear(); diagnostics->run(diagnosticSources, static_cast<ProviderDiagnostics::Mode>(mode->currentIndex())); });
    connect(stop, &QPushButton::clicked, diagnostics, &ProviderDiagnostics::cancel);
    connect(diagnostics, &ProviderDiagnostics::resultReady, health, [output](quint64, const QJsonObject &row) { output->appendPlainText(QString::fromUtf8(QJsonDocument(row).toJson(QJsonDocument::Compact))); });
    addPage(health, QStringLiteral("Provider health"));


    setupEligibilityPage();

    // General Settings Tab
    QWidget *generalWidget = new QWidget(this);
    QVBoxLayout *generalLayout = new QVBoxLayout(generalWidget);

    m_minimizeToTrayCheck = new QCheckBox(QStringLiteral("Minimize to System Tray on Close"), this);
    m_minimizeToTrayCheck->setObjectName(QStringLiteral("minimizeToTray"));
    m_clearTabsOnCloseCheck = new QCheckBox(QStringLiteral("Clear search tabs when closing the window"), this);
    m_clearTabsOnCloseCheck->setObjectName(QStringLiteral("clearTabsOnClose"));
    m_autostartCheck = new QCheckBox(QStringLiteral("Start KLookup when logging in"), this);
    m_autostartCheck->setObjectName(QStringLiteral("autostartOnLogin"));
    m_captureMode = new QComboBox(this);
    m_captureMode->setObjectName(QStringLiteral("clipboardCaptureMode"));
    m_captureMode->addItems({QStringLiteral("Never"), QStringLiteral("KLookup window is visible"), QStringLiteral("KLookup window has focus"), QStringLiteral("While KLookup is running (including background)")});
    m_searchTrigger = new QComboBox(this);
    m_searchTrigger->setObjectName(QStringLiteral("clipboardSearchTrigger"));
    m_searchTrigger->addItems({QStringLiteral("Never"), QStringLiteral("When opened from tray"), QStringLiteral("When clipboard changes"), QStringLiteral("When window gains focus"), QStringLiteral("When global shortcut is used")});
    m_inputSource = new QComboBox(this);
    m_inputSource->setObjectName(QStringLiteral("clipboardInputSource"));
    m_inputSource->addItems({QStringLiteral("Clipboard copy"), QStringLiteral("Primary selection (X11/Wayland, if supported)")});
    m_autoLookupEnabled = new QCheckBox(QStringLiteral("Enable automatic lookup when a KLookup window is visible"), this);
    m_autoLookupEnabled->setObjectName(QStringLiteral("clipboardAutoLookupEnabled"));
    m_explicitImmediateSearch = new QCheckBox(QStringLiteral("Launch search immediately when triggering explicit clipboard/selection capture shortcut"), this);
    m_explicitImmediateSearch->setObjectName(QStringLiteral("clipboardExplicitImmediateSearch"));
    m_readExistingOnOpen = new QCheckBox(QStringLiteral("Read existing clipboard text when opening KLookup"), this);
    m_readExistingOnOpen->setObjectName(QStringLiteral("clipboardReadExistingOnOpen"));
    m_autoMaxChars = new QSpinBox(this);
    m_autoMaxChars->setObjectName(QStringLiteral("clipboardAutoMaxChars"));
    m_autoMaxChars->setRange(20, 4096);
    m_autoMaxWords = new QSpinBox(this);
    m_autoMaxWords->setObjectName(QStringLiteral("clipboardAutoMaxWords"));
    m_autoMaxWords->setRange(1, 500);
    m_autoDebounceMs = new QSpinBox(this);
    m_autoDebounceMs->setObjectName(QStringLiteral("clipboardAutoDebounceMs"));
    m_autoDebounceMs->setRange(0, 5000);
    m_autoDebounceMs->setSuffix(QStringLiteral(" ms"));
    m_autoHistoryMode = new QComboBox(this);
    m_autoHistoryMode->setObjectName(QStringLiteral("clipboardAutoHistoryMode"));
    m_autoHistoryMode->addItems({QStringLiteral("Never"), QStringLiteral("On interaction (default)"), QStringLiteral("Always")});
    generalLayout->addWidget(m_minimizeToTrayCheck);
    generalLayout->addWidget(m_clearTabsOnCloseCheck);
    generalLayout->addWidget(m_autostartCheck);
    m_enableExperimentalPresentations = new QCheckBox(
        i18n("Enable experimental QML presentations for structured providers"), this);
    m_enableExperimentalPresentations->setObjectName(QStringLiteral("enableExperimentalPresentations"));
    m_enableExperimentalPresentations->setEnabled(PresentationPolicy::isQmlCompiledIn());
    generalLayout->addWidget(m_enableExperimentalPresentations);
    auto *clipboardForm = new QFormLayout;
    clipboardForm->addRow(QStringLiteral("Automatic capture source:"), m_inputSource);
    clipboardForm->addRow(QStringLiteral("Capture clipboard while:"), m_captureMode);
    clipboardForm->addRow(QStringLiteral("Automatically search clipboard:"), m_searchTrigger);
    clipboardForm->addRow(QStringLiteral("Automatic lookup char limit:"), m_autoMaxChars);
    clipboardForm->addRow(QStringLiteral("Automatic lookup word limit:"), m_autoMaxWords);
    clipboardForm->addRow(QStringLiteral("Selection/clipboard debounce:"), m_autoDebounceMs);
    clipboardForm->addRow(QStringLiteral("Automatic search history:"), m_autoHistoryMode);
    generalLayout->addLayout(clipboardForm);
    generalLayout->addWidget(m_autoLookupEnabled);
    generalLayout->addWidget(m_explicitImmediateSearch);
    generalLayout->addWidget(m_readExistingOnOpen);
    m_autoOnlineEnabled = new QCheckBox(QStringLiteral("Allow automatic online lookups for explicitly approved providers (new providers stay excluded until acknowledged)"), this);
    m_autoOnlineEnabled->setObjectName(QStringLiteral("clipboardAutoOnlineEnabled"));
    m_autoOnlineProviders = new QListWidget(this);
    m_autoOnlineProviders->setObjectName(QStringLiteral("clipboardAutoOnlineProviders"));
    m_autoOnlineProviders->setMaximumHeight(110);
    for (SearchProvider *provider : m_providers) {
        if (!provider || provider->classification().facets.contains(QString::fromLatin1(ProviderClassification::LocalVirtualFacet)))
            continue;
        QString token = provider->property(ClipboardPolicy::ProviderIdentityTokenProperty).toString();
        if (token.isEmpty())
            token = ClipboardPolicy::providerIdentityToken(provider->id());
        auto *item = new QListWidgetItem(provider->name() + QStringLiteral(" (") + provider->id() + QStringLiteral(")"), m_autoOnlineProviders);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Unchecked);
        item->setData(Qt::UserRole, provider->id());
        item->setData(Qt::UserRole + 1, token);
    }
    generalLayout->addWidget(m_autoOnlineEnabled);
    generalLayout->addWidget(m_autoOnlineProviders);
    m_autoOnlineProviders->setEnabled(false);
    connect(m_autoOnlineEnabled, &QCheckBox::toggled, m_autoOnlineProviders, &QWidget::setEnabled);
    auto *hint = new QLabel(QStringLiteral("Capture permission is checked first. Capture alone quietly prepares the search field. Automatic searches never raise a window."), this);
    hint->setWordWrap(true);
    generalLayout->addWidget(hint);
    m_showRecent = new QCheckBox(QStringLiteral("Show recent activity"), this);
    m_showRecent->setObjectName(QStringLiteral("showRecentActivity"));
    m_recordClipboardRecent = new QCheckBox(QStringLiteral("Record clipboard activity (turn off to remove clipboard entries)"), this);
    m_recordClipboardRecent->setObjectName(QStringLiteral("recordClipboardActivity"));
    m_persistClipboardRecent = new QCheckBox(QStringLiteral("Save recorded clipboard activity between sessions (24 hours)"), this);
    m_persistClipboardRecent->setObjectName(QStringLiteral("persistClipboardActivity"));
    generalLayout->addWidget(m_showRecent);
    generalLayout->addWidget(m_recordClipboardRecent);
    generalLayout->addWidget(m_persistClipboardRecent);
    auto *recentHint = new QLabel(QStringLiteral("Hiding recent activity keeps saved history. Clipboard recording defaults off; enabling "
                                                 "it alone keeps items in memory. Automatic clipboard search tabs are session-only."),
                                  this);
    recentHint->setWordWrap(true);
    generalLayout->addWidget(recentHint);
    generalLayout->addStretch();

    addPage(generalWidget, QStringLiteral("General"));

    m_languages = new LanguagePreferencesWidget(this);
    addPage(m_languages, QStringLiteral("Languages"));

    // Load current settings
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    KConfigGroup genGroup(config, QStringLiteral("General"));
    m_minimizeToTrayCheck->setChecked(genGroup.readEntry(QStringLiteral("MinimizeToTray"), true));
    m_clearTabsOnCloseCheck->setChecked(genGroup.readEntry(QStringLiteral("ClearTabsOnClose"), false));
    m_autostartCheck->setChecked(m_autostartManager ? m_autostartManager->isAutostartEnabled() : false);
    if (m_enableExperimentalPresentations)
        m_enableExperimentalPresentations->setChecked(PresentationPolicy::experimentalEnabled());
    const auto policy = ClipboardPolicy::read(genGroup);
    m_captureMode->setCurrentIndex(int(policy.capture));
    m_searchTrigger->setCurrentIndex(int(policy.trigger));
    m_inputSource->setCurrentIndex(int(policy.inputSource));
    m_autoLookupEnabled->setChecked(policy.autoLookupEnabled);
    m_explicitImmediateSearch->setChecked(policy.explicitCaptureImmediateSearch);
    m_readExistingOnOpen->setChecked(policy.readExistingOnOpen);
    m_autoMaxChars->setValue(policy.autoMaxChars);
    m_autoMaxWords->setValue(policy.autoMaxWords);
    m_autoDebounceMs->setValue(policy.autoDebounceMs);
    m_autoHistoryMode->setCurrentIndex(int(policy.autoHistoryMode));
    m_autoOnlineEnabled->setChecked(policy.autoOnlineEnabled);
    m_autoOnlineProviders->setEnabled(policy.autoOnlineEnabled);
    ClipboardPolicy::Policy previewPolicy = policy;
    previewPolicy.autoOnlineEnabled = true;
    for (int i = 0; i < m_autoOnlineProviders->count(); ++i) {
        auto *item = m_autoOnlineProviders->item(i);
        const QString id = item->data(Qt::UserRole).toString();
        const QString token = item->data(Qt::UserRole + 1).toString();
        const bool approved = previewPolicy.permitsAutoOnlineProvider(id, token, {});
        item->setCheckState(approved ? Qt::Checked : Qt::Unchecked);
    }
    connect(m_autoLookupEnabled, &QCheckBox::toggled, this, [this](bool checked) {
        if (checked && m_captureMode->currentIndex() == int(ClipboardPolicy::Capture::Never)) {
            const QSignalBlocker blocker(m_captureMode);
            m_captureMode->setCurrentIndex(int(ClipboardPolicy::Capture::Visible));
        }
    });
    connect(m_captureMode, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index == int(ClipboardPolicy::Capture::Never) && m_autoLookupEnabled->isChecked()) {
            const QSignalBlocker blocker(m_autoLookupEnabled);
            m_autoLookupEnabled->setChecked(false);
        }
    });
    m_showRecent->setChecked(genGroup.readEntry(QStringLiteral("ShowRecentActivity"), true));
    m_recordClipboardRecent->setChecked(genGroup.readEntry(QStringLiteral("RecordClipboardActivity"), false));
    m_persistClipboardRecent->setChecked(genGroup.readEntry(QStringLiteral("PersistClipboardActivity"), false));
    m_persistClipboardRecent->setEnabled(m_recordClipboardRecent->isChecked());
    connect(m_recordClipboardRecent, &QCheckBox::toggled, m_persistClipboardRecent, &QWidget::setEnabled);

    connect(m_loginButton, &QPushButton::clicked, this, &SettingsDialog::showLoginDialog);

    connect(button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &SettingsDialog::saveSettings);
    connect(button(QDialogButtonBox::Ok), &QPushButton::clicked, this, &SettingsDialog::saveSettings);

}

SettingsDialog::~SettingsDialog()
{
}

void SettingsDialog::showLoginDialog()
{
    QListWidgetItem *item = m_listWidget->currentItem();
    if (!item) {
        QMessageBox::warning(this, QStringLiteral("Error"), QStringLiteral("Please select a provider first."));
        return;
    }

    SearchProvider *provider = item->data(Qt::UserRole).value<SearchProvider*>();
    const auto descriptor = authenticationDescriptorV2(provider);
    if (!provider || !descriptor.usable()) {
        QMessageBox::information(this, QStringLiteral("Not Supported"), QStringLiteral("This provider does not support authentication."));
        return;
    }

    if (descriptor.mode == AuthenticationMode::OAuth2Pkce && m_authentication) {
        const QString clientId = descriptor.publicClientId.isEmpty() ? m_clientId->text().trimmed() : descriptor.publicClientId;
        KConfigGroup auth(KSharedConfig::openConfig(QStringLiteral("klookuprc")), QStringLiteral("Authentication-") + provider->id());
        if (descriptor.publicClientId.isEmpty()) {
            auth.writeEntry(QStringLiteral("ClientId"), clientId);
            auth.sync(); m_clientDrafts[provider->id()] = clientId;
        }
        m_authentication->sessionFor(provider)->connectOAuth(clientId, (m_rememberAuth->isChecked() && descriptor.walletSupported));
        return;
    }
    bool ok;
    QString token = promptForToken(QStringLiteral("Login to %1").arg(provider->name()),
                                   descriptor.tokenLabel.toHtmlEscaped() + QLatin1Char(':'),
                                   &ok);
    if (ok) {
        if (m_authentication) {
            m_authentication->sessionFor(provider)->setManualToken(token, (m_rememberAuth->isChecked() && descriptor.walletSupported));
            return;
        }
        provider->setCredentials(QString(), token);
        if (!(m_rememberAuth->isChecked() && descriptor.walletSupported)) { displayInfo(QStringLiteral("Session only"), QStringLiteral("Credentials will only be used for this session.")); return; }
        SettingsDialog::PersistResult result = performPersistence(provider->id(), token);
        showPersistenceFeedback(result, provider->name());
    }
}

void SettingsDialog::updateAuthenticationUi()
{
    auto *item = m_listWidget->currentItem();
    auto *provider = item ? item->data(Qt::UserRole).value<SearchProvider *>() : nullptr;
    const auto descriptor = authenticationDescriptorV2(provider);
    const bool supported = descriptor.usable();
    const bool oauth = supported && descriptor.mode == AuthenticationMode::OAuth2Pkce;
    const bool editableClient = oauth && descriptor.publicClientId.isEmpty();
    const QString id = provider ? provider->id() : QString();
    if (m_authProviderId != id) {
        m_authProviderId = id;
        m_clientId->setText(m_clientDrafts.value(id));
    }
    m_clientId->setVisible(editableClient); m_clientId->setEnabled(editableClient);
    m_clientIdLabel->setVisible(editableClient);
    if (!editableClient) m_clientId->clear();
    for (auto *button : {m_loginButton, m_restoreAuth, m_disconnectAuth}) button->setVisible(supported);
    m_rememberAuth->setVisible(supported && descriptor.walletSupported && isWalletAvailable());
    m_authMode->setText(oauth ? QStringLiteral("OAuth 2.0 Authorization Code + PKCE (system browser)") :
        (supported ? QStringLiteral("Manually supplied %1").arg(descriptor.tokenLabel) : (descriptor.mode == AuthenticationMode::None ? QStringLiteral("No authentication required") : QStringLiteral("Declared authentication is not implemented"))));
    auto *session = m_authentication && provider ? m_authentication->sessionFor(provider) : nullptr;
    const bool busy = session && (session->state() == ProviderAuthSession::State::Authorizing || session->state() == ProviderAuthSession::State::Refreshing);
    m_loginButton->setText(oauth ? QStringLiteral("Connect / reauthorize in browser…") : QStringLiteral("Set %1…").arg(descriptor.tokenLabel));
    m_loginButton->setEnabled(supported && !busy);
    m_restoreAuth->setVisible(supported && session && descriptor.walletSupported && isWalletAvailable());
    m_restoreAuth->setEnabled(session && !busy);
    m_disconnectAuth->setVisible(supported && session);
    m_disconnectAuth->setEnabled(session != nullptr);
    m_cancelAuth->setEnabled(busy); m_cancelAuth->setVisible(supported && busy);
    m_rememberAuth->setEnabled(supported);
    m_authStatus->setVisible(supported);
    m_authStatus->setText(session ? session->statusText() : (supported ? QStringLiteral("Manual credentials can be saved to KWallet or used for this session only") : QString()));
    QString details;
    if (oauth) {
        const QString redirect = descriptor.oauth.callbackPort ? QStringLiteral("http://127.0.0.1:%1%2").arg(descriptor.oauth.callbackPort).arg(descriptor.oauth.callbackPath) :
            QStringLiteral("Provider-supported dynamic loopback port on 127.0.0.1") + descriptor.oauth.callbackPath;
        details = QStringLiteral("Register the callback in your developer application: %1\nRequested scopes: %2").arg(redirect, descriptor.oauth.scopes.join(QStringLiteral(", ")));
        if (session && !session->callbackUrl().isEmpty()) details += QStringLiteral("\nCurrent callback: ") + session->callbackUrl().toString();
    }
    if (!descriptor.guidance.isEmpty()) details += QLatin1Char('\n') + descriptor.guidance;
    m_oauthDetails->setText(details);
    m_oauthDetails->setVisible(!details.isEmpty());
}

void SettingsDialog::saveSettings()
{
    m_languages->saveSettings();
    KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    KConfigGroup providersGroup(config, QStringLiteral("Providers"));

    KConfigGroup groupPolicies(config, QStringLiteral("ProviderGroups"));
    for (const auto &id : m_changedGroups) {
        if (m_groupOverrides.contains(id)) groupPolicies.writeEntry(id, m_groupOverrides.value(id));
        else groupPolicies.deleteEntry(id);
    }
    for (const auto &id : m_changedSources) {
        const auto choice = m_sourceOverrides.value(id);
        if (choice) providersGroup.writeEntry(id + QStringLiteral("_Enabled"), *choice);
        else providersGroup.deleteEntry(id + QStringLiteral("_Enabled"));
    }

    for (int i = 0; i < m_listWidget->count(); ++i) {
        QListWidgetItem *item = m_listWidget->item(i);
        SearchProvider *provider = item->data(Qt::UserRole).value<SearchProvider*>();
        if (provider) {
            bool isEnabled = ProviderEligibility::resolve(providersGroup, groupPolicies, provider->id(), provider->classification()).enabled;
            provider->setEnabled(isEnabled);
            if (auto *capability = qobject_cast<SearchProviderOptions *>(provider); capability && m_providerOptions.contains(provider))
                capability->saveOptions(m_providerOptions.value(provider));
        }
    }

    QStringList changedPackages;
    for (int row = 0; row < m_packages.size(); ++row) {
        const auto &pkg = m_packages[row].package;
        const bool enabled = ProviderEligibility::resolve(providersGroup, groupPolicies, pkg.id(), pkg.manifest().classification).enabled;
        const bool changedEnablement = enabled != pkg.isEnabled();
        const QByteArray oldApproval = providersGroup.readEntry(pkg.id() + QStringLiteral("_Approval"), QByteArray());
        const bool oldRevoked = providersGroup.readEntry(pkg.id() + QStringLiteral("_Revoked"), false);
        if (m_approvalDrafts.contains(pkg.id())) {
            const bool approve = m_approvalDrafts.value(pkg.id());
            const auto current = ProviderPackage::fromDirectory(pkg.packageDir(), pkg.locationType(), pkg.symlinkPolicy());
            if (approve && (!current.isValid() || current.approvalFingerprint() != pkg.approvalFingerprint())) {
                displayWarning(QStringLiteral("Package changed"), QStringLiteral("The package changed during review. Retry discovery and review it again."));
                return;
            }
            pkg.saveApproval(providersGroup, approve);
        }
        if (m_retryPackages || changedEnablement ||
            oldApproval != providersGroup.readEntry(pkg.id() + QStringLiteral("_Approval"), QByteArray()) ||
            oldRevoked != providersGroup.readEntry(pkg.id() + QStringLiteral("_Revoked"), false))
            changedPackages.append(pkg.id());
        for (auto *provider : m_providers) if (provider->id() == pkg.id())
            provider->setEnabled(enabled && (!m_approvalDrafts.contains(pkg.id()) || m_approvalDrafts.value(pkg.id())));
    }

    if (m_clientDrafts.contains(m_authProviderId)) m_clientDrafts[m_authProviderId] = m_clientId->text().trimmed();
    for (auto it = m_clientDrafts.cbegin(); it != m_clientDrafts.cend(); ++it) {
        KConfigGroup auth(config, QStringLiteral("Authentication-") + it.key());
        auth.writeEntry(QStringLiteral("ClientId"), it.value());
    }
    KConfigGroup genGroup(config, QStringLiteral("General"));
    genGroup.writeEntry(QStringLiteral("MinimizeToTray"), m_minimizeToTrayCheck->isChecked());
    genGroup.writeEntry(QStringLiteral("ClearTabsOnClose"), m_clearTabsOnCloseCheck->isChecked());
    if (m_enableExperimentalPresentations)
        genGroup.writeEntry(QStringLiteral("EnableExperimentalPresentations"), m_enableExperimentalPresentations->isChecked());
    if (!m_presentationDrafts.isEmpty()) {
        KConfigGroup presentationGroup(config, QStringLiteral("Presentation"));
        for (auto it = m_presentationDrafts.cbegin(); it != m_presentationDrafts.cend(); ++it) {
            const QString key = it.key() + QStringLiteral("_Mode");
            if (it.value() == QLatin1String("default"))
                presentationGroup.deleteEntry(key);
            else
                presentationGroup.writeEntry(key, it.value());
        }
    }
    if (m_mangaBakaTagWeightDefault) {
        const QString selected = m_mangaBakaTagWeightDefault->currentData().toString();
        if (selected != m_mangaBakaTagWeightInitial) {
            MangaBakaExperimentalModel::setDefaultTagWeightOverride(selected);
            m_mangaBakaTagWeightInitial = selected;
        }
    }
    genGroup.writeEntry(QStringLiteral("ShowRecentActivity"), m_showRecent->isChecked());
    genGroup.writeEntry(QStringLiteral("RecordClipboardActivity"), m_recordClipboardRecent->isChecked());
    genGroup.writeEntry(QStringLiteral("PersistClipboardActivity"),
                        m_recordClipboardRecent->isChecked() && m_persistClipboardRecent->isChecked());
    ClipboardPolicy::Policy policy = ClipboardPolicy::read(genGroup);
    policy.capture = ClipboardPolicy::Capture(m_captureMode->currentIndex());
    policy.trigger = ClipboardPolicy::Trigger(m_searchTrigger->currentIndex());
    policy.inputSource = ClipboardPolicy::InputSource(m_inputSource->currentIndex());
    policy.autoLookupEnabled = m_autoLookupEnabled->isChecked();
    policy.explicitCaptureImmediateSearch = m_explicitImmediateSearch->isChecked();
    policy.readExistingOnOpen = m_readExistingOnOpen->isChecked();
    policy.autoMaxChars = m_autoMaxChars->value();
    policy.autoMaxWords = m_autoMaxWords->value();
    policy.autoDebounceMs = m_autoDebounceMs->value();
    policy.autoHistoryMode = ClipboardPolicy::AutoHistoryMode(m_autoHistoryMode->currentIndex());
    policy.autoOnlineEnabled = m_autoOnlineEnabled->isChecked();
    QStringList selectedOnline;
    QStringList acknowledgedOnline;
    QStringList selectedTokens;
    QStringList acknowledgedTokens;
    for (int i = 0; i < m_autoOnlineProviders->count(); ++i) {
        auto *item = m_autoOnlineProviders->item(i);
        const QString id = item->data(Qt::UserRole).toString();
        const QString token = item->data(Qt::UserRole + 1).toString();
        acknowledgedOnline.append(id);
        if (!token.isEmpty())
            acknowledgedTokens.append(token);
        if (item->checkState() == Qt::Checked) {
            selectedOnline.append(id);
            if (!token.isEmpty())
                selectedTokens.append(token);
        }
    }
    policy.autoOnlineAllowedProviderIds = selectedOnline;
    policy.autoOnlineAllowedProviderTokens = selectedTokens;
    if (policy.autoOnlineEnabled) {
        policy.autoAcknowledgedOnlineProviderIds = acknowledgedOnline;
        policy.autoAcknowledgedOnlineProviderTokens = acknowledgedTokens;
    }
    ClipboardPolicy::write(genGroup, policy);
    if (m_directoriesChanged) {
        KConfigGroup dirGroup(config, QStringLiteral("ProviderDirectories"));
        ProviderPackageDiscovery::writeConfiguredDirectories(dirGroup, m_providerDirectories);
        m_retryPackages = true;
    }
    config->sync();
    if (m_autostartManager) {
        m_autostartManager->setAutostartEnabled(m_autostartCheck->isChecked());
    }
    emit settingsApplied();
    if (m_retryPackages || !changedPackages.isEmpty()) emit packageChangesApplied(changedPackages);
    if (m_packagesChanged || !changedPackages.isEmpty()) accept(); // Recreate packages only after widgets release their provider references.
}

SettingsDialog::PersistResult SettingsDialog::performPersistence(const QString &providerId, const QString &token)
{
    if (!isWalletAvailable()) {
        return PersistResult::Unavailable;
    }
    if (!openWallet()) {
        return PersistResult::OpenFailed;
    }
    if (!walletHasFolder(QStringLiteral("KLookup"))) {
        if (!walletCreateFolder(QStringLiteral("KLookup"))) {
            closeWallet();
            return PersistResult::FolderFailed;
        }
    }
    if (!walletSetFolder(QStringLiteral("KLookup"))) {
        closeWallet();
        return PersistResult::FolderFailed;
    }
    if (walletWritePassword(providerId, token) != 0) {
        closeWallet();
        return PersistResult::WriteFailed;
    }
    closeWallet();
    return PersistResult::Success;
}

void SettingsDialog::showPersistenceFeedback(PersistResult result, const QString &providerName)
{
    switch (result) {
    case PersistResult::Success:
        displayInfo(QStringLiteral("Saved"), QStringLiteral("Credentials saved for %1.").arg(providerName));
        break;
    case PersistResult::Unavailable:
        displayWarning(QStringLiteral("Storage Unavailable"), QStringLiteral("Credential storage is not available on this platform. Credentials will only be used for this session."));
        break;
    case PersistResult::OpenFailed:
        displayWarning(QStringLiteral("Storage Error"), QStringLiteral("Failed to open the wallet. Credentials will only be used for this session."));
        break;
    case PersistResult::FolderFailed:
        displayWarning(QStringLiteral("Storage Error"), QStringLiteral("Failed to create or access the required wallet folder. Credentials will only be used for this session."));
        break;
    case PersistResult::WriteFailed:
        displayWarning(QStringLiteral("Storage Error"), QStringLiteral("Failed to save credentials to the wallet. Credentials will only be used for this session."));
        break;
    }
}

bool SettingsDialog::isWalletAvailable() const {
#ifndef Q_OS_WASM
    return true;
#else
    return false;
#endif
}

bool SettingsDialog::openWallet() {
#ifndef Q_OS_WASM
    m_wallet = KWallet::Wallet::openWallet(KWallet::Wallet::LocalWallet(), winId(), KWallet::Wallet::Synchronous);
    return m_wallet != nullptr;
#else
    return false;
#endif
}

bool SettingsDialog::walletHasFolder(const QString& folder) {
#ifndef Q_OS_WASM
    return m_wallet && m_wallet->hasFolder(folder);
#else
    Q_UNUSED(folder);
    return false;
#endif
}

bool SettingsDialog::walletCreateFolder(const QString& folder) {
#ifndef Q_OS_WASM
    return m_wallet && m_wallet->createFolder(folder);
#else
    Q_UNUSED(folder);
    return false;
#endif
}

bool SettingsDialog::walletSetFolder(const QString& folder) {
#ifndef Q_OS_WASM
    return m_wallet && m_wallet->setFolder(folder);
#else
    Q_UNUSED(folder);
    return false;
#endif
}

int SettingsDialog::walletWritePassword(const QString& key, const QString& password) {
#ifndef Q_OS_WASM
    if (!m_wallet) return -1;
    return m_wallet->writePassword(key, password);
#else
    Q_UNUSED(key);
    Q_UNUSED(password);
    return -1;
#endif
}

void SettingsDialog::closeWallet() {
#ifndef Q_OS_WASM
    delete m_wallet;
    m_wallet = nullptr;
#endif
}

void SettingsDialog::displayWarning(const QString& title, const QString& text) {
    QMessageBox::warning(this, title, text);
}

void SettingsDialog::displayInfo(const QString& title, const QString& text) {
    QMessageBox::information(this, title, text);
}

QString SettingsDialog::promptForToken(const QString& title, const QString& label, bool *ok) {
    return QInputDialog::getText(this, title, label, QLineEdit::Password, QString(), ok);
}

AutostartManager *SettingsDialog::autostartManager() const
{
    return m_autostartManager.get();
}

void SettingsDialog::setAutostartManager(std::unique_ptr<AutostartManager> manager)
{
    m_autostartManager = std::move(manager);
    if (m_autostartManager && m_autostartCheck) {
        m_autostartCheck->setChecked(m_autostartManager->isAutostartEnabled());
    }
}

void SettingsDialog::setupEligibilityPage()
{
    const auto config = KSharedConfig::openConfig(QStringLiteral("klookuprc"));
    const KConfigGroup providers(config, QStringLiteral("Providers")), groups(config, QStringLiteral("ProviderGroups"));
    for (auto *provider : m_providers) {
        m_sourceClassifications.insert(provider->id(), provider->classification());
        m_sourceNames.insert(provider->id(), provider->name());
    }
    for (const auto &record : m_packages) {
        m_sourceClassifications.insert(record.package.id(), record.package.manifest().classification);
        m_sourceNames.insert(record.package.id(), record.package.name());
    }
    for (auto it = m_sourceNames.begin(); it != m_sourceNames.end(); ++it) {
        const auto key = it.key() + QStringLiteral("_Enabled");
        m_sourceOverrides.insert(it.key(), providers.hasKey(key) ? std::optional<bool>(providers.readEntry(key, false)) : std::nullopt);
    }
    for (const auto &key : groups.keyList()) m_groupOverrides.insert(key, groups.readEntry(key, false));
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    auto *help = new QLabel(i18n("Source selection controls which providers are queried. Explicit provider choices win over group policies; conflicting groups prefer disabled. Partial checks inherit the provider default. Changes apply to future searches; no query runs here."), page);
    help->setTextFormat(Qt::PlainText); help->setWordWrap(true); layout->addWidget(help);
    m_policyGroups = new QListWidget(page); m_policyGroups->setObjectName(QStringLiteral("sourceGroupPolicies"));
    m_policyGroups->setAccessibleName(i18n("Global source group policies"));
    QSet<QString> facets;
    for (const auto &classification : m_sourceClassifications) for (const auto &id : classification.facets) facets.insert(id);
    auto sorted = facets.values(); sorted.sort();
    for (const auto &id : sorted) {
        ProviderClassification labels;
        auto *item = new QListWidgetItem(labels.label(id), m_policyGroups);
        item->setData(Qt::UserRole, id);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsUserTristate);
        item->setCheckState(m_groupOverrides.contains(id) ? (m_groupOverrides.value(id) ? Qt::Checked : Qt::Unchecked) : Qt::PartiallyChecked);
        item->setToolTip(i18n("Checked: enable group; unchecked: disable group; partial: inherit. Individual provider overrides take precedence."));
    }
    layout->addWidget(m_policyGroups, 1);
    m_effectiveSources = new QListWidget(page); m_effectiveSources->setObjectName(QStringLiteral("effectiveSourcePolicies"));
    m_effectiveSources->setAccessibleName(i18n("Effective source selection and override reasons"));
    for (auto it = m_sourceNames.begin(); it != m_sourceNames.end(); ++it) {
        auto *item = new QListWidgetItem(m_effectiveSources); item->setData(Qt::UserRole, it.key());
    }
    layout->addWidget(m_effectiveSources, 1);
    auto *reset = new QPushButton(i18n("Use group / provider default for selected source"), page);
    reset->setObjectName(QStringLiteral("resetSourceOverride")); layout->addWidget(reset);
    connect(reset, &QPushButton::clicked, this, [this] {
        if (const auto *item = m_effectiveSources->currentItem()) {
            const auto id = item->data(Qt::UserRole).toString();
            m_sourceOverrides[id] = std::nullopt; m_changedSources.insert(id); updateEligibilityUi();
        }
    });
    connect(m_policyGroups, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        const auto id = item->data(Qt::UserRole).toString();
        if (item->checkState() == Qt::PartiallyChecked) m_groupOverrides.remove(id);
        else m_groupOverrides[id] = item->checkState() == Qt::Checked;
        m_changedGroups.insert(id); updateEligibilityUi();
    });
    connect(m_listWidget, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        if ((item->checkState() == Qt::Checked) == item->data(Qt::UserRole + 1).toBool()) return;
        if (auto *provider = item->data(Qt::UserRole).value<SearchProvider *>()) {
            m_sourceOverrides[provider->id()] = item->checkState() == Qt::Checked;
            m_changedSources.insert(provider->id()); updateEligibilityUi();
        }
    });
    connect(m_packageList, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        if ((item->checkState() == Qt::Checked) == item->data(Qt::UserRole + 1).toBool()) return;
        const int row = m_packageList->row(item);
        if (row < 0 || row >= m_packages.size()) return;
        const auto id = m_packages[row].package.id();
        m_sourceOverrides[id] = item->checkState() == Qt::Checked; m_changedSources.insert(id); updateEligibilityUi();
    });
    updateEligibilityUi(); m_eligibilityPage = addPage(page, i18n("Source selection"));
}

bool SettingsDialog::focusProvider(const QString &providerId, const QString &target)
{
    if (target == QLatin1String("eligibility") && m_eligibilityPage) {
        setCurrentPage(m_eligibilityPage);
        if (m_effectiveSources && !providerId.isEmpty()) {
            for (int row = 0; row < m_effectiveSources->count(); ++row) {
                auto *item = m_effectiveSources->item(row);
                if (item && item->data(Qt::UserRole).toString() == providerId) {
                    m_effectiveSources->setCurrentRow(row);
                    break;
                }
            }
        }
        return true;
    }
    if (target == QLatin1String("packages") && m_packagesPage) {
        setCurrentPage(m_packagesPage);
        if (m_packageList) {
            for (int row = 0; row < m_packages.size() && row < m_packageList->count(); ++row) {
                if (m_packages[row].package.id() == providerId) {
                    m_packageList->setCurrentRow(row);
                    break;
                }
            }
        }
        return true;
    }
    if (m_listWidget && m_providersPage) {
        for (int row = 0; row < m_listWidget->count(); ++row) {
            auto *item = m_listWidget->item(row);
            auto *provider = item ? item->data(Qt::UserRole).value<SearchProvider *>() : nullptr;
            if (provider && provider->id() == providerId) {
                setCurrentPage(m_providersPage);
                m_listWidget->setCurrentRow(row);
                return true;
            }
        }
    }
    if (m_packageList && m_packagesPage) {
        for (int row = 0; row < m_packages.size() && row < m_packageList->count(); ++row) {
            if (m_packages[row].package.id() == providerId) {
                setCurrentPage(m_packagesPage);
                m_packageList->setCurrentRow(row);
                return true;
            }
        }
    }
    if (m_providersPage)
        setCurrentPage(m_providersPage);
    return false;
}

void SettingsDialog::updateEligibilityUi()
{
    const QSignalBlocker nativeBlock(m_listWidget), packageBlock(m_packageList);
    for (int row = 0; row < m_effectiveSources->count(); ++row) {
        auto *item = m_effectiveSources->item(row); const auto id = item->data(Qt::UserRole).toString();
        const auto decision = ProviderEligibility::evaluate(id, m_sourceClassifications.value(id), m_sourceOverrides.value(id), m_groupOverrides);
        item->setText(m_sourceNames.value(id) + (decision.enabled ? i18n(" — Enabled: ") : i18n(" — Disabled: ")) + decision.reason);
        item->setToolTip(decision.reason.toHtmlEscaped());
        for (int index = 0; index < m_listWidget->count(); ++index) {
            auto *provider = m_listWidget->item(index)->data(Qt::UserRole).value<SearchProvider *>();
            if (provider && provider->id() == id) {
                m_listWidget->item(index)->setCheckState(decision.enabled ? Qt::Checked : Qt::Unchecked);
                m_listWidget->item(index)->setData(Qt::UserRole + 1, decision.enabled);
            }
        }
        for (int index = 0; index < m_packages.size(); ++index) if (m_packages[index].package.id() == id) {
            m_packageList->item(index)->setCheckState(decision.enabled ? Qt::Checked : Qt::Unchecked);
            m_packageList->item(index)->setData(Qt::UserRole + 1, decision.enabled);
        }
    }
}
