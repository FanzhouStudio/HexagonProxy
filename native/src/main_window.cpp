#include "main_window.h"
#include "desktop_pet.h"
#include "layouts.h"
#include "packaged_startup.h"
#include <QSvgRenderer>
#include <QTcpServer>
#include <windows.h>
#include <windowsx.h>
namespace hexagon {
constexpr int toolsPageIndex = 5;
constexpr int settingsPageIndex = 6;

static QColor color(QString v) {
    if (v.size() == 9)
        v = "#" + v.right(2) + v.mid(1, 6);
    return QColor(v);
}
static QString cssColor(QColor c) {
    return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}
static QIcon railIcon(int kind, QColor color) {
    QPixmap pixmap(48, 48);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (kind == 0) {
        QPainterPath path;
        path.moveTo(3, 11);
        path.lineTo(12, 3);
        path.lineTo(21, 11);
        path.moveTo(5, 10);
        path.lineTo(5, 21);
        path.lineTo(10, 21);
        path.lineTo(10, 15);
        path.lineTo(15, 15);
        path.lineTo(15, 21);
        path.lineTo(19, 21);
        path.lineTo(19, 10);
        p.drawPath(path);
    } else if (kind == 1) {
        p.drawLine(6, 8, 18, 8);
        p.drawLine(6, 8, 12, 19);
        p.drawLine(18, 8, 12, 19);
        for (auto point : {QPoint(6, 8), QPoint(18, 8), QPoint(12, 19)})
            p.drawEllipse(point, 3, 3);
    } else if (kind == 4) {
        p.drawRoundedRect(QRectF(2, 4, 20, 16), 2, 2);
        p.drawLine(6, 9, 9, 12);
        p.drawLine(9, 12, 6, 15);
        p.drawLine(12, 15, 17, 15);
    } else if (kind == toolsPageIndex) {
        p.drawRoundedRect(QRectF(3, 8, 18, 13), 2, 2);
        p.drawRoundedRect(QRectF(8, 4, 8, 4), 1.5, 1.5);
        p.drawLine(3, 13, 21, 13);
        p.drawLine(12, 12, 12, 15);
    } else {
        p.drawEllipse(QPointF(12, 12), 6, 6);
        p.drawEllipse(QPointF(12, 12), 2, 2);
        for (int i = 0; i < 8; ++i) {
            p.save();
            p.translate(12, 12);
            p.rotate(i * 45);
            p.drawLine(0, 7, 0, 10);
            p.restore();
        }
    }
    return QIcon(pixmap);
}
static QString bytesText(double value) {
    static QStringList units = {"B", "KB", "MB", "GB", "TB"};
    int unit = 0;
    while (value >= 1024 && unit < 4) {
        value /= 1024;
        ++unit;
    }
    return QString::number(value, 'f', unit ? 1 : 0) + " " + units[unit];
}
static QLabel *label(const QString &text, QWidget *parent = nullptr) {
    auto l = new QLabel(text, parent);
    l->setWordWrap(true);
    l->setTextFormat(Qt::PlainText);
    l->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    return l;
}
static QWidget *actionRow(QVBoxLayout *layout, ActionLayout **row) {
    auto w = new QWidget;
    *row = new ActionLayout(w);
    (*row)->setContentsMargins(0, 0, 0, 0);
    (*row)->setSpacing(8);
    layout->addWidget(w);
    return w;
}
static QTreeWidget *tree(const QStringList &headers, QVBoxLayout *layout) {
    auto t = new PagedTree;
    auto group = new QWidget;
    auto column = new QVBoxLayout(group);
    column->setContentsMargins(0, 0, 0, 0);
    column->addWidget(t, 1);
    auto footer = new QHBoxLayout;
    column->addLayout(footer);
    t->previous = new FeedbackButton("上一页");
    t->next = new FeedbackButton("下一页");
    t->counter = new QLabel;
    footer->addWidget(t->previous);
    footer->addWidget(t->counter, 1, Qt::AlignCenter);
    footer->addWidget(t->next);
    QObject::connect(t->previous, &QPushButton::clicked, t, [t] {
        --t->page;
        t->paginate();
    });
    QObject::connect(t->next, &QPushButton::clicked, t, [t] {
        ++t->page;
        t->paginate();
    });
    t->setHeaderLabels(headers);
    t->setRootIsDecorated(false);
    t->setAlternatingRowColors(true);
    t->setUniformRowHeights(true);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->header()->setSectionResizeMode(QHeaderView::Stretch);
    t->setTextElideMode(Qt::ElideRight);
    t->header()->setStretchLastSection(true);
    t->setMinimumHeight(100);
    layout->addWidget(group, 1);
    return t;
}
static void updateRows(QTreeWidget *view, const QList<QPair<QString, QStringList>> &rows) {
    const auto selected =
        view->currentItem() ? view->currentItem()->data(0, Qt::UserRole).toString() : QString();
    QSignalBlocker blocker(view);
    QHash<QString, QTreeWidgetItem *> existing;
    for (int i = 0; i < view->topLevelItemCount(); ++i) {
        auto item = view->topLevelItem(i);
        existing[item->data(0, Qt::UserRole).toString()] = item;
    }
    QSet<QString> keep;
    for (const auto &row : rows) {
        keep.insert(row.first);
        auto item = existing.value(row.first);
        if (!item) {
            item = new QTreeWidgetItem(view);
            item->setData(0, Qt::UserRole, row.first);
        }
        for (int col = 0; col < row.second.size(); ++col)
            if (item->text(col) != row.second[col])
                item->setText(col, row.second[col]);
        if (row.first == selected)
            view->setCurrentItem(item);
    }
    for (auto it = existing.begin(); it != existing.end(); ++it)
        if (!keep.contains(it.key()))
            delete it.value();
    if (auto paged = dynamic_cast<PagedTree *>(view))
        paged->paginate();
}

class TitleBar : public QFrame {
  public:
    using QFrame::QFrame;

  protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton && window()->windowHandle())
            window()->windowHandle()->startSystemMove();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) {
            if (window()->isMaximized())
                window()->showNormal();
            else
                window()->showMaximized();
        }
    }
};
void TrafficPlot::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF r = rect().adjusted(14, 12, -14, -20);
    p.setPen(QPen(palette().color(QPalette::Mid), 1));
    for (int i = 1; i < 4; ++i)
        p.drawLine(r.left(), r.top() + r.height() * i / 4, r.right(), r.top() + r.height() * i / 4);
    if (values.size() < 2)
        return;
    double max = std::max(1024.0, *std::max_element(values.begin(), values.end()));
    QPainterPath line;
    for (int i = 0; i < values.size(); ++i) {
        QPointF point(r.left() + r.width() * i / std::max(89, int(values.size() - 1)),
                      r.bottom() - r.height() * values[i] / max);
        if (i == 0)
            line.moveTo(point);
        else
            line.lineTo(point);
    }
    auto area = line;
    area.lineTo(line.currentPosition().x(), r.bottom());
    area.lineTo(r.left(), r.bottom());
    area.closeSubpath();
    QColor fill = accent;
    fill.setAlpha(35);
    p.fillPath(area, fill);
    p.setPen(QPen(accent, 2));
    p.drawPath(line);
}
MainWindow::MainWindow(Storage &s, bool testing)
    : store(s), proxy(s, this), accounts(s, this), terminalProcess(this), terminalFlush(this),
      fontDebounce(this), tray(this), testMode(testing) {
    setObjectName("HexagonProxyMainWindow");
    setWindowTitle("HexagonProxy " + QCoreApplication::applicationVersion());
    setWindowIcon(QIcon(":/brand/app_icon.png"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    const auto available = screen()->availableGeometry();
    setMinimumSize(qMin(900, available.width()), qMin(500, available.height()));
    resize(qMin(1536, available.width()), qMin(864, available.height()));
    move(available.center() - rect().center());
    shell = new QWidget;
    shell->setObjectName("shell");
    setCentralWidget(shell);
    auto root = new QHBoxLayout(shell);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto rail = new QFrame;
    rail->setObjectName("rail");
    rail->setFixedWidth(52);
    auto railLayout = new QVBoxLayout(rail);
    railLayout->setContentsMargins(8, 20, 8, 16);
    root->addWidget(rail);
    for (int target : {0, 1, 4, toolsPageIndex}) {
        auto b = new FeedbackButton;
        b->setFixedSize(36, 40);
        b->setObjectName("railButton");
        b->setProperty("railTarget", target);
        b->setIconSize(QSize(22, 22));
        connect(b, &QPushButton::clicked, this, [this, target] { navigation->setCurrentRow(target); });
        railLayout->addWidget(b);
    }
    railLayout->addStretch();
    auto settingsShortcut = button(railLayout, "", [this] { navigation->setCurrentRow(settingsPageIndex); });
    settingsShortcut->setObjectName("railButton");
    settingsShortcut->setProperty("railTarget", settingsPageIndex);
    settingsShortcut->setIconSize(QSize(22, 22));
    auto side = new QFrame;
    side->setObjectName("sidebar");
    side->setFixedWidth(220);
    auto sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(14, 22, 14, 14);
    auto brand = new QHBoxLayout;
    auto mascot = new QLabel;
    mascot->setPixmap(QIcon(":/brand/ui/axolotl_mark.svg").pixmap(32, 32));
    brand->addWidget(mascot);
    auto brandName = new QLabel("HexagonProxy");
    brandName->setObjectName("brandName");
    brandName->setFont(QFont("Microsoft YaHei UI", 12));
    brand->addWidget(brandName);
    sideLayout->addLayout(brand);
    sideLayout->addSpacing(12);
    auto workspaceCaption = label("工作台");
    workspaceCaption->setFont(QFont("Microsoft YaHei UI", 12));
    sideLayout->addWidget(workspaceCaption);
    navigation = new QListWidget;
    navigation->setObjectName("navigation");
    navigation->setFrameShape(QFrame::NoFrame);
    navigation->addItems({"总览", "节点", "订阅", "分流", "终端", "工具", "设置"});
    sideLayout->addWidget(navigation, 1);
    auto powered = label("Mihomo powered");
    powered->setFont(QFont("Microsoft YaHei UI", 10));
    sideLayout->addWidget(powered);
    root->addWidget(side);
    auto content = new QWidget;
    auto contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(20, 12, 20, 14);
    contentLayout->setSpacing(12);
    root->addWidget(content, 1);
    auto top = new TitleBar;
    auto topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(0, 0, 0, 0);
    title = new QLabel("网络总览");
    title->setObjectName("pageTitle");
    title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    title->setMinimumWidth(60);
    title->setAttribute(Qt::WA_TransparentForMouseEvents);
    titleContent = new QStackedWidget;
    titleContent->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    titleContent->addWidget(title);
    topLayout->addWidget(titleContent, 1);
    statusPill = new QLabel("●  代理未连接");
    statusPill->setObjectName("statusPill");
    statusPill->setFixedWidth(160);
    topLayout->addWidget(statusPill);
    auto windowAction = [&](const QString &text, const QString &name, auto callback) {
        auto control = new FeedbackButton(text);
        control->setObjectName(name);
        control->setCursor(Qt::PointingHandCursor);
        connect(control, &QPushButton::clicked, this, callback);
        topLayout->addWidget(control);
    };
    windowAction("最小化", "minimizeButton", [this] { showMinimized(); });
    windowAction("关闭", "closeButton", [this] { requestClose(false); });
    windowAction("退出", "exitButton", [this] { requestClose(true); });
    contentLayout->addWidget(top);
    notification = label("");
    notification->setObjectName("notification");
    notification->setTextFormat(Qt::RichText);
    notification->setWordWrap(false);
    notification->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    connect(notification, &QLabel::linkActivated, this, [this] {
        QMessageBox box(this);
        box.setWindowTitle("操作详情");
        box.setText("完整操作信息");
        box.setDetailedText(notification->property("details").toString());
        box.exec();
    });
    titleContent->addWidget(notification);
    notificationTimer.setSingleShot(true);
    notificationTimer.setInterval(3000);
    notificationTimer.setTimerType(Qt::PreciseTimer);
    connect(&notificationTimer, &QTimer::timeout, titleContent, [this] { titleContent->setCurrentWidget(title); });
    pages = new QStackedWidget;
    pages->setObjectName("pages");
    contentLayout->addWidget(pages, 1);
    buildDashboard();
    buildNodes();
    buildSubscriptions();
    buildRouting();
    buildTerminal();
    buildTools();
    buildSettings();
    connect(navigation, &QListWidget::currentRowChanged, this, &MainWindow::showPage);
    connect(&proxy, &ProxyService::changed, this, &MainWindow::refreshProxy);
    connect(&proxy, &ProxyService::nodesChanged, this, &MainWindow::refreshNodes);
    connect(&proxy, &ProxyService::subscriptionsChanged, this, &MainWindow::refreshSubscriptions);
    connect(&proxy, &ProxyService::subscriptionStatusChanged, this, &MainWindow::updateSubscriptionCard);
    connect(&proxy, &ProxyService::subscriptionApplied, this, [this](const QString &message) { showMessage(message, true); });
    connect(&proxy, &ProxyService::logged, this, &MainWindow::appendLog);
    connect(&proxy, &ProxyService::errorOccurred, this, [this](QString text) { showMessage(text); });
    connect(&proxy, &ProxyService::trafficChanged, this, &MainWindow::updateTraffic);
    connect(&accounts, &AccountsService::changed, this, &MainWindow::refreshAccounts);
    connect(&accounts, &AccountsService::message, this, &MainWindow::showMessage);
    connect(&accounts, &AccountsService::logged, this, &MainWindow::appendLog);
    fontDebounce.setSingleShot(true);
    fontDebounce.setInterval(100);
    connect(&fontDebounce, &QTimer::timeout, this, [this] {
        store.settings["font_percent"] = fontSlider->value();
        saveSettings();
        applyTheme();
    });
    auto menu = new QMenu(this);
    menu->addAction("打开 HexagonProxy", this, [this] {
        showNormal();
        raise();
        activateWindow();
    });
    menu->addAction("连接 / 断开代理", this, [this] {
        if (proxy.connected)
            proxy.stop();
        else
            proxy.start(true);
    });
    menu->addSeparator();
    menu->addAction("退出", this, [this] { requestClose(true); });
    tray.setContextMenu(menu);
    tray.setIcon(windowIcon());
    tray.setToolTip("HexagonProxy");
    connect(&tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            showNormal();
            raise();
            activateWindow();
        }
    });
    if (!testMode)
        tray.show();
    createPet();
    applyTheme();
    refreshProxy();
    refreshSubscriptions();
    refreshRouting();
    refreshAccounts();
    navigation->setCurrentRow(0);
    appendLog("HexagonProxy C++ 客户端已就绪");
    if (!accounts.error.isEmpty())
        showMessage(accounts.error);
    if (!testMode) {
        auto intro = new QFrame(shell);
        intro->setProperty("surface", true);
        intro->setAttribute(Qt::WA_TransparentForMouseEvents);
        intro->setFixedSize(260, 170);
        intro->move((width() - 260) / 2, (height() - 170) / 2);
        auto column = new QVBoxLayout(intro);
        auto mark = new QLabel;
        mark->setAlignment(Qt::AlignCenter);
        mark->setPixmap(QIcon(":/brand/ui/axolotl_mark.svg").pixmap(84, 84));
        column->addWidget(mark);
        auto caption = label("HexagonProxy");
        caption->setAlignment(Qt::AlignCenter);
        column->addWidget(caption);
        intro->show();
        intro->raise();
        QTimer::singleShot(180, intro, [intro] {
            auto effect = new QGraphicsOpacityEffect(intro);
            intro->setGraphicsEffect(effect);
            auto fade = new QPropertyAnimation(effect, "opacity", intro);
            fade->setDuration(300);
            fade->setStartValue(1.0);
            fade->setEndValue(0.0);
            QObject::connect(fade, &QPropertyAnimation::finished, intro, &QObject::deleteLater);
            fade->start();
        });
    }
}
static QVBoxLayout *addPage(QStackedWidget *stack) {
    auto w = new QWidget;
    auto layout = new QVBoxLayout(w);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    stack->addWidget(w);
    return layout;
}
QWidget *MainWindow::card(QVBoxLayout *parent, const QString &heading, QVBoxLayout **layout) {
    auto frame = new QFrame;
    frame->setProperty("surface", true);
    *layout = new QVBoxLayout(frame);
    (*layout)->setContentsMargins(16, 12, 16, 14);
    (*layout)->setSpacing(10);
    if (!heading.isEmpty()) {
        auto h = label(heading);
        h->setObjectName("sectionTitle");
        (*layout)->addWidget(h);
    }
    parent->addWidget(frame);
    return frame;
}
QPushButton *MainWindow::button(QLayout *layout, const QString &text, std::function<void()> cb,
                                bool primary) {
    auto b = new FeedbackButton(text);
    b->setCursor(Qt::PointingHandCursor);
    if (primary)
        b->setProperty("primary", true);
    connect(b, &QPushButton::clicked, this, std::move(cb));
    layout->addWidget(b);
    return b;
}
void MainWindow::showMessage(const QString &text, bool ok) {
    if (text.isEmpty()) {
        notificationTimer.stop();
        titleContent->setCurrentWidget(title);
        return;
    }
    notification->setProperty("details", text);
    notification->setToolTip(text);
    if (!notification->property("success").isValid() || notification->property("success").toBool() != ok) {
        notification->setProperty("success", ok);
        notification->style()->unpolish(notification);
        notification->style()->polish(notification);
    }
    titleContent->setCurrentWidget(notification);
    updateNotificationText();
    notificationTimer.start();
}
void MainWindow::updateNotificationText() {
    const auto summary = notification->property("details").toString().section('\n', 0, 0);
    const auto metrics = notification->fontMetrics();
    const int available = notification->width() - 16 - metrics.horizontalAdvance(" 查看详情");
    const auto text = metrics.elidedText(summary, Qt::ElideRight, qMax(0, available));
    const auto html = text.toHtmlEscaped() + " <a href='details'>查看详情</a>";
    if (notification->text() != html)
        notification->setText(html);
}
void MainWindow::appendLog(const QString &text) {
    if (logView)
        logView->appendPlainText(QDateTime::currentDateTime().toString("HH:mm:ss  ") + text);
}
bool MainWindow::confirm(const QString &heading, const QString &text) {
    return QMessageBox::question(this, heading, text, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) ==
           QMessageBox::Yes;
}
void MainWindow::saveSettings() {
    QString e;
    if (!store.saveSettings(&e))
        showMessage("设置保存失败：" + e);
}
QString MainWindow::selectedId(QTreeWidget *view) const {
    return view->currentItem() ? view->currentItem()->data(0, Qt::UserRole).toString() : QString();
}
void MainWindow::showPage(int i) {
    if (i < 0 || i >= pages->count())
        return;
    pages->setCurrentIndex(i);
    const QStringList names = {"网络总览", "节点路线", "订阅管理", "应用分流", "内置终端", "工具", "偏好设置"};
    title->setText(names[i]);
    if (i == 1) {
        refreshNodes();
        proxy.refreshNodeList();
    }
    inspectAntigravityIfVisible();
}
void MainWindow::inspectAntigravityIfVisible() {
    if (testMode || !antigravityPage->isVisibleTo(pages) || accounts.busy || antigravityInspected ||
        !accounts.error.isEmpty())
        return;
    antigravityInspected = true;
    QTimer::singleShot(0, this, [this] {
        if (antigravityPage->isVisibleTo(pages) && !accounts.busy)
            accounts.antigravityProxyAction("inspect");
        else
            antigravityInspected = false;
    });
}

void MainWindow::buildDashboard() {
    auto layout = addPage(pages);
    auto panels = new AdaptivePanels(830, 2);
    panels->setObjectName("dashboardPanels");
    layout->addWidget(panels, 1);
    auto overview = panels->addPanel("连接与流量");
    auto sidebar = panels->addPanel("运行记录");
    panels->setColumnStretch(0, 2);
    QVBoxLayout *section;
    card(overview, "", &section);
    auto connection = new QHBoxLayout;
    section->addLayout(connection);
    auto caption = label("网络连接");
    caption->setObjectName("sectionTitle");
    connection->addWidget(caption, 1);
    connectButton = button(connection, "一键连接", [this] {
        if (proxy.connected || proxy.busy)
            proxy.stop();
        else
            proxy.start(true);
    });
    connectButton->setCheckable(true);
    connectButton->setLayoutDirection(Qt::RightToLeft);
    connectButton->setIconSize(QSize(28, 16));
    connectButton->setObjectName("connectToggle");
    ActionLayout *row;
    actionRow(section, &row);
    row->addWidget(label("代理模式"));
    modeButtons = new QButtonGroup(this);
    const QList<QPair<QString, QString>> entries{{"规则", "rule"}, {"全局", "global"}, {"直连", "direct"}};
    for (const auto &entry : entries) {
        auto mode = button(row, entry.first, [this, value = entry.second] { proxy.setMode(value); });
        mode->setCheckable(true);
        mode->setProperty("proxyMode", entry.second);
        modeButtons->addButton(mode);
    }

    auto stats = new QHBoxLayout;
    stats->setSpacing(8);
    overview->addLayout(stats);
    auto stat = [&](const QString &heading) {
        auto tile = new QFrame;
        tile->setProperty("surface", true);
        auto column = new QVBoxLayout(tile);
        column->setContentsMargins(10, 7, 10, 7);
        column->setSpacing(3);
        column->addWidget(label(heading));
        auto value = label("—");
        value->setObjectName("statValue");
        column->addWidget(value);
        stats->addWidget(tile, 1);
        return value;
    };
    speedLabel = stat("↓ 下载");
    uploadLabel = stat("↑ 上传");
    connectionLabel = stat("连接");
    totalLabel = stat("Σ 流量");
    speedLabel->setText("0 B/s");
    uploadLabel->setText("0 B/s");
    connectionLabel->setText("0");
    totalLabel->setText("0 B");

    auto plotCard = card(overview, "实时流量", &section);
    overview->setStretchFactor(plotCard, 1);
    plot = new TrafficPlot;
    plot->setObjectName("trafficPlot");
    plot->setMinimumHeight(65);
    section->addWidget(plot, 1);

    card(sidebar, "", &section);
    dashboardStatus = label("代理未连接");
    dashboardStatus->setAlignment(Qt::AlignCenter);
    section->addWidget(dashboardStatus);
    auto petMark = new QLabel;
    petMark->setAlignment(Qt::AlignCenter);
    petMark->setPixmap(QIcon(":/brand/ui/axolotl_mark.svg").pixmap(52, 52));
    section->addWidget(petMark);
    activeSubscription = label("");
    activeSubscription->setAlignment(Qt::AlignCenter);
    section->addWidget(activeSubscription);
    auto logCard = card(sidebar, "运行记录", &section);
    sidebar->setStretchFactor(logCard, 1);
    logView = new QPlainTextEdit;
    logView->setObjectName("dashboardLog");
    logView->setReadOnly(true);
    logView->setMaximumBlockCount(1200);
    section->addWidget(logView, 1);
}

