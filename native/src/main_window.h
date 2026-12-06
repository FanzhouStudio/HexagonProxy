#pragma once
#include "accounts.h"
#include "proxy.h"
#include <QtWidgets>
namespace hexagon {
class CardPager;
class TrafficPlot : public QWidget {
  public:
    using QWidget::QWidget;
    QList<double> values;
    QColor accent;
    void push(double value) {
        values.append(value);
        while (values.size() > 90)
            values.removeFirst();
        update();
    }

  protected:
    void paintEvent(QPaintEvent *) override;
};
class MainWindow : public QMainWindow {
    Q_OBJECT
  public:
    MainWindow(Storage &storage, bool testMode = false);
    ~MainWindow() override;
    Storage &store;
    ProxyService proxy;
    AccountsService accounts;
    void applyTheme();
    void showPage(int index);
    void appendLog(const QString &text);
    void requestClose(bool exit);

  protected:
    void closeEvent(QCloseEvent *event) override;
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;

  private:
    QWidget *shell = nullptr, *pet = nullptr;
    QListWidget *navigation = nullptr;
    QStackedWidget *pages = nullptr;
    QWidget *antigravityPage = nullptr;
    QLabel *title = nullptr, *statusPill = nullptr, *notification = nullptr;
    QStackedWidget *titleContent = nullptr;
    QTimer notificationTimer;
    QLabel *activeSubscription = nullptr, *dashboardStatus = nullptr;
    QButtonGroup *modeButtons = nullptr;
    QPlainTextEdit *logView = nullptr, *terminalOutput = nullptr;
    QTextEdit *terminalInput = nullptr;
    QProcess terminalProcess;
    QTimer terminalFlush, fontDebounce;
    QByteArray terminalBuffer;
    QLineEdit *terminalDirectory = nullptr;
    QComboBox *shellChoice = nullptr, *presetChoice = nullptr;
    QPushButton *connectButton = nullptr, *terminalRun = nullptr, *terminalStop = nullptr;
    QLabel *speedLabel = nullptr, *uploadLabel = nullptr, *totalLabel = nullptr, *connectionLabel = nullptr;
    TrafficPlot *plot = nullptr;
    qint64 lastDownload = -1, lastUpload = -1;
    QElapsedTimer trafficTime;
    QTreeWidget *routingTree = nullptr;
    CardPager *nodeCards = nullptr, *subscriptionCards = nullptr, *codexCards = nullptr,
              *antigravityCards = nullptr;
    QLabel *currentNode = nullptr;
    QPushButton *batchTest = nullptr, *refreshNodeButton = nullptr;
    bool manualNodeRefresh = false;
    quint64 nodeTestGeneration = 0;
    QQueue<QPair<QString, QString>> pendingTests;
    QSet<QPair<QString, QString>> scheduledTests;
    QHash<QString, QHash<QString, QString>> nodeDelays;
    struct NodeCard {
        QFrame *frame;
        QLabel *delay;
        QPushButton *test, *backup, *select;
    };
    QHash<QString, NodeCard> nodeCardViews;
    int runningTests = 0;
    void runNodeTests();
    void queueNodeTest(const QString &group, const QString &node);
    void updateNodeTest(const QString &group, const QString &node, const QString &status);
    QLineEdit *nodeFilter = nullptr;
    QComboBox *groupChoice = nullptr;
    QLineEdit *subscriptionName = nullptr, *subscriptionSource = nullptr, *codexName = nullptr,
              *antigravityName = nullptr, *antigravityExe = nullptr;
    QTreeWidget *quotaTree = nullptr;
    QLabel *accountBusyStatus = nullptr, *proxyMessage = nullptr, *codexStatus = nullptr;
    QList<QWidget *> accountActionRows;
    QDialog *quotaDialog = nullptr;
    QLabel *quotaMessage = nullptr;
    QSlider *fontSlider = nullptr;
    QLabel *fontLabel = nullptr;
    QComboBox *themes = nullptr, *closeChoice = nullptr;
    QSpinBox *mixedSpin = nullptr, *controllerSpin = nullptr;
    QCheckBox *systemCheck = nullptr, *tunCheck = nullptr, *petCheck = nullptr, *startupCheck = nullptr;
    QLabel *coreStatus = nullptr;
    QPushButton *bundledCoreButton = nullptr, *updateCoreButton = nullptr, *restartCoreButton = nullptr;
    QSystemTrayIcon tray;
    bool quitting = false, testMode = false, backendsStopping = false, terminalStopPending = false;
    QJsonObject theme;
    QList<QJsonObject> themeCatalog;
    QJsonObject codexViewKey, antiViewKey;
    QHash<QString, QLabel *> usageStatus;
    struct SubscriptionCard {
        QLabel *status, *reason, *schedule;
        QPushButton *details;
        QJsonObject item;
    };
    QHash<QString, SubscriptionCard> subscriptionCardViews;
    QString codexCurrentName;
    bool nodesConnected = false;
    QJsonObject nodeViewKey;
    bool antigravityInspected = false;
    QString selectedQuota;
    QWidget *card(QVBoxLayout *parent, const QString &heading, QVBoxLayout **layout);
    QPushButton *button(QLayout *layout, const QString &text, std::function<void()> callback,
                        bool primary = false);
    void buildDashboard();
    void buildNodes();
    void buildSubscriptions();
    void buildRouting();
    void buildTerminal();
    void buildTools();
    void buildCodex(QVBoxLayout *layout);
    void buildAntigravity(QVBoxLayout *layout);
    void buildSettings();
    void addTcpSettings(QLayout *row);
    void releasePort(int port);
    void refreshProxy();
    void refreshNodes();
    void refreshSubscriptions();
    void updateSubscriptionCard(const QString &id);
    void refreshRouting();
    void refreshAccounts();
    void inspectAntigravityIfVisible();
    void refreshQuotas();
    void refreshPresets();
    void runTerminal();
    void stopTerminal();
    void createPet();
    void fitNavigation();
    void resizeEvent(QResizeEvent *event) override;
    void updateTraffic(QJsonObject state);
    QString selectedId(QTreeWidget *tree) const;
    void showMessage(const QString &text, bool ok = false);
    void updateNotificationText();
    void saveSettings();
    bool confirm(const QString &title, const QString &text);
};
} // namespace hexagon
