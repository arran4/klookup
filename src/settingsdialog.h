#ifndef SETTINGSDIALOG_H
#define SETTINGSDIALOG_H

#include <KPageDialog>
#include "providerpackage.h"
#include "providereligibility.h"
#include <QSet>
#include <QListWidget>
#include <QMap>
#include <memory>

class SearchProvider;
class LanguagePreferencesWidget;
class ProviderAuthManager;
class AutostartManager;
class QLabel;
class QLineEdit;
class QPushButton;

namespace KWallet {
    class Wallet;
}
class QCheckBox;
class QComboBox;
class QSpinBox;

class SettingsDialog : public KPageDialog
{
    Q_OBJECT

public:
    enum class PersistResult { Success, Unavailable, OpenFailed, FolderFailed, WriteFailed };

    explicit SettingsDialog(const QList<SearchProvider*> &providers, QWidget *parent = nullptr, ProviderAuthManager *authentication = nullptr, const QList<ProviderPackageStatus> &packages = {});
    ~SettingsDialog();

    AutostartManager *autostartManager() const;
    void setAutostartManager(std::unique_ptr<AutostartManager> manager);
    bool focusProvider(const QString &providerId, const QString &target = {});

signals:
    void settingsApplied();
    void packageChangesApplied(const QStringList &ids);

protected:
    virtual bool isWalletAvailable() const;
    virtual bool openWallet();
    virtual bool walletHasFolder(const QString& folder);
    virtual bool walletCreateFolder(const QString& folder);
    virtual bool walletSetFolder(const QString& folder);
    virtual int walletWritePassword(const QString& key, const QString& password);
    virtual void closeWallet();

    virtual void displayWarning(const QString& title, const QString& text);
    virtual void displayInfo(const QString& title, const QString& text);
    virtual QString promptForToken(const QString& title, const QString& label, bool *ok);

    PersistResult performPersistence(const QString &providerId, const QString &token);
    void showPersistenceFeedback(PersistResult result, const QString &providerName);

private slots:
    void saveSettings();
    void showLoginDialog();
    void updateAuthenticationUi();

private:
    LanguagePreferencesWidget *m_languages = nullptr;
    void setupEligibilityPage();
    void updateEligibilityUi();
    QMap<QString, ProviderClassification> m_sourceClassifications;
    QMap<QString, QString> m_sourceNames;
    QMap<QString, std::optional<bool>> m_sourceOverrides;
    QMap<QString, bool> m_groupOverrides;
    QSet<QString> m_changedSources, m_changedGroups;
    QListWidget *m_policyGroups = nullptr;
    QListWidget *m_effectiveSources = nullptr;
    QList<SearchProvider*> m_providers;
    QList<ProviderPackageStatus> m_packages;
    QListWidget *m_packageList = nullptr;
    QListWidget *m_providerDirectoriesList = nullptr;
    QList<ConfiguredProviderDirectory> m_providerDirectories;
    bool m_directoriesChanged = false;
    QMap<QString, bool> m_approvalDrafts;
    bool m_packagesChanged = false;
    bool m_retryPackages = false;
    ProviderAuthManager *m_authentication = nullptr;
    QMap<QString, QString> m_clientDrafts;
    QString m_authProviderId;
    QLineEdit *m_clientId;
    QLabel *m_clientIdLabel;
    QLabel *m_authStatus;
    QLabel *m_authMode;
    QLabel *m_oauthDetails;
    QCheckBox *m_rememberAuth;
    QPushButton *m_loginButton;
    QPushButton *m_restoreAuth;
    QPushButton *m_disconnectAuth;
    QPushButton *m_cancelAuth;
    QListWidget *m_listWidget;
    KPageWidgetItem *m_providersPage = nullptr;
    KPageWidgetItem *m_packagesPage = nullptr;
    KPageWidgetItem *m_eligibilityPage = nullptr;
    QMap<SearchProvider *, QWidget *> m_providerOptions;

    QCheckBox *m_minimizeToTrayCheck;
    QCheckBox *m_clearTabsOnCloseCheck;
    QCheckBox *m_autostartCheck;
    QCheckBox *m_enableExperimentalPresentations = nullptr;
    QComboBox *m_providerPresentationMode = nullptr;
    QComboBox *m_mangaBakaTagWeightDefault = nullptr;
    QString m_mangaBakaTagWeightInitial;
    QComboBox *m_packagePresentationMode = nullptr;
    QMap<QString, QString> m_presentationDrafts;
    std::unique_ptr<AutostartManager> m_autostartManager;
    QComboBox *m_captureMode;
    QComboBox *m_searchTrigger;
    QComboBox *m_inputSource = nullptr;
    QCheckBox *m_autoLookupEnabled = nullptr;
    QCheckBox *m_explicitImmediateSearch = nullptr;
    QCheckBox *m_readExistingOnOpen = nullptr;
    QSpinBox *m_autoMaxChars = nullptr;
    QSpinBox *m_autoMaxWords = nullptr;
    QSpinBox *m_autoDebounceMs = nullptr;
    QComboBox *m_autoHistoryMode = nullptr;
    QCheckBox *m_autoOnlineEnabled = nullptr;
    QListWidget *m_autoOnlineProviders = nullptr;
    QCheckBox *m_showRecent;
    QCheckBox *m_recordClipboardRecent;
    QCheckBox *m_persistClipboardRecent;
    KWallet::Wallet *m_wallet = nullptr;
};

#endif // SETTINGSDIALOG_H