void MainWindow::buildNodes() {
    auto layout = addPage(pages);
    QVBoxLayout *controls;
    card(layout, "选择守护路线", &controls);
    ActionLayout *row;
    actionRow(controls, &row);
    currentNode = label("当前节点 · —");
    row->addWidget(currentNode, 1);
    auto guard = new QCheckBox("自动故障切换");
    guard->setChecked(readObject(store.file("node_failover.json")).value("enabled").toBool(true));
    row->addWidget(guard);
    groupChoice = new QComboBox;
    groupChoice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    groupChoice->setMinimumContentsLength(8);
    row->addWidget(groupChoice);
    nodeFilter = new QLineEdit;
    nodeFilter->setPlaceholderText("搜索节点");
    row->addWidget(nodeFilter, 1);
    batchTest = button(row, "全部测速", [this] {
        const auto group = groupChoice->currentText();
        const auto nodes = proxy.proxies.value(group).toObject().value("all").toArray();
        for (const auto &node : nodes)
            queueNodeTest(group, node.toString());
        runNodeTests();
    });
    refreshNodeButton = button(row, "刷新", [this] {
        manualNodeRefresh = true;
        refreshNodeButton->setText("刷新中…");
        refreshNodeButton->setEnabled(false);
        proxy.refreshNodeList();
    });
    connect(&proxy, &ProxyService::nodeListFinished, this, [this](const QString &error) {
        if (!manualNodeRefresh)
            return;
        manualNodeRefresh = false;
        refreshNodeButton->setText("刷新");
        refreshNodeButton->setEnabled(proxy.connected);
        showMessage(error.isEmpty() ? QString("节点列表已刷新") : error, error.isEmpty());
    });
    nodeCards = new CardPager(335, 3);
    nodeCards->setObjectName("nodeCards");
    layout->addWidget(nodeCards, 1);
    connect(guard, &QCheckBox::toggled, this, [this](bool on) {
        auto state = readObject(store.file("node_failover.json"));
        state["enabled"] = on;
        QString error;
        if (!writeObject(store.file("node_failover.json"), state, &error))
            showMessage(error);
    });
    connect(groupChoice, &QComboBox::currentTextChanged, this, &MainWindow::refreshNodes);
    nodeFilter->setObjectName("nodeFilter");
    connect(nodeFilter, &QLineEdit::textChanged, nodeCards, &CardPager::setFilterText);
    refreshNodes();
}
void MainWindow::updateNodeTest(const QString &group, const QString &node, const QString &status) {
    nodeDelays[group][node] = status;
    if (groupChoice->currentText() != group)
        return;
    auto card = nodeCardViews.constFind(node);
    if (card != nodeCardViews.cend()) {
        card->test->setEnabled(proxy.connected && !scheduledTests.contains({group, node}));
        if (card->delay->text() != status) {
            card->delay->setText(status);
            nodeCards->invalidateCardSize(card->frame);
        }
    }
}
void MainWindow::queueNodeTest(const QString &group, const QString &node) {
    const QPair key{group, node};
    if (!proxy.connected || scheduledTests.contains(key))
        return;
    scheduledTests.insert(key);
    pendingTests.enqueue(key);
    updateNodeTest(group, node, "排队中…");
}
void MainWindow::runNodeTests() {
    while (proxy.connected && runningTests < 4 && !pendingTests.isEmpty()) {
        const auto [group, node] = pendingTests.dequeue();
        ++runningTests;
        updateNodeTest(group, node, "测速中…");
        proxy.testNode(node, [this, group, node, epoch = nodeTestGeneration](QJsonObject response) {
            if (epoch != nodeTestGeneration)
                return;
            --runningTests;
            scheduledTests.remove({group, node});
            const auto delay = response.value("delay").toInt();
            updateNodeTest(group, node, delay > 0 ? QString::number(delay) + " ms" : "不可达");
            runNodeTests();
        });
    }
    batchTest->setText(scheduledTests.isEmpty() ? "全部测速" : QString("测速中 · 剩余 %1").arg(scheduledTests.size()));
    batchTest->setEnabled(proxy.connected && !nodeCardViews.isEmpty() && scheduledTests.isEmpty());
}
void MainWindow::refreshNodes() {
    if (pages->currentIndex() != 1)
        return;
    QSignalBlocker block(groupChoice);
    const auto previous = groupChoice->currentText();
    QStringList groups;
    for (auto it = proxy.proxies.begin(); it != proxy.proxies.end(); ++it)
        if (it.value().toObject().value("all").isArray())
            groups << it.key();
    QStringList shown;
    for (int i = 0; i < groupChoice->count(); ++i)
        shown << groupChoice->itemText(i);
    if (groups != shown) {
        groupChoice->clear();
        groupChoice->addItems(groups);
        const auto preferred = groupChoice->findText(previous);
        groupChoice->setCurrentIndex(preferred >= 0 ? preferred : qMax(0, groupChoice->findText("六角选择")));
    }
    const auto groupName = groupChoice->currentText();
    const auto group = proxy.proxies.value(groupName).toObject();
    const auto selected = group.value("now").toString();
    currentNode->setText("当前节点 · " + (selected.isEmpty() ? "—" : selected));
    currentNode->setToolTip(selected);
    batchTest->setEnabled(proxy.connected && group.value("all").toArray().size() > 0 && runningTests == 0 &&
                          pendingTests.isEmpty());
    QSet<QString> backups;
    for (auto value : readObject(store.file("node_failover.json")).value("backups").toArray()) {
        const auto backup = value.toObject();
        if (backup.value("group") == groupName)
            backups.insert(backup.value("node").toString());
    }
    const auto nodes = group.value("all").toArray();
    const QJsonObject viewKey{{"group", groupName}, {"nodes", nodes}};
    const auto delays = nodeDelays.value(groupName);
    auto delayText = [&](const QString &name) -> QString {
        if (const auto cached = delays.constFind(name); cached != delays.cend())
            return *cached;
        const auto history = proxy.proxies.value(name).toObject().value("history").toArray();
        const auto last = history.isEmpty() ? 0 : history.last().toObject().value("delay").toInt();
        return last > 0 ? QString::number(last) + " ms" : QString("未测速");
    };
    if (nodeViewKey == viewKey) {
        auto updateText = [this](QWidget *frame, auto widget, const QString &text) {
            if (widget->text() != text) {
                widget->setText(text);
                nodeCards->invalidateCardSize(frame);
            }
        };
        for (auto it = nodeCardViews.cbegin(); it != nodeCardViews.cend(); ++it) {
            const auto &card = it.value();
            const bool active = it.key() == selected;
            if (card.frame->property("selectedCard").toBool() != active) {
                card.frame->setProperty("selectedCard", active);
                card.frame->style()->unpolish(card.frame);
                card.frame->style()->polish(card.frame);
                card.frame->update();
            }
            updateText(card.frame, card.delay, delayText(it.key()));
            updateText(card.frame, card.backup, backups.contains(it.key()) ? "★ 备选" : "☆ 备选");
            updateText(card.frame, card.select, active ? "已选" : "选择");
            card.test->setEnabled(proxy.connected && !scheduledTests.contains({groupName, it.key()}));
            card.select->setEnabled(proxy.connected && !active);
        }
        nodeCards->setEmptyMessage(proxy.connected ? "没有匹配的节点" : "连接代理后显示当前订阅的节点");
        return;
    }
    nodeViewKey = viewKey;
    QList<QWidget *> cards;
    nodeCardViews.clear();
    for (auto value : nodes) {
        const auto name = value.toString();
        auto frame = new QFrame;
        frame->setProperty("searchText", name);
        frame->setProperty("surface", true);
        frame->setProperty("selectedCard", selected == name);
        auto layout = new QVBoxLayout(frame);
        layout->setContentsMargins(14, 10, 14, 10);
        layout->setSpacing(6);
        auto nodeName = label(name);
        nodeName->setToolTip(name);
        layout->addWidget(nodeName);
        ActionLayout *row;
        actionRow(layout, &row);
        auto delay = label(delayText(name));
        delay->setObjectName("statValue");
        row->addWidget(delay, 1);
        auto test = button(row, "测", [this, groupName, name] {
            queueNodeTest(groupName, name);
            runNodeTests();
        });
        test->setEnabled(proxy.connected && !scheduledTests.contains({groupName, name}));
        auto backup = button(row, backups.contains(name) ? "★ 备选" : "☆ 备选",
                             [this, groupName, name] { proxy.toggleBackup(groupName, name); });
        auto select = button(row, selected == name ? "已选" : "选择", [this, groupName, name] {
            proxy.selectNode(groupName, name);
        });
        select->setEnabled(proxy.connected && selected != name);
        nodeCardViews.insert(name, {frame, delay, test, backup, select});
        cards.append(frame);
    }
    nodeCards->setCards(std::move(cards),
                        proxy.connected ? "没有匹配的节点" : "连接代理后显示当前订阅的节点");
}

void MainWindow::buildSubscriptions() {
    auto layout = addPage(pages);
    auto panels = new AdaptivePanels(850, 1, 620);
    layout->addWidget(panels, 1);
    auto import = panels->addPanel("导入");
    auto saved = panels->addPanel("已导入");
    panels->setRowStretch(1, 1);
    QVBoxLayout *section;
    card(import, "订阅地址", &section);
    subscriptionName = new QLineEdit;
    subscriptionName->setPlaceholderText("订阅名称（可选）");
    section->addWidget(subscriptionName);
    ActionLayout *row;
    actionRow(section, &row);
    subscriptionSource = new QLineEdit;
    subscriptionSource->setPlaceholderText("https://…");
    row->addWidget(subscriptionSource, 1);
    button(
        row, "添加订阅",
        [this] {
            const auto source = subscriptionSource->text().trimmed();
            const QUrl url(source);
            if ((url.scheme() != "http" && url.scheme() != "https") || url.host().isEmpty()) {
                showMessage("请输入有效的 HTTP / HTTPS 订阅地址");
                return;
            }
            proxy.importSubscription(subscriptionName->text(), source);
        },
        true);
    card(import, "V2 分享链接", &section);
    auto links = new QPlainTextEdit;
    links->setPlaceholderText("每行一条分享链接，例如 vless://…");
    links->setFixedHeight(84);
    section->addWidget(links);
    actionRow(section, &row);
    button(row, "导入 V2", [this, links] {
        if (!links->toPlainText().trimmed().isEmpty())
            proxy.importSubscription(subscriptionName->text(), links->toPlainText());
    });
    button(row, "导入本地 YAML", [this] {
        const auto path =
            QFileDialog::getOpenFileName(this, "选择代理配置", {}, "代理配置 (*.yaml *.yml *.txt)");
        if (!path.isEmpty())
            proxy.importSubscription(subscriptionName->text(), path);
    });

    auto listCard = card(saved, "已导入的订阅", &section);
    saved->setStretchFactor(listCard, 1);
    subscriptionCards = new CardPager;
    subscriptionCards->setObjectName("subscriptionCards");
    section->addWidget(subscriptionCards, 1);
}
void MainWindow::refreshSubscriptions() {
    const auto index = proxy.subscriptions();
    subscriptionCardViews.clear();
    QList<QWidget *> cards;
    QString activeName;
    for (const auto &value : index.value("subscriptions").toArray()) {
        const auto entry = value.toObject();
        const auto id = entry.value("id").toString();
        const auto type = entry.value("type").toString();
        const auto name = entry.value("name").toString("订阅");
        const bool active = index.value("active_id") == id;
        if (active)
            activeName = name;
        auto frame = new QFrame;
        frame->setProperty("surface", true);
        frame->setProperty("selectedCard", active);
        auto layout = new QVBoxLayout(frame);
        layout->setContentsMargins(12, 8, 12, 8);
        layout->setSpacing(6);
        layout->addWidget(label(name));
        const auto kind = type == "http" ? "HTTP 订阅" : type == "v2" ? "V2 分享链接" : "本地配置";
        layout->addWidget(label(QString(kind) + (active ? " · 当前使用" : "")));
        const bool remote = !entry.value("url").toString().isEmpty();
        auto status = label("");
        status->setObjectName("subscriptionStatus");
        auto reason = label("");
        reason->setObjectName("subscriptionFailure");
        auto schedule = label("");
        schedule->setObjectName("subscriptionSchedule");
        layout->addWidget(status);
        layout->addWidget(reason);
        layout->addWidget(schedule);
        ActionLayout *row;
        actionRow(layout, &row);
        button(row, active ? "使用中" : "切换", [this, id] {
            proxy.activateSubscription(id);
        })->setEnabled(!active);
        if (remote) {
            button(row, "刷新订阅", [this, id] { proxy.refreshSubscription(id); });
            const int minutes = entry.value("update_interval_minutes").toInt();
            button(row, minutes > 0 ? QString("自动更新 · %1 分钟").arg(minutes) : "自动更新 · 关闭",
                   [this, id, minutes] {
                bool accepted = false;
                const int interval = QInputDialog::getInt(this, "订阅自动更新",
                    "每隔多少分钟刷新这个订阅？输入 0 可关闭。", minutes, 0, 10080, 1, &accepted);
                if (accepted)
                    proxy.setSubscriptionUpdateInterval(id, interval);
            });
        }
        button(row, "删除", [this, id] {
            if (confirm("删除订阅", "删除此订阅入口？"))
                proxy.removeSubscription(id);
        })->setEnabled(!active);
        auto details = button(row, "查看原因", [this, id] {
            const auto feedback = proxy.subscriptionStatus(id);
            QMessageBox dialog(QMessageBox::Information, "订阅操作结果", {}, QMessageBox::Ok, this);
            dialog.setTextFormat(Qt::PlainText);
            dialog.setText(feedback.summary);
            dialog.setDetailedText(feedback.detail);
            dialog.exec();
        });
        subscriptionCardViews.insert(id, {status, reason, schedule, details, entry});
        updateSubscriptionCard(id);
        cards.append(frame);
    }
    activeSubscription->setText(activeName.isEmpty() ? "内置直连配置" : activeName);
    subscriptionCards->setCards(std::move(cards), "还没有导入订阅");
}

