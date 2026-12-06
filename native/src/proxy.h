#pragma once
#include "jobs.h"
#include <QTimer>
#include <optional>
#include <yaml-cpp/yaml.h>
namespace hexagon {
YAML::Node profileFromText(const QByteArray &text);
QByteArray makeRuntimeProfile(const QByteArray &source, int mixed, int controller, const QString &secret,
                              bool tun, const QJsonObject &routing, const QString &mode = {});
QJsonObject selectWindowsCore(const QJsonArray &assets);
QJsonArray coreAssetsFromHtml(const QByteArray &html);
struct SubscriptionStatus {
    QString summary;
    QString detail;
    bool failed = false;
};

class ProxyService : public QObject {
    Q_OBJECT
  public:
    ProxyService(Storage &storage, QObject *parent = nullptr);
    Storage &store;
    Http api, downloads;
    QProcess process;
    QTimer poll, failoverTimer;
    bool busy = false, connected = false, systemEnabled = false, tunEnabled = false, downloading = false;
    bool installingBundle = false;
    QString coreInstallStatus;
    QString mode = "rule", lastError;
    QJsonObject proxies, connections;
    void start(bool useSystemProxy = false);
    void stop();
    void shutdown();
    void downloadCore(bool releasePage = false);
    void installBundledCore(bool restore = false);
    bool hasPendingCore() const;
    void request(const QString &endpoint, const QByteArray &method, const QJsonObject &body, JsonCallback cb);
    void refresh();
    void refreshNodeList();
    void setMode(const QString &value);
    void selectNode(const QString &group, const QString &node);
    void testNode(const QString &node, JsonCallback cb);
    bool setSystemProxy(bool enable, QString *error = nullptr);
    void importSubscription(const QString &name, const QString &source);
    void activateSubscription(const QString &id);
    void removeSubscription(const QString &id);
    void refreshSubscription(const QString &id);
    void setSubscriptionUpdateInterval(const QString &id, int minutes);
    bool subscriptionBusy() const { return updatingSubscription || subscriptionRecovery.has_value(); }
    SubscriptionStatus subscriptionStatus(const QString &id) const { return subscriptionStatuses.value(id); }
    qint64 subscriptionNextUpdate(const QJsonObject &item) const;
    void checkFailover();
    void toggleBackup(const QString &group, const QString &node);
    QJsonObject subscriptions() const;
    QString corePath() const;
    QString controlSecret() const;
  signals:
    void changed();
    void coreDownloadProgress(QString message);
    void nodesChanged();
    void nodeListFinished(QString error);
    void errorOccurred(QString message);
    void subscriptionsChanged();
    void subscriptionStatusChanged(const QString &id);
    void subscriptionApplied(QString message);
    void logged(QString message);
    void trafficChanged(QJsonObject state);

  protected:
    virtual void fetchCoreUrl(QUrl url, BytesCallback callback, int timeout);
  private:
    void applySubscription(QString id, QByteArray source, bool refresh, bool automatic);
    void refreshSubscription(const QString &id, bool automatic);
    void updateDueSubscription();
    void finishSubscription(const QString &message, bool success, bool automatic, const QString &outcome = {});
    void showSubscriptionStatus(const QString &id, SubscriptionStatus status);
    void completeSubscriptionRecovery(const QString &error = {});
    void reloadSubscriptionConfig(const QByteArray &yaml, std::function<void(int, QString)> complete);
    void recoverSubscriptionConfig(quint64 epoch, const QByteArray &previous, QString error,
                                   bool automatic, bool reloadUncertain);
    QTimer subscriptionTimer;
    QHash<QString, qint64> subscriptionRetryAt;
    QHash<QString, SubscriptionStatus> subscriptionStatuses;
    QString subscriptionOperationId;
    struct SubscriptionRecovery {
        QString id, error;
        bool starting = false;
    };
    std::optional<SubscriptionRecovery> subscriptionRecovery;
    bool updatingSubscription = false;
    void prepareInstalledCore(quint64 epoch);
    void beginBundleInstall(bool replaceExisting, std::optional<quint64> startEpoch);
    void prepareCoreArchive(QString name, QString digest, QByteArray bytes, QString localArchive,
                            bool replaceExisting, std::optional<quint64> startEpoch);
    void finishCoreOperation(QString status, QString error = {});
    void setCoreStatus(const QString &status);
    QString pendingCorePath() const;
    Http coreDownloads;
    int updateProxyPort = 0;
    bool applyingPending = false;
    void launchPrepared();
    void fail(const QString &message);
    void installDownloadedCore(const QString &url, const QString &digest, const QString &name);
    void downloadCoreFromReleasePage(const QString &apiError);
    QString coreOutput;
    bool wantRunning = false;
    bool enableSystemProxyOnConnect = false;
    int healthFailures = 0;
    quint64 generation = 0;
    quint64 nodeListRevision = 0;
    bool probePending = false;
    bool nodesLoaded = false, nodeRequestPending = false;
    bool trafficRequestPending = false;
    int nodeFailures = 0;
    QElapsedTimer lastSwitch;
    void tryBackup(QStringList candidates, int index, QString group, QString current, quint64 epoch);
};
} // namespace hexagon