void MainWindow::updateSubscriptionCard(const QString &id) {
    auto view = subscriptionCardViews.constFind(id);
    if (view == subscriptionCardViews.cend())
        return;
    const auto feedback = proxy.subscriptionStatus(id);
    view->status->setText(feedback.summary);
    if (view->status->property("failed").toBool() != feedback.failed) {
        view->status->setProperty("failed", feedback.failed);
        view->status->style()->unpolish(view->status);
        view->status->style()->polish(view->status);
    }
    view->status->setVisible(!feedback.summary.isEmpty());
    const auto detail = feedback.detail.trimmed();
    auto reason = detail.section('\n', 0, 0).trimmed();
    if (reason.size() > 140)
        reason = reason.left(137) + "…";
    view->reason->setText(reason);
    view->reason->setVisible(!reason.isEmpty());
    view->details->setVisible(!detail.isEmpty() && detail != reason);
    if (!view->item.value("url").toString().isEmpty()) {
        const auto timeText = [](qint64 seconds) {
            return QDateTime::fromSecsSinceEpoch(seconds).toLocalTime().toString("yyyy-MM-dd HH:mm");
        };
        const auto last = view->item.value("last_success_at").toInteger();
        auto times = QString("上次更新成功 · %1").arg(last > 0 ? timeText(last) : QString("暂无记录"));
        if (view->item.value("update_interval_minutes").toInt() > 0) {
            const auto next = proxy.subscriptionNextUpdate(view->item);
            times += "\n下次计划更新 · " + (next > 0 ? timeText(next) : QString("等待执行"));
        }
        view->schedule->setText(times);
    }
    view->schedule->setVisible(!view->schedule->text().isEmpty());
    subscriptionCards->invalidateCardSize(view->status->parentWidget());
}
void MainWindow::buildRouting() {
    auto layout = addPage(pages);
    ActionLayout *row;
    actionRow(layout, &row);
    button(
        row, "添加应用",
        [this] {
            auto path = QFileDialog::getOpenFileName(this, "选择应用", {}, "Windows 应用 (*.exe)");
            if (path.isEmpty())
                return;
            auto state = readObject(store.file("application_routing.json"));
            auto items = state.value("rules").toArray();
            for (auto a : items)
                if (a.toObject()
                        .value("process_name")
                        .toString()
                        .compare(QFileInfo(path).fileName(), Qt::CaseInsensitive) == 0) {
                    showMessage("此程序已在分流列表中");
                    return;
                }
            items.append(QJsonObject{{"id", randomId()},
                                     {"path", path},
                                     {"display_name", QFileInfo(path).completeBaseName()},
                                     {"process_name", QFileInfo(path).fileName()},
                                     {"target", "proxy"},
                                     {"enabled", true}});
            state["rules"] = items;
            state["enabled"] = true;
            QString e;
            if (!writeObject(store.file("application_routing.json"), state, &e))
                showMessage(e);
            refreshRouting();
        },
        true);
    for (const auto &target : QStringList{"proxy", "direct", "delete"})
        button(row,
               target == "proxy"    ? "走代理"
               : target == "direct" ? "直连"
                                    : "删除",
               [this, target] {
                   auto id = selectedId(routingTree);
                   if (id.isEmpty())
                       return;
                   auto state = readObject(store.file("application_routing.json"));
                   auto items = state.value("rules").toArray();
                   for (qsizetype i = 0; i < items.size(); ++i) {
                       auto r = items[i].toObject();
                       if (r.value("id") != id)
                           continue;
                       if (target == "delete")
                           items.removeAt(i);
                       else {
                           r["target"] = target;
                           items[i] = r;
                       }
                       break;
                   }
                   state["rules"] = items;
                   QString e;
                   if (!writeObject(store.file("application_routing.json"), state, &e))
                       showMessage(e);
                   refreshRouting();
               });
    routingTree = tree({"程序", "进程名", "策略"}, layout);
}
void MainWindow::refreshRouting() {
    QList<QPair<QString, QStringList>> rows;
    for (auto v : readObject(store.file("application_routing.json")).value("rules").toArray()) {
        auto r = v.toObject();
        rows.append({r.value("id").toString(),
                     {r.value("display_name").toString(), r.value("process_name").toString(),
                      r.value("target") == "direct" ? "直连" : "走代理"}});
    }
    updateRows(routingTree, rows);
}
void MainWindow::buildTerminal() {
    auto layout = addPage(pages);
    QVBoxLayout *options, *console, *input;
    card(layout, "", &options);
    ActionLayout *row;
    actionRow(options, &row);
    shellChoice = new QComboBox;
    shellChoice->addItems({"PowerShell", "CMD"});
    row->addWidget(label("运行目录"));
    terminalDirectory = new QLineEdit(
        store.settings.value("terminal_directory").toString(qEnvironmentVariable("USERPROFILE")));
    row->addWidget(terminalDirectory, 1);
    button(row, "选择目录", [this] {
        auto p = QFileDialog::getExistingDirectory(this, "终端工作目录", terminalDirectory->text());
        if (!p.isEmpty()) {
            terminalDirectory->setText(p);
            store.settings["terminal_directory"] = p;
            saveSettings();
        }
    });
    button(row, "重置", [this] {
        terminalDirectory->setText(QDir::homePath());
        store.settings["terminal_directory"] = terminalDirectory->text();
        saveSettings();
    });
    row->addWidget(shellChoice);
    auto outputCard = card(layout, "", &console);
    layout->setStretchFactor(outputCard, 1);
    actionRow(console, &row);
    row->addWidget(label("输出"), 1);
    button(row, "清空", [this] { terminalOutput->clear(); });
    terminalOutput = new QPlainTextEdit;
    terminalOutput->setObjectName("terminalOutput");
    terminalOutput->setReadOnly(true);
    terminalOutput->setMaximumBlockCount(4000);
    terminalOutput->setMinimumHeight(60);
    terminalOutput->setPlainText("Hexagon Terminal 已就绪。");
    console->addWidget(terminalOutput, 1);
    card(layout, "命令输入", &input);
    terminalInput = new QTextEdit;
    terminalInput->setAcceptRichText(false);
    terminalInput->setPlaceholderText("输入命令；进程运行时可向其标准输入发送文本");
    terminalInput->setFixedHeight(70);
    input->addWidget(terminalInput);
    actionRow(input, &row);
    terminalRun = button(row, "运行 / 发送", [this] { runTerminal(); }, true);
    terminalStop = button(row, "停止", [this] { stopTerminal(); });
    button(row, "清空输入", [this] { terminalInput->clear(); });
    actionRow(input, &row);
    presetChoice = new QComboBox;
    row->addWidget(presetChoice, 1);
    button(row, "保存命令", [this] {
        bool ok;
        auto name = QInputDialog::getText(this, "保存常用命令", "命令名称", QLineEdit::Normal, {}, &ok);
        if (!ok || name.trimmed().isEmpty() || terminalInput->toPlainText().trimmed().isEmpty())
            return;
        auto state = readObject(store.file("terminal_command_presets.json"));
        auto items = state.value("presets").toArray();
        items.append(QJsonObject{{"id", randomId()},
                                 {"name", name.trimmed()},
                                 {"shell", shellChoice->currentIndex() == 0 ? "powershell" : "cmd"},
                                 {"command", terminalInput->toPlainText()}});
        state["version"] = 1;
        state["presets"] = items;
        QString e;
        if (!writeObject(store.file("terminal_command_presets.json"), state, &e))
            showMessage(e);
        refreshPresets();
    });
    button(row, "删除预设", [this] {
        auto id = presetChoice->currentData().toString();
        if (id.isEmpty() || !confirm("删除常用命令", "删除此命令预设？"))
            return;
        auto state = readObject(store.file("terminal_command_presets.json"));
        auto items = state.value("presets").toArray();
        for (qsizetype i = 0; i < items.size(); ++i)
            if (items[i].toObject().value("id") == id) {
                items.removeAt(i);
                break;
            }
        state["presets"] = items;
        writeObject(store.file("terminal_command_presets.json"), state);
        refreshPresets();
    });
    connect(presetChoice, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        auto id = presetChoice->itemData(i).toString();
        for (auto p : readObject(store.file("terminal_command_presets.json")).value("presets").toArray()) {
            auto v = p.toObject();
            if (v.value("id") == id) {
                terminalInput->setPlainText(v.value("command").toString());
                shellChoice->setCurrentIndex(v.value("shell") == "cmd" ? 1 : 0);
            }
        }
    });
    hiddenProcess(&terminalProcess);
    auto env = QProcessEnvironment::systemEnvironment();
    env.remove("PSModulePath");
    terminalProcess.setProcessEnvironment(env);
    connect(&terminalProcess, &QProcess::readyReadStandardOutput, this,
            [this] { terminalBuffer += terminalProcess.readAllStandardOutput(); });
    connect(&terminalProcess, &QProcess::readyReadStandardError, this,
            [this] { terminalBuffer += terminalProcess.readAllStandardError(); });
    terminalFlush.setInterval(100);
    connect(&terminalFlush, &QTimer::timeout, this, [this] {
        if (terminalBuffer.isEmpty())
            return;
        QString text = QString::fromUtf8(terminalBuffer);
        terminalBuffer.clear();
        text.remove(QRegularExpression("\\x1b\\[[0-?]*[ -/]*[@-~]"));
        auto cursor = terminalOutput->textCursor();
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(text);
        terminalOutput->setTextCursor(cursor);
    });
    terminalFlush.start();
    connect(&terminalProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        terminalBuffer += "\n[进程退出 " + QByteArray::number(code) + "]\n";
        terminalStop->setEnabled(false);
    });
    connect(&terminalProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            showMessage("终端启动失败：" + terminalProcess.errorString());
    });
    terminalStop->setEnabled(false);
    refreshPresets();
}
void MainWindow::runTerminal() {
    auto text = terminalInput->toPlainText();
    if (text.trimmed().isEmpty())
        return;
    if (terminalProcess.state() != QProcess::NotRunning) {
        terminalProcess.write(text.toUtf8() + "\n");
        return;
    }
    if (!QDir(terminalDirectory->text()).exists()) {
        showMessage("终端工作目录不存在");
        return;
    }
    terminalProcess.setWorkingDirectory(terminalDirectory->text());
    if (shellChoice->currentIndex() == 0)
        terminalProcess.start("powershell.exe",
                              {"-NoLogo", "-NoProfile", "-Command",
                               "[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false);" + text});
    else
        terminalProcess.start("cmd.exe", {"/d", "/s", "/c", "chcp 65001 >nul & " + text});
    terminalStop->setEnabled(true);
}
void MainWindow::stopTerminal() {
    if (terminalProcess.state() == QProcess::NotRunning || terminalStopPending)
        return;
    terminalStopPending = true;
    auto pid = terminalProcess.processId();
    runProcess(
        this, "taskkill.exe", {"/PID", QString::number(pid), "/T", "/F"},
        [this](int, QByteArray, QByteArray) {
            terminalStopPending = false;
            if (quitting)
                QTimer::singleShot(0, this, [this] { close(); });
        },
        10000);
}
void MainWindow::refreshPresets() {
    QSignalBlocker block(presetChoice);
    presetChoice->clear();
    presetChoice->addItem("常用命令", QString());
    for (auto v : readObject(store.file("terminal_command_presets.json")).value("presets").toArray()) {
        auto p = v.toObject();
        presetChoice->addItem(p.value("name").toString(), p.value("id"));
    }
}
void MainWindow::buildTools() {
    auto layout = addPage(pages);
    auto bar = new QFrame;
    bar->setObjectName("toolFilterBar");
    auto row = new QHBoxLayout(bar);
    row->setContentsMargins(3, 3, 3, 3);
    row->setSpacing(2);
    layout->addWidget(bar, 0, Qt::AlignLeft);

    auto stack = new QStackedWidget;
    stack->setObjectName("toolPages");
    layout->addWidget(stack, 1);
    auto filters = new QButtonGroup(bar);
    auto addTool = [&](const QString &name, const QString &objectName) {
        auto content = addPage(stack);
        auto panel = content->parentWidget();
        auto filter = button(row, name, [stack, panel] { stack->setCurrentWidget(panel); });
        filter->setObjectName(objectName);
        filter->setCheckable(true);
        filters->addButton(filter);
        filter->setChecked(stack->currentWidget() == panel);
        return content;
    };
    buildCodex(addTool("Codex", "codexFilter"));
    auto antiLayout = addTool("Antigravity", "antigravityFilter");
    antigravityPage = antiLayout->parentWidget();
    buildAntigravity(antiLayout);
    connect(stack, &QStackedWidget::currentChanged, this, &MainWindow::inspectAntigravityIfVisible);
}

void MainWindow::buildCodex(QVBoxLayout *layout) {
    QVBoxLayout *section;
    card(layout, "Codex 桌面账号", &section);
    codexStatus = label("");
    section->addWidget(codexStatus);
    ActionLayout *row;
    accountActionRows.append(actionRow(section, &row));
    codexName = new QLineEdit;
    codexName->setPlaceholderText("账号备注，例如工作号 / 备用号");
    row->addWidget(codexName, 1);
    button(row, "新建账号配置", [this] { accounts.codexAction("prepare", {}, codexName->text()); });
    accountActionRows.append(actionRow(section, &row));
    button(row, "授权添加账号", [this] { accounts.codexAction("login", {}, codexName->text()); }, true);
    button(row, "启动当前配置", [this] { accounts.codexAction("launch", accounts.codexSelected()); });
    button(row, "刷新状态", [this] { accounts.codexAction("inspect"); });
    button(row, "导入 auth.json", [this] {
        const auto path = QFileDialog::getOpenFileName(this, "选择 Codex 登录文件", {}, "登录文件 (*.json)");
        if (!path.isEmpty())
            accounts.codexAction("import", {}, codexName->text(), path);
    });
    button(row, "保存为独立账号", [this] { accounts.codexAction("capture", {}, codexName->text()); });
    button(row, "恢复中断切换", [this] { accounts.codexAction("recover"); });
    auto accountsCard = card(layout, "账号配置", &section);
    layout->setStretchFactor(accountsCard, 1);
    codexCards = new CardPager;
    codexCards->setObjectName("codexCards");
    section->addWidget(codexCards, 1);
}
void MainWindow::buildAntigravity(QVBoxLayout *layout) {
    QVBoxLayout *section;
    auto panels = new AdaptivePanels(920, 2);
    layout->addWidget(panels, 1);
    auto connectionTab = panels->addPanel("网络连接");
    auto accountTab = panels->addPanel("账号管理");
    panels->showPanel(1);
    auto connectionCard = card(connectionTab, "网络连接", &section);
    connectionTab->setStretchFactor(connectionCard, 1);
    antigravityExe = new QLineEdit(store.settings.value("antigravity_exe").toString());
    section->addWidget(label("应用程序"));
    section->addWidget(antigravityExe);
    ActionLayout *row;
    accountActionRows.append(actionRow(section, &row));
    button(row, "选择程序", [this] {
        auto p = QFileDialog::getOpenFileName(this, "选择 Antigravity", antigravityExe->text(),
                                              "Windows 应用 (*.exe)");
        if (!p.isEmpty()) {
            antigravityExe->setText(p);
            store.settings["antigravity_exe"] = p;
            saveSettings();
        }
    });
    button(row, "启用 / 同步端口", [this] {
        store.settings["antigravity_exe"] = antigravityExe->text();
        saveSettings();
        accounts.antigravityProxyAction("enable");
    });
    button(row, "通过代理启动", [this] {
        if (!proxy.connected) {
            showMessage("请先连接代理");
            return;
        }
        accounts.antigravityAction("launch", accounts.antigravityDefault());
    });
    button(row, "卸载并恢复", [this] { accounts.antigravityProxyAction("disable"); });
    button(row, "刷新状态", [this] { accounts.antigravityProxyAction("inspect"); });
    proxyMessage = label("");
    section->addWidget(proxyMessage);
    section->addWidget(label("通过本地 SOCKS5 代理连接，无需启用 TUN。"));
    section->addStretch(1);
    auto accountCard = card(accountTab, "账号管理", &section);
    accountTab->setStretchFactor(accountCard, 1);
    antigravityName = new QLineEdit;
    antigravityName->setPlaceholderText("账号备注（可选）");
    section->addWidget(antigravityName);
    actionRow(section, &row);
    accountActionRows.append(button(row, "添加账号并登录", [this] { accounts.addAntigravity(antigravityName->text()); }, true));
    accountBusyStatus = label("正在处理账号操作…");
    auto busyPolicy = accountBusyStatus->sizePolicy();
    busyPolicy.setRetainSizeWhenHidden(true);
    accountBusyStatus->setSizePolicy(busyPolicy);
    accountBusyStatus->hide();
    row->addWidget(accountBusyStatus);
    antigravityCards = new CardPager;
    antigravityCards->setObjectName("antigravityCards");
    section->addWidget(antigravityCards, 1);
    quotaDialog = new QDialog(this);
    quotaDialog->setWindowTitle("Antigravity 账号额度");
    quotaDialog->resize(800, 475);
    auto quotaLayout = new QVBoxLayout(quotaDialog);
    quotaMessage = label("");
    quotaLayout->addWidget(quotaMessage);
    quotaTree = tree({"模型", "剩余额度", "重置时间"}, quotaLayout);
}

void MainWindow::refreshAccounts() {
    const auto &codexKey = accounts.codexIndex;
    if (codexKey != codexViewKey) {
        codexViewKey = codexKey;
        QList<QWidget *> cards;
        usageStatus.clear();
        codexCurrentName.clear();
        for (auto value : accounts.codexAccounts()) {
            const auto account = value.toObject();
            const auto id = account.value("id").toString();
            const auto usage = account.value("usage").toObject();
            const auto name = account.value("name").toString("Codex 账号");
            const bool current = accounts.codexSelected() == id;
            if (current)
                codexCurrentName = name;
            auto frame = new QFrame;
            frame->setProperty("surface", true);
            frame->setProperty("selectedCard", current);
            auto layout = new QVBoxLayout(frame);
            layout->setContentsMargins(12, 8, 12, 8);
            layout->setSpacing(4);
            layout->addWidget(label(name + (current ? " · 当前账号" : "")));
            const auto email = account.value("email").toString();
            const auto plan = usage.value("plan").toString();
            if (!email.isEmpty() || !plan.isEmpty()) {
                const auto details = QStringList{email, plan};
                layout->addWidget(label(details.filter(QRegularExpression(".+")).join(" · ")));
            }
            for (const auto &key : {QString("five_hour"), QString("weekly")}) {
                const auto remaining = usage.value(key).toDouble(-1);
                if (remaining < 0)
                    continue;
                auto bar = new QProgressBar;
                bar->setRange(0, 100);
                bar->setValue(qRound(remaining));
                bar->setFormat(key == "weekly" ? "每周剩余 %p%" : "5 小时剩余 %p%");
                layout->addWidget(bar);
                const auto reset = usage.value(key + "_reset").toVariant().toLongLong();
                if (reset > 0) {
                    const auto when =
                        QDateTime::fromSecsSinceEpoch(reset).toLocalTime().toString("yyyy-MM-dd HH:mm");
                    layout->addWidget(label("恢复 " + when));
                }
            }
            ActionLayout *row;
            actionRow(layout, &row);
            button(row, current ? "使用中" : "切换", [this, id] {
                accounts.codexAction("switch", id);
            })->setEnabled(!current);
            button(row, "查额度", [this, id] { accounts.codexAction("usage", id); });
            button(row, "移除", [this, id] {
                if (confirm("移除账号入口", "移除这个账号入口？本地登录备份和对话仍会保留。"))
                    accounts.removeCodex(id);
            })->setEnabled(!current);
            auto status = label("");
            usageStatus.insert(id, status);
            layout->addWidget(status);
            cards.append(frame);
        }
        codexCards->setCards(std::move(cards), "还没有保存账号");
    }
    QString summary = "当前配置 · " + (codexCurrentName.isEmpty() ? QString("—") : codexCurrentName);
    if (!accounts.activeCodexAction.isEmpty())
        summary += accounts.activeCodexAction == "usage" ? " · 正在查询额度…" : " · 正在处理…";
    else if (accounts.busy)
        summary += " · 正在处理 Antigravity 操作…";
    else if (!accounts.codexInspection.isEmpty())
        summary += accounts.codexInspection.value("running").toBool() ? " · Codex 正在运行" : " · Codex 未运行";
    codexStatus->setText(summary);
    for (const auto &value : accounts.codexAccounts()) {
        const auto account = value.toObject();
        const auto id = account.value("id").toString();
        auto status = usageStatus.value(id);
        if (!status)
            continue;
        const auto stamp = QDateTime::fromString(account.value("usage").toObject().value("updated_at").toString(),
                                                 Qt::ISODate);
        QString info = stamp.isValid() ? "上次更新 " + stamp.toLocalTime().toString("MM-dd HH:mm:ss") : "尚未查询额度";
        if (accounts.activeCodexAction == "usage" && accounts.activeCodexId == id)
            info = "正在查询额度…";
        else if (accounts.usageErrors.contains(id))
            info += " · " + accounts.usageErrors.value(id);
        if (status->text() != info) {
            status->setText(info);
            codexCards->invalidateCardSize(status->parentWidget());
        }
    }
    const auto &antiKey = accounts.antigravityIndex;
    if (antiKey != antiViewKey) {
        antiViewKey = antiKey;
        QList<QWidget *> cards;
        for (auto value : accounts.antigravityAccounts()) {
            const auto account = value.toObject();
            const auto id = account.value("id").toString();
            const bool isDefault = accounts.antigravityDefault() == id;
            const bool recent = accounts.antigravityIndex.value("selected").toString() == id;
            auto frame = new QFrame;
            frame->setProperty("surface", true);
            frame->setProperty("selectedCard", recent);
            auto layout = new QVBoxLayout(frame);
            layout->setContentsMargins(12, 8, 12, 8);
            layout->setSpacing(4);
            layout->addWidget(
                label(account.value("name").toString("Antigravity 账号") + (isDefault ? " · 默认" : "")));
            const auto email = account.value("email").toString();
            if (!email.isEmpty() || recent)
                layout->addWidget(label(email + (recent ? " · 最近打开" : "")));
            ActionLayout *row;
            actionRow(layout, &row);
            button(row, "切换", [this, id] { accounts.antigravityAction("launch", id); }, true);
            button(row, "刷新登录与额度", [this, id] { accounts.antigravityAction("quota", id); });
            if (!isDefault) {
                button(row, "设为默认", [this, id] { accounts.setAntigravityDefault(id); });
                button(row, "删除", [this, id] {
                    if (confirm("删除账号入口", "删除该账号入口和额度缓存？本地登录备份和项目仍会保留。"))
                        accounts.removeAntigravity(id);
                });
            }
            const auto count = accounts.antigravityIndex.value("quotas")
                                   .toObject()
                                   .value(id)
                                   .toObject()
                                   .value("models")
                                   .toArray()
                                   .size();
            button(row, count ? QString("查看额度 · %1").arg(count) : "查看额度", [this, id] {
                selectedQuota = id;
                refreshQuotas();
                quotaDialog->show();
                quotaDialog->raise();
            });
            cards.append(frame);
        }
        antigravityCards->setCards(std::move(cards), "还没有保存账号");
        refreshQuotas();
    }
    codexCards->setCardActionsEnabled(!accounts.busy);
    antigravityCards->setCardActionsEnabled(!accounts.busy);
    for (auto controls : accountActionRows)
        controls->setEnabled(!accounts.busy);
    accountBusyStatus->setText(accounts.activeCodexAction.isEmpty() ? "正在处理账号操作…" : "正在处理 Codex 操作…");
    accountBusyStatus->setVisible(accounts.busy);
    const auto proxyState = accounts.antigravityProxyState;
    proxyMessage->setText(
        QString("独立代理：%1\n当前代理 · SOCKS5 127.0.0.1:%2")
            .arg(!proxyState.contains("installed") ? "待读取" : proxyState.value("installed").toBool() ? "已启用" : "未启用")
            .arg(store.mixedPort()));
    inspectAntigravityIfVisible();
}
void MainWindow::refreshQuotas() {
    auto q = accounts.antigravityIndex.value("quotas").toObject().value(selectedQuota).toObject();
    QList<QPair<QString, QStringList>> rows;
    for (auto v : q.value("models").toArray()) {
        auto m = v.toObject();
        rows.append(
            {m.value("name").toString(),
             {m.value("name").toString(), QString::number(m.value("remaining").toDouble(), 'f', 1) + "%",
              m.value("reset").toString()}});
    }
    updateRows(quotaTree, rows);
    for (int i = 0; i < quotaTree->topLevelItemCount(); ++i) {
        auto item = quotaTree->topLevelItem(i);
        auto bar = qobject_cast<QProgressBar *>(quotaTree->itemWidget(item, 1));
        if (!bar) {
            bar = new QProgressBar;
            bar->setRange(0, 1000);
            bar->setFormat("剩余 %p%");
            quotaTree->setItemWidget(item, 1, bar);
        }
        bar->setValue(qRound(item->text(1).remove('%').toDouble() * 10));
    }
    quotaMessage->setText(q.isEmpty() ? "尚未查询额度。请从账号卡片刷新登录与额度。"
                                      : "上次查询：" + q.value("checked_at").toString());
}

void MainWindow::releasePort(int port) {
    if (proxy.busy || proxy.process.state() != QProcess::NotRunning) {
        showMessage("请先断开代理，再检查占用");
        return;
    }
    const QStringList arguments{
        "-NoProfile",
        "-NonInteractive",
        "-ExecutionPolicy",
        "RemoteSigned",
        "-File",
        resourcePath("scripts/windows_port_helper.ps1"),
        "-Port",
        QString::number(port),
        "-CallerPid",
        QString::number(QCoreApplication::applicationPid()),
        "-ProtectedNames",
        "system;registry;smss;csrss;wininit;services;lsass;winlogon;svchost;hexagonproxy;unknown"};
    auto inspect = arguments;
    inspect << "-Action" << "inspect";
    runProcess(
        this, "powershell.exe", inspect,
        [this, port, arguments](int exitCode, QByteArray out, QByteArray) {
            const auto result = QJsonDocument::fromJson(out).object();
            if (exitCode != 0 || !result.value("ok").toBool()) {
                showMessage("端口占用检查失败");
                return;
            }
            QStringList owners, pids;
            bool protectedOwner = false;
            for (const auto &value : result.value("processes").toArray()) {
                const auto owner = value.toObject();
                const auto pid = QString::number(owner.value("pid").toInt());
                owners << owner.value("name").toString() + " (PID " + pid + ")";
                pids << pid;
                protectedOwner = protectedOwner || owner.value("protected").toBool();
            }
            if (owners.isEmpty()) {
                showMessage(QString("端口 %1 当前可用").arg(port), true);
                return;
            }
            if (protectedOwner) {
                showMessage("端口由受保护的进程占用，请选择其他端口");
                return;
            }
            if (!confirm("释放端口",
                         QString("结束以下进程以释放端口 %1？\n%2").arg(port).arg(owners.join('\n'))))
                return;
            if (proxy.busy || proxy.process.state() != QProcess::NotRunning) {
                showMessage("代理状态已变化，请先断开后重试");
                return;
            }
            auto release = arguments;
            release << "-Action" << "release" << "-Pids" << pids.join(',');
            runProcess(
                this, "powershell.exe", release,
                [this, port](int code, QByteArray output, QByteArray) {
                    const auto result = QJsonDocument::fromJson(output).object();
                    if (code == 0 && result.value("released").toBool()) {
                        showMessage(QString("端口 %1 已释放").arg(port), true);
                        return;
                    }
                    const auto reason = result.value("message_code").toString();
                    showMessage(reason == "changed"
                                    ? "端口占用进程已变化，请重新检查"
                                    : "端口释放失败（" + (reason.isEmpty() ? "权限或进程状态" : reason) +
                                          "）");
                },
                12000);
        },
        12000);
}

void MainWindow::addTcpSettings(QLayout *row) {
    auto dialog = new QDialog(this);
    dialog->setWindowTitle("Windows TCP 拥塞控制");
    auto layout = new QVBoxLayout(dialog);
    auto status = label("");
    status->setObjectName("tcpProviderStatus");
    layout->addWidget(status);
    layout->addWidget(label("更改会影响使用 Windows Internet 模板的新 TCP 连接，包括其他应用。切换需要管理员权限。"));
    auto feedback = label("");
    layout->addWidget(feedback);
    ActionLayout *actions;
    actionRow(layout, &actions);
    auto refresh = new FeedbackButton("刷新状态");
    auto enable = new FeedbackButton("启用 BBR2");
    auto restore = new FeedbackButton("恢复原算法");
    for (auto b : {refresh, enable, restore}) {
        b->setCursor(Qt::PointingHandCursor);
        actions->addWidget(b);
    }
    auto helper = new HelperRunner(store, dialog);
    auto run = [=, this](const QString &action) {
        if (!refresh->isEnabled())
            return;
        for (auto b : {refresh, enable, restore})
            b->setEnabled(false);
        feedback->setText(action == "inspect" ? "正在读取 Windows 设置…" : "正在等待授权并核对系统设置…");
        helper->run("windows_tcp_congestion.ps1",
                    {"-Action", action, "-BackupPath", store.file("tcp-internet.previous")},
                    [=](QJsonObject result) {
            const auto provider = result.value("provider").toString();
            const auto previous = result.value("previous").toString();
            auto message = result.value("message").toString();
            if (message == "cancelled")
                message = "已取消管理员授权。";
            else if (message == "notApplied")
                message = "Windows 未应用所选算法。";
            else if (message == "unavailable")
                message = "当前系统或算法不支持此切换。";
            else if (message == "noRestore")
                message = "当前状态没有可恢复的原算法。";
            bool canRestore = provider == "BBR2" && !previous.isEmpty();
            if (result.value("ok").toBool()) {
                if (action == "restore")
                    message = "已恢复原算法。";
                else if (provider == "BBR2")
                    message = canRestore ? "BBR2 已启用。" : "BBR2 已启用，软件没有原算法记录。";
                else if (!result.value("canEnable").toBool())
                    message = "当前系统或算法不支持可恢复的 BBR2 切换。";
            }
            status->setText("Internet TCP 当前算法：" + (provider.isEmpty() ? QString("未知") : provider));
            feedback->setText(message);
            restore->setText(canRestore ? "恢复 " + previous : QString("恢复原算法"));
            restore->setEnabled(canRestore);
            enable->setEnabled(result.value("canEnable").toBool());
            refresh->setEnabled(true);
        }, action == "inspect" ? 30000 : 0);
    };
    connect(refresh, &QPushButton::clicked, dialog, [run] { run("inspect"); });
    connect(enable, &QPushButton::clicked, dialog, [run] { run("enable"); });
    connect(restore, &QPushButton::clicked, dialog, [run] { run("restore"); });
    button(row, "TCP / BBR2", [dialog, run] {
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
        run("inspect");
    });
}

void MainWindow::buildSettings() {
    auto layout = addPage(pages);
    QVBoxLayout *section;
    auto panels = new AdaptivePanels(900, 2, 590);
    panels->setObjectName("settingsPanels");
    layout->addWidget(panels, 1);
    auto appearance = panels->addPanel("界面");
    auto windows = panels->addPanel("窗口");
    auto core = panels->addPanel("内核与启动");
    panels->setRowStretch(1, 1);
    auto network = panels->addPanel("连接");
    card(appearance, "界面与阅读", &section);
    auto f = new QFormLayout;
    section->addLayout(f);
    themes = new QComboBox;
    themes->setObjectName("themeChoice");
    auto catalog =
        QJsonDocument::fromJson(readBytes(":/brand/ui/themes.json")).object().value("themes").toArray();
    for (auto v : catalog) {
        auto t = v.toObject();
        themeCatalog << t;
        themes->addItem(t.value("name").toString(), t.value("id").toString());
    }
    themes->setCurrentIndex(std::max(0, themes->findData(store.settings.value("theme").toString("qq_warm"))));
    f->addRow("色系主题", themes);
    fontSlider = new QSlider(Qt::Horizontal);
    fontSlider->setObjectName("fontScaleSlider");
    fontSlider->setRange(100, 200);
    fontSlider->setValue(store.settings.value("font_percent").toInt(150));
    fontLabel = label(QString::number(fontSlider->value()) + "%");
    auto fontRow = new QHBoxLayout;
    fontRow->addWidget(fontSlider, 1);
    fontRow->addWidget(fontLabel);
    f->addRow("字号大小", fontRow);
    connect(themes, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        store.settings["theme"] = themes->currentData().toString();
        saveSettings();
        applyTheme();
    });
    connect(fontSlider, &QSlider::valueChanged, this, [this](int value) {
        fontLabel->setText(QString::number(value) + "%");
        fontDebounce.start();
    });
    card(core, "Mihomo 内核", &section);
    coreStatus = label("");
    connect(&proxy, &ProxyService::coreDownloadProgress, coreStatus, &QLabel::setText);
    section->addWidget(coreStatus);
    ActionLayout *row;
    actionRow(section, &row);
    bundledCoreButton = button(row, "加载内置内核", [this] {
        const bool replace = QFile::exists(proxy.corePath());
        if (replace && !confirm("恢复内置内核", "将用随软件提供的 Mihomo 替换当前内核。是否继续？"))
            return;
        proxy.installBundledCore(replace);
    });
    bundledCoreButton->setObjectName("loadBundledCore");
    const QString bundledVersion =
        readObject(resourcePath("third_party/mihomo/manifest.json")).value("version").toString();
    if (!bundledVersion.isEmpty())
        bundledCoreButton->setToolTip("随软件提供的 Mihomo " + bundledVersion + "，加载时无需联网。");
    updateCoreButton = button(row, "检查并下载最新内核", [this] { proxy.downloadCore(); }, true);
    updateCoreButton->setObjectName("downloadLatestCore");
    updateCoreButton->setToolTip("连接中可通过当前代理下载，下次启动内核时应用更新。");
    restartCoreButton = button(row, "重启内核", [this] {
        if (proxy.subscriptionBusy())
            return;
        const bool useSystemProxy = proxy.systemEnabled;
        if (proxy.process.state() == QProcess::NotRunning) {
            if (!proxy.busy)
                proxy.start(false);
            return;
        }
        const auto connection = std::make_shared<QMetaObject::Connection>();
        *connection = connect(&proxy.process, &QProcess::finished, this, [this, connection, useSystemProxy] {
            disconnect(*connection);
            QTimer::singleShot(0, this, [this, useSystemProxy] {
                if (!quitting)
                    proxy.start(useSystemProxy);
            });
        });
        proxy.stop();
    });
    button(row, "打开运行目录", [this] {
        QDir().mkpath(store.runtime());
        QDesktopServices::openUrl(QUrl::fromLocalFile(store.runtime()));
    });
    card(network, "连接设置", &section);
    systemCheck = new QCheckBox("Windows 系统代理");
    tunCheck = new QCheckBox("TUN 全局接管（需要管理员权限）");
    section->addWidget(systemCheck);
    section->addWidget(tunCheck);
    connect(systemCheck, &QCheckBox::toggled, this, [this](bool checked) {
        QString e;
        if (!proxy.setSystemProxy(checked, &e)) {
            QSignalBlocker b(systemCheck);
            systemCheck->setChecked(proxy.systemEnabled);
            showMessage(e);
        }
    });
    connect(tunCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (proxy.busy || proxy.subscriptionBusy()) {
            QSignalBlocker b(tunCheck);
            tunCheck->setChecked(proxy.tunEnabled);
            return;
        }
        proxy.tunEnabled = on;
        if (on)
            proxy.setSystemProxy(false);
        if (proxy.process.state() != QProcess::NotRunning) {
            auto connection = std::make_shared<QMetaObject::Connection>();
            *connection = connect(&proxy.process, &QProcess::finished, this, [this, connection] {
                disconnect(*connection);
                QTimer::singleShot(200, &proxy, [this] { proxy.start(true); });
            });
            proxy.stop();
        }
    });
    f = new QFormLayout;
    section->addLayout(f);
    mixedSpin = new QSpinBox;
    mixedSpin->setRange(1024, 65535);
    mixedSpin->setValue(store.mixedPort());
    controllerSpin = new QSpinBox;
    controllerSpin->setRange(1024, 65535);
    controllerSpin->setValue(store.controllerPort());
    auto portRow = [this](QSpinBox *spin, QSpinBox *other) {
        auto widget = new QWidget;
        auto row = new ActionLayout(widget);
        row->setContentsMargins(0, 0, 0, 0);
        row->addWidget(spin, 1);
        button(row, "随机", [this, spin, other] {
            QTcpServer socket;
            if (socket.listen(QHostAddress::LocalHost, 0) && socket.serverPort() != other->value())
                spin->setValue(socket.serverPort());
            else
                showMessage("未找到可用端口，请重试");
        });
        button(row, "释放占用", [this, spin] { releasePort(spin->value()); });
        return widget;
    };
    f->setRowWrapPolicy(QFormLayout::WrapLongRows);
    f->addRow("本地混合端口", portRow(mixedSpin, controllerSpin));
    f->addRow("控制接口端口", portRow(controllerSpin, mixedSpin));
    actionRow(section, &row);
    button(row, "保存端口", [this] {
        if (proxy.process.state() != QProcess::NotRunning) {
            showMessage("请先断开代理再修改端口");
            return;
        }
        if (mixedSpin->value() == controllerSpin->value()) {
            showMessage("两个端口不能相同");
            return;
        }
        QTcpServer a, b;
        if (!a.listen(QHostAddress::LocalHost, mixedSpin->value()) ||
            !b.listen(QHostAddress::LocalHost, controllerSpin->value())) {
            showMessage("所选端口已被占用");
            return;
        }
        store.settings["mixed_port"] = mixedSpin->value();
        store.settings["controller_port"] = controllerSpin->value();
        saveSettings();
        showMessage("端口已保存，下次连接生效", true);
    });
    addTcpSettings(row);
    card(windows, "窗口显示", &section);
    auto maximize = new QCheckBox("最大化显示（适应屏幕）");
    section->addWidget(maximize);
    connect(maximize, &QCheckBox::toggled, this, [this](bool checked) {
        if (checked)
            showMaximized();
        else
            showNormal();
    });
    actionRow(section, &row);
    row->addWidget(label("窗口分辨率"));
    auto sizes = new QComboBox;
    for (const auto size :
         {QSize(1280, 720), QSize(1440, 810), QSize(1600, 900), QSize(1920, 1080), QSize(2560, 1440)})
        sizes->addItem(QString("%1 × %2").arg(size.width()).arg(size.height()), size);
    sizes->setCurrentIndex(2);
    row->addWidget(sizes);
    button(row, "应用窗口", [this, sizes, maximize] {
        maximize->setChecked(false);
        showNormal();
        const auto available = screen()->availableGeometry();
        resize(sizes->currentData().toSize().boundedTo(available.size()));
        move(available.center() - rect().center());
    });
    card(core, "关闭窗口与启动", &section);
    closeChoice = new QComboBox;
    closeChoice->addItems({"每次询问", "最小化到托盘", "退出程序"});
    closeChoice->setCurrentIndex(store.settings.value("close_behavior").toInt());
    f = new QFormLayout;
    section->addLayout(f);
    f->addRow("关闭主窗口", closeChoice);
    connect(closeChoice, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        store.settings["close_behavior"] = i;
        saveSettings();
    });
    petCheck = new QCheckBox("显示六角恐龙桌面宠物");
    petCheck->setChecked(store.settings.value("show_pet").toBool());
    section->addWidget(petCheck);
    connect(petCheck, &QCheckBox::toggled, this, [this](bool on) {
        store.settings["show_pet"] = on;
        saveSettings();
        if (pet)
            pet->setVisible(on);
    });
    startupCheck = new QCheckBox("登录 Windows 后启动到托盘");
    section->addWidget(startupCheck);
    if (hasPackageIdentity()) {
        bindPackagedStartup(startupCheck, [this](const QString &text) { showMessage(text); });
    } else {
        startupCheck->setChecked(store.settings.value("autostart").toBool());
        connect(startupCheck, &QCheckBox::toggled, this, [this](bool on) {
            QSettings reg("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                          QSettings::NativeFormat);
            if (on)
                reg.setValue("HexagonProxy", '"' + store.settings.value("launcher_path").toString(
                                                     QCoreApplication::applicationFilePath()) +
                                                 "\" --tray-start");
            else
                reg.remove("HexagonProxy");
            reg.sync();
            if (reg.status() != QSettings::NoError) {
                showMessage("无法保存开机启动设置");
                return;
            }
            store.settings["autostart"] = on;
            saveSettings();
        });
    }
    actionRow(section, &row);
    button(row, "打开数据目录", [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(store.root)); });
    button(row, "关于", [this] {
        QMessageBox::information(this, "HexagonProxy",
                                 "HexagonProxy 0.7.2 · C++ / Qt Widgets\n六角恐龙，守护每一次连接");
    });
    appearance->addStretch();
    core->addStretch();
    network->addStretch();
    windows->addStretch();
}
static QIcon switchMark(QColor color, bool checked) {
    QPixmap pixels(56, 32);
    pixels.setDevicePixelRatio(2);
    pixels.fill(Qt::transparent);
    QPainter painter(&pixels);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    color.setAlpha(checked ? 255 : 95);
    painter.setBrush(color);
    painter.drawRoundedRect(QRectF(0, 1, 28, 14), 7, 7);
    painter.setBrush(Qt::white);
    painter.drawEllipse(QRectF(checked ? 15 : 2, 3, 10, 10));
    return QIcon(pixels);
}
void MainWindow::refreshProxy() {
    if (!connectButton)
        return;
    if (nodesConnected != proxy.connected) {
        nodesConnected = proxy.connected;
        if (!nodesConnected) {
            ++nodeTestGeneration;
            pendingTests.clear();
            scheduledTests.clear();
            nodeDelays.clear();
            runningTests = 0;
            batchTest->setText("全部测速");
            manualNodeRefresh = false;
            refreshNodeButton->setText("刷新");
        }
        refreshNodes();
    }
    refreshNodeButton->setEnabled(proxy.connected && !manualNodeRefresh);
    const bool coreOperation = proxy.downloading || proxy.installingBundle;
    connectButton->setEnabled(proxy.connected || (!coreOperation && !proxy.subscriptionBusy()));
    connectButton->setChecked(proxy.connected || (proxy.busy && !coreOperation));
    connectButton->setIcon(switchMark(plot->accent, connectButton->isChecked()));
    for (auto mode : modeButtons->buttons()) {
        mode->setChecked(mode->property("proxyMode").toString() == proxy.mode);
        mode->setEnabled(proxy.connected);
    }
    dashboardStatus->setText(proxy.connected ? "代理内核已连接"
                             : proxy.installingBundle ? "正在加载内置内核…"
                             : proxy.downloading ? "正在更新内核…"
                             : proxy.busy ? "正在启动…" : "代理未连接");
    if (!proxy.connected) {
        batchTest->setEnabled(false);
    }
    connectButton->setText(proxy.connected ? "断开连接" : coreOperation ? "正在准备内核"
                           : proxy.busy ? "取消连接" : "一键连接");
    statusPill->setText(proxy.connected ? (proxy.systemEnabled || proxy.tunEnabled ? "● 已连接" : "● 仅内核")
                        : proxy.installingBundle ? "● 加载内核…"
                        : proxy.downloading ? "● 更新内核…"
                        : proxy.busy        ? "● 连接中…"
                                            : "● 未连接");
    if (systemCheck) {
        QSignalBlocker block(systemCheck);
        systemCheck->setChecked(proxy.systemEnabled);
    }
    if (coreStatus) {
        const bool installed = QFile::exists(proxy.corePath());
        const bool stopped = proxy.process.state() == QProcess::NotRunning;
        const bool pending = proxy.hasPendingCore();
        const bool ready = !coreOperation && !proxy.busy;
        bundledCoreButton->setText(installed ? "恢复内置内核" : "加载内置内核");
        bundledCoreButton->setEnabled(ready && stopped && !pending);
        updateCoreButton->setEnabled(ready && (stopped || proxy.connected));
        restartCoreButton->setEnabled(ready && !proxy.subscriptionBusy() && (stopped || proxy.connected));
        restartCoreButton->setText(pending && proxy.connected ? "重启并应用更新" : "重启内核");
        if (coreOperation && !proxy.coreInstallStatus.isEmpty())
            coreStatus->setText(proxy.coreInstallStatus);
        else if (pending)
            coreStatus->setText("新版内核已就绪，将在下次启动内核时应用。");
        else if (!proxy.coreInstallStatus.isEmpty())
            coreStatus->setText(proxy.coreInstallStatus);
        else if (installed)
            coreStatus->setText("Mihomo 内核已安装，可在线更新至官方最新版。");
        else
            coreStatus->setText("首次连接将自动加载内置 Mihomo，也可以现在离线安装。");
    }
    if (quitting)
        QTimer::singleShot(0, this, [this] { close(); });
}
void MainWindow::updateTraffic(QJsonObject c) {
    auto down = qint64(c.value("downloadTotal").toDouble()), up = qint64(c.value("uploadTotal").toDouble());
    double seconds = trafficTime.isValid() ? trafficTime.restart() / 1000.0 : 2.0;
    if (!trafficTime.isValid())
        trafficTime.start();
    double ds = lastDownload >= 0 ? std::max<qint64>(0, down - lastDownload) / std::max(0.01, seconds) : 0,
           us = lastUpload >= 0 ? std::max<qint64>(0, up - lastUpload) / std::max(0.01, seconds) : 0;
    lastDownload = down;
    lastUpload = up;
    speedLabel->setText(bytesText(ds) + "/s");
    uploadLabel->setText(bytesText(us) + "/s");
    totalLabel->setText(bytesText(down + up));
    connectionLabel->setText(QString::number(c.value("connections").toArray().size()));
    if (pages->currentIndex() == 0)
        plot->push(ds);
}
void MainWindow::applyTheme() {
    theme = {};
    for (const auto &t : themeCatalog)
        if (t.value("id") == themes->currentData().toString())
            theme = t;
    auto colors = theme.value("colors").toObject();
    auto c = [&](const QString &role, const QString &fallback) {
        return cssColor(color(colors.value(role).toString(fallback)));
    };
    const auto text = c("text", "#fffaf3"), surface = c("surface", "#48453f"), muted = c("muted", "#ddd9d2"),
               accent = c("accent", "#d4b77b"), border = c("border", "#555149"),
               input = c("input", "#56524b"), hover = c("surface2", "#514e48"), nav = c("sidebar", "#403d37"),
               rail = c("rail", "#393630"), danger = c("danger", "#f09a96"),
               primary = c("primary_text", "#302c24");
    const auto accentColor = color(colors.value("accent").toString("#d4b77b"));
    auto interactionColor = accentColor;
    interactionColor.setAlpha(95);
    const auto buttonHover = cssColor(interactionColor);
    interactionColor.setAlpha(150);
    const auto buttonPressed = cssColor(interactionColor);
    const bool lightPrimaryText = color(colors.value("primary_text").toString("#302c24")).lightness() > 128;
    const auto primaryHover = cssColor(lightPrimaryText ? accentColor.darker(128) : accentColor.lighter(132));
    const auto primaryPressed = cssColor(lightPrimaryText ? accentColor.darker(155) : accentColor.darker(118));
    QString background = surface;
    auto gradient = theme.value("background_gradient").toArray();
    if (gradient.size() == 4)
        background =
            QString("qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 %1,stop:0.35 %2,stop:0.7 %3,stop:1 %4)")
                .arg(cssColor(color(gradient[0].toString())), cssColor(color(gradient[1].toString())),
                     cssColor(color(gradient[2].toString())), cssColor(color(gradient[3].toString())));
    QFont font("Microsoft YaHei UI");
    font.setPointSizeF(10.0 * fontSlider->value() / 100.0);
    QApplication::setFont(font);
    setFont(font);
    auto palette = QApplication::palette();
    auto textColor = color(colors.value("text").toString("#fffaf3"));
    palette.setColor(QPalette::Window, color(colors.value("surface").toString("#48453f")));
    palette.setColor(QPalette::Base, color(colors.value("input").toString("#56524b")));
    palette.setColor(QPalette::AlternateBase, color(colors.value("surface2").toString("#514e48")));
    palette.setColor(QPalette::WindowText, textColor);
    palette.setColor(QPalette::Text, textColor);
    palette.setColor(QPalette::ButtonText, textColor);
    palette.setColor(QPalette::Button, color(colors.value("input").toString("#56524b")));
    palette.setColor(QPalette::Highlight, color(colors.value("accent").toString("#d4b77b")));
    palette.setColor(QPalette::HighlightedText, color(colors.value("primary_text").toString("#302c24")));
    palette.setColor(QPalette::ToolTipBase, palette.color(QPalette::Window));
    palette.setColor(QPalette::ToolTipText, textColor);
    QApplication::setPalette(palette);
    for (auto shortcut : findChildren<QPushButton *>("railButton")) {
        auto target = shortcut->property("railTarget").toInt();
        shortcut->setIcon(railIcon(target, textColor));
        shortcut->setToolTip(navigation->item(target)->text());
    }
    if (auto sidebar = findChild<QFrame *>("sidebar"))
        sidebar->setFixedWidth(190 + (fontSlider->value() - 100) / 2);
    navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    navigation->setFont(font);
    navigation->setProperty("requestedPointSize", font.pointSizeF());
    for (int i = 0; i < navigation->count(); ++i)
        navigation->item(i)->setFont(font);
    QTimer::singleShot(0, navigation, [this] { fitNavigation(); });
    for (auto heading : findChildren<QLabel *>()) {
        auto role = heading->objectName();
        if (role == "heading" || role == "pageTitle" || role == "sectionTitle") {
            auto display = font;
            display.setPointSizeF(font.pointSizeF() * (role == "heading" ? 1.4 : 1.12));
            display.setWeight(QFont::Medium);
            heading->setFont(display);
        }
    }
    QString style =
        QString(R"(
        QWidget { color:%1; } QWidget#shell { background:%2; }
        QFrame#rail { background:%3; } QFrame#sidebar { background:%4; border-right:1px solid %5; }
        QFrame[surface="true"] { background:%6; border:1px solid %5; border-radius:8px; }
        QLabel { background:transparent; } QLabel#heading { font-weight:500; }
        QLabel#pageTitle, QLabel#sectionTitle { font-weight:500; }
        QLabel#brandName { font-weight:500; } QLabel#statusPill { color:%7; border:1px solid %5; padding:8px 12px; border-radius:7px; }
        QLabel#notification { background:%6; color:%8; padding:3px 8px; border-radius:6px; }
        QLabel#notification[success="true"] { color:%7; } QLabel#errorText { color:%8; }
        QLabel#subscriptionStatus { color:%7; }
        QLabel#subscriptionStatus[failed="true"] { color:%8; }
        QPushButton { background:%9; border:1px solid %5; border-radius:6px; padding:7px 12px; }
        QFrame[selectedCard="true"] { background:%10; border:1px solid %7; } QLabel#statValue { color:%7; }
        QPushButton:checked { background:%10; color:%7; border-color:%7; }
        QPushButton#connectToggle { color:%7; }
        QPushButton[primary="true"] { background:%7; color:%11; border-color:%7; }
        QPushButton#exitButton { color:%8; }
        QPushButton:enabled:hover { background:%13; border-color:%7; }
        QPushButton:enabled:pressed { background:%14; border-color:%7; }
        QPushButton[primary="true"]:enabled:hover { background:%15; color:%11; }
        QPushButton[primary="true"]:enabled:pressed { background:%16; }
        QPushButton:disabled, QPushButton[primary="true"]:disabled { color:%12; background:%6; border-color:%5; }
        QFrame#toolFilterBar { background:%6; border:1px solid %5; border-radius:8px; }
        QFrame#toolFilterBar QPushButton { background:transparent; color:%1; border:1px solid transparent; border-radius:5px; padding:4px 13px; }
        QFrame#toolFilterBar QPushButton:hover { background:%13; }
        QFrame#toolFilterBar QPushButton:pressed { background:%14; }
        QFrame#toolFilterBar QPushButton:checked { background:%7; color:%11; }
        QFrame#toolFilterBar QPushButton:checked:hover { background:%15; }
        QFrame#toolFilterBar QPushButton:checked:pressed { background:%16; }
        QFrame#toolFilterBar QPushButton:focus { border-color:%1; }
        QListWidget#navigation { background:transparent; border:0; outline:0; }
        QListWidget#navigation::item { padding:7px 8px; margin:1px 0; border-radius:6px; }
        QListWidget#navigation::item:selected { background:%10; color:%1; } QListWidget#navigation::item:hover { background:%9; color:%1; }
        QLineEdit,QTextEdit,QPlainTextEdit,QSpinBox,QComboBox { background:%9; border:1px solid %5; padding:7px; border-radius:5px; selection-background-color:%7; }
        QTreeWidget { background:%6; alternate-background-color:%9; border:1px solid %5; border-radius:5px; }
        QTreeWidget::item { padding:7px 5px; } QTreeWidget::item:selected { background:%10; color:%1; }
        QHeaderView::section { background:%4; color:%1; border:0; border-bottom:1px solid %5; padding:9px; }
        QScrollArea { background:transparent; border:0; } QScrollArea>QWidget>QWidget { background:transparent; }
        QScrollBar:vertical { background:transparent; width:8px; margin:0; } QScrollBar::handle:vertical { background:%5; border-radius:4px; min-height:35px; }
        QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical { height:0; }
        QProgressBar { background:%9; border:0; border-radius:4px; text-align:center; min-height:20px; } QProgressBar::chunk { background:%7; border-radius:4px; }
        QSlider::groove:horizontal { background:%5; height:5px; border-radius:2px; } QSlider::sub-page:horizontal { background:%7; border-radius:2px; }
        QSlider::handle:horizontal { background:%7; border:2px solid %1; width:13px; margin:-6px 0; border-radius:8px; }
        QTabWidget::pane { border:0; } QTabBar::tab { background:%6; color:%1; padding:8px 16px; border-bottom:2px solid transparent; } QTabBar::tab:selected { color:%7; border-bottom:2px solid %7; }
        QCheckBox { spacing:8px; padding:6px 0; } QMenu { background:%4; color:%1; border:1px solid %5; padding:5px; } QMenu::item { padding:8px 16px; } QMenu::item:selected { background:%10; }
    )")
            .arg(text, background, rail, nav, border, surface, accent, danger, input, hover, primary, muted,
                 buttonHover, buttonPressed, primaryHover, primaryPressed);
    setStyleSheet(style);
    if (tray.contextMenu())
        tray.contextMenu()->setStyleSheet(style);
    plot->accent = accentColor;
    plot->update();
    refreshProxy();
    QTimer::singleShot(0, this, [this] {
        for (auto widget : pages->currentWidget()->findChildren<QWidget *>()) {
            if (auto panels = dynamic_cast<AdaptivePanels *>(widget))
                panels->arrange();
        }
        if (notification->isVisible())
            updateNotificationText();
    });
}
void MainWindow::fitNavigation() {
    if (!navigation)
        return;
    auto font = navigation->font();
    const auto requested = navigation->property("requestedPointSize").toDouble();
    if (requested <= 0)
        return;
    auto sample = font;
    sample.setPointSizeF(requested);
    const int target = qMin(qRound(requested * navigation->logicalDpiY() / 72.0),
                            qMax(13, navigation->viewport()->height() / qMax(1, navigation->count()) - 20));
    font.setPixelSize(qMax(13, target));
    if (navigation->font() != font) {
        navigation->setFont(font);
        for (int i = 0; i < navigation->count(); ++i)
            navigation->item(i)->setFont(font);
    }
}
void MainWindow::resizeEvent(QResizeEvent *event) {
    QMainWindow::resizeEvent(event);
    if (navigation)
        QTimer::singleShot(0, navigation, [this] {
            fitNavigation();
            if (notification->isVisible())
                updateNotificationText();
        });
}
void MainWindow::createPet() {
    auto p = new DesktopPet(store, screen());
    pet = p;
    connect(p, &DesktopPet::settingsChanged, this, &MainWindow::saveSettings);
    connect(p, &DesktopPet::hideRequested, this, [this] { petCheck->setChecked(false); });
    if (!testMode && store.settings.value("show_pet").toBool())
        p->show();
}
MainWindow::~MainWindow() {
    delete pet;
}
void MainWindow::requestClose(bool exit) {
    if (exit) {
        quitting = true;
        close();
        return;
    }
    int behavior = store.settings.value("close_behavior").toInt();
    if (behavior == 0) {
        QMessageBox box(this);
        box.setWindowTitle("关闭 HexagonProxy");
        box.setText("关闭主窗口后如何处理？");
        auto background = box.addButton("后台运行", QMessageBox::AcceptRole);
        auto end = box.addButton("退出程序", QMessageBox::DestructiveRole);
        box.addButton("取消", QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == background) {
            hide();
            return;
        }
        if (box.clickedButton() != end)
            return;
        quitting = true;
        close();
    } else if (behavior == 1)
        hide();
    else {
        quitting = true;
        close();
    }
}
void MainWindow::closeEvent(QCloseEvent *event) {
    if (!quitting) {
        event->ignore();
        QTimer::singleShot(0, this, [this] { requestClose(false); });
        return;
    }
    if (accounts.busy) {
        quitting = false;
        event->ignore();
        showMessage("账号事务仍在处理中，请等待完成后退出，以保留恢复记录。");
        return;
    }
    if (proxy.process.state() != QProcess::NotRunning || terminalProcess.state() != QProcess::NotRunning ||
        terminalStopPending) {
        event->ignore();
        if (!backendsStopping) {
            backendsStopping = true;
            proxy.shutdown();
            stopTerminal();
        }
        QTimer::singleShot(150, this, [this] {
            if (quitting)
                close();
        });
        return;
    }
    if (pet)
        pet->hide();
    tray.hide();
    event->accept();
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
}
bool MainWindow::nativeEvent(const QByteArray &type, void *message, qintptr *result) {
    auto msg = static_cast<MSG *>(message);
    if (msg->message == WM_NCHITTEST && !isMaximized()) {
        RECT r;
        GetWindowRect(reinterpret_cast<HWND>(winId()), &r);
        POINT p = {GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)};
        int edge = qRound(6 * devicePixelRatioF());
        bool left = p.x < r.left + edge, right = p.x >= r.right - edge, top = p.y < r.top + edge,
             bottom = p.y >= r.bottom - edge;
        if (top || bottom || left || right) {
            *result = top      ? (left    ? HTTOPLEFT
                                  : right ? HTTOPRIGHT
                                          : HTTOP)
                      : bottom ? (left    ? HTBOTTOMLEFT
                                  : right ? HTBOTTOMRIGHT
                                          : HTBOTTOM)
                      : left   ? HTLEFT
                               : HTRIGHT;
            return true;
        }
    }
    return QMainWindow::nativeEvent(type, message, result);
}
} // namespace hexagon
