#include "main_window.h"
#include "layouts.h"
#include <QNetworkProxy>
#include <QTcpServer>
#include <QtTest>
using namespace hexagon;
class NativeTests : public QObject {
    Q_OBJECT
  private slots:
    void initTestCase() {
        QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR") + "/Fonts/msyh.ttc");
    }
    void identity() {
        QVERIFY(AccountsService::sameIdentity({{"account_id", "a"}, {"email", "A@b.com"}},
                                              {{"account_id", "a"}, {"email", "a@b.com"}}));
        QVERIFY(!AccountsService::sameIdentity({{"account_id", "a"}}, {{"account_id", "b"}}));
    }
    void windowsCoreAssets() {
        auto asset = [](QString name) {
            return QJsonObject{{"name", name},
                               {"browser_download_url",
                                "https://github.com/MetaCubeX/mihomo/releases/download/v1.2.3/" + name},
                               {"digest", "sha256:" + QString(64, 'a')}};
        };
        QCOMPARE(selectWindowsCore({asset("mihomo-windows-amd64-v3-v1.2.3.zip"),
                                    asset("mihomo-windows-amd64-compatible-v1.2.3.zip")})
                     .value("name")
                     .toString(),
                 QString("mihomo-windows-amd64-compatible-v1.2.3.zip"));
        QVERIFY(!selectWindowsCore({asset("mihomo-windows-amd64-compatible-v1.2.3.gz")}).isEmpty());
        QVERIFY(selectWindowsCore({asset("mihomo-linux-amd64-v1.2.3.gz")}).isEmpty());
        auto html = QByteArray("<li><a "
                               "href=\"/MetaCubeX/mihomo/releases/download/v1.2.3/"
                               "mihomo-windows-amd64-compatible-v1.2.3.zip\">core</a><span>sha256:") +
                    QByteArray(64, 'a') + "</span></li>";
        QCOMPARE(coreAssetsFromHtml(html).size(), 1);
        QVERIFY(!selectWindowsCore(coreAssetsFromHtml(html)).isEmpty());
        html.replace("sha256:", "unverified:");
        QVERIFY(selectWindowsCore(coreAssetsFromHtml(html)).isEmpty());
    }
    void listPagination() {
        QWidget host;
        QVBoxLayout layout(&host);
        auto table = new PagedTree;
        layout.addWidget(table);
        auto row = new QHBoxLayout;
        layout.addLayout(row);
        table->previous = new QPushButton("上一页");
        table->next = new QPushButton("下一页");
        table->counter = new QLabel;
        row->addWidget(table->previous);
        row->addWidget(table->counter);
        row->addWidget(table->next);
        for (int i = 0; i < 60; ++i)
            new QTreeWidgetItem(table, {QString("model %1").arg(i)});
        host.resize(600, 320);
        host.show();
        QTest::qWait(30);
        table->paginate();
        QVERIFY(table->perPage < 60);
        QVERIFY(!table->topLevelItem(0)->isHidden());
        QVERIFY(table->topLevelItem(table->perPage)->isHidden());
        table->setCurrentItem(table->topLevelItem(0));
        table->page = 1;
        table->paginate();
        QVERIFY(table->topLevelItem(0)->isHidden());
        QVERIFY(!table->topLevelItem(table->perPage)->isHidden());
        QCOMPARE(table->currentItem(), table->topLevelItem(table->perPage));
        table->page = 100;
        table->paginate();
        QVERIFY(!table->next->isEnabled());
        table->clear();
        table->paginate();
        QCOMPARE(table->page, 0);
    }
    void cardPagerFitsActualRowsAndKeepsPage() {
        QStackedWidget host;
        auto pager = new CardPager;
        host.addWidget(pager);
        const int otherPage = host.addWidget(new QWidget);
        QList<QWidget *> cards;
        for (int height : {54, 102, 54}) {
            auto card = new QFrame;
            card->setFixedHeight(height);
            cards.append(card);
        }
        pager->setCards(cards, {});
        const auto buttons = pager->findChildren<QPushButton *>();
        QCOMPARE(buttons.size(), 2);
        auto next = buttons.last();
        auto previous = buttons.first();
        host.resize(500, 226);
        host.show();
        QTRY_VERIFY(cards.last()->isVisible());
        QVERIFY(!next->isVisible());

        host.resize(500, 215);
        QTRY_VERIFY(next->isVisible() && next->isEnabled());
        QVERIFY(cards.at(1)->isVisible());
        QVERIFY(!cards.last()->isVisible());
        QTest::mouseClick(next, Qt::LeftButton);
        QVERIFY(cards.last()->isVisible());
        QVERIFY(!cards.first()->isVisible());
        host.setCurrentIndex(otherPage);
        QCoreApplication::processEvents();
        host.setCurrentWidget(pager);
        QCoreApplication::processEvents();
        QVERIFY(cards.last()->isVisible());
        QVERIFY(!cards.first()->isVisible());
        QVERIFY(previous->isEnabled());
    }
    void liveCoreDownload() {
        if (qEnvironmentVariable("HEXAGON_LIVE_DOWNLOAD") != "1")
            QSKIP("Enable real official download integration");
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        ProxyService service(s);
        for (bool releasePage : {false, true}) {
            service.downloadCore(releasePage);
            QTRY_VERIFY_WITH_TIMEOUT(!service.busy, 240000);
            QVERIFY2(service.lastError.isEmpty(), qPrintable(service.lastError));
            QVERIFY(!service.downloading);
        }
        QVERIFY(QFileInfo(service.corePath()).size() > 1000000);
        QProcess core;
        hiddenProcess(&core);
        core.start(service.corePath(), {"-v"});
        QVERIFY(core.waitForFinished(10000));
        QCOMPARE(core.exitCode(), 0);
        QVERIFY(core.readAllStandardOutput().toLower().contains("mihomo"));
        QTcpServer mixed, controller;
        QVERIFY(mixed.listen(QHostAddress::LocalHost, 0));
        QVERIFY(controller.listen(QHostAddress::LocalHost, 0));
        s.settings["mixed_port"] = mixed.serverPort();
        s.settings["controller_port"] = controller.serverPort();
        mixed.close();
        controller.close();
        service.start();
        QTRY_VERIFY_WITH_TIMEOUT(service.connected || !service.lastError.isEmpty(), 20000);
        QVERIFY2(service.connected, qPrintable(service.lastError));
        service.stop();
        QTRY_COMPARE_WITH_TIMEOUT(service.process.state(), QProcess::NotRunning, 5000);
    }
    void profile() {
        auto p = profileFromText("vless://abc@example.com:443?security=tls&sni=example.com#demo");
        QCOMPARE(QString::fromStdString(p["proxies"][0]["name"].as<std::string>()), QString("demo"));
        QJsonObject routing{
            {"enabled", true},
            {"rules", QJsonArray{QJsonObject{
                          {"process_name", "example.exe"}, {"enabled", true}, {"target", "direct"}}}}};
        auto bytes = makeRuntimeProfile({}, 7891, 19091, "secret", false, routing);
        auto yaml = YAML::Load(bytes.toStdString());
        QCOMPARE(yaml["mixed-port"].as<int>(), 7891);
        QCOMPARE(QString::fromStdString(yaml["rules"][3].as<std::string>()),
                 QString("PROCESS-NAME,example.exe,DIRECT"));
        QVERIFY_EXCEPTION_THROWN(makeRuntimeProfile({}, 7890, 7890, "", false, {}), std::runtime_error);
    }
    void legacyImport() {
        QTemporaryDir dir;
        auto old = dir.path() + "/old", now = dir.path() + "/new";
        writeObject(old + "/codex_profiles.json",
                    {{"accounts",
                      QJsonArray{QJsonObject{{"id", "a"}, {"name", "old"}, {"snapshot_path", "C:/saved/a"}}}},
                     {"selected_id", "a"}});
        writeBytes(old + "/proxy_settings.cfg", "[network]\nmixed_port=7892\ncontroller_port=19092\n");
        Storage s(now, old);
        s.importLegacy();
        QCOMPARE(s.mixedPort(), 7892);
        QCOMPARE(readObject(s.file("codex_profiles.json")).value("selected_id").toString(), QString("a"));
        QVERIFY(QFile::exists(old + "/codex_profiles.json"));
        s.settings["mixed_port"] = 8000;
        s.saveSettings();
        s.importLegacy();
        QCOMPARE(s.mixedPort(), 8000);
    }
    void recoverLegacyProviderSubscription() {
        QTemporaryDir dir;
        const auto old = dir.path() + "/old";
        Storage store(dir.path() + "/new", old);
        const auto index = QString("profiles/library/index.json");
        const auto provider = QString("runtime/providers/library/old-v2.txt");
        const QByteArray direct = "proxies: []\nproxy-groups: []\n";
        const QByteArray legacy =
            "proxy-providers:\n  old-v2:\n    type: file\n    path: ./providers/library/old-v2.txt\n";
        const QJsonObject oldEntry{{"id", "old"}, {"type", "v2"}, {"config_file", "old.yaml"}};
        const QJsonObject newEntry{{"id", "new"}, {"type", "local"}, {"config_file", "new.yaml"}};
        QVERIFY(
            writeObject(old + "/" + index, {{"active_id", "old"}, {"subscriptions", QJsonArray{oldEntry}}}));
        QVERIFY(writeBytes(old + "/profiles/library/old.yaml", legacy));
        QVERIFY(writeBytes(old + "/profiles/active.yaml", legacy));
        QVERIFY(writeBytes(old + "/" + provider, "test-cached-provider"));
        QVERIFY(
            writeObject(store.file(index), {{"active_id", "new"}, {"subscriptions", QJsonArray{newEntry}}}));
        QVERIFY(writeBytes(store.file("profiles/library/new.yaml"), direct));
        QVERIFY(writeBytes(store.file("profiles/active.yaml"), direct));
        store.settings["migration_version"] = 1;
        store.importLegacy();
        auto recovered = readObject(store.file(index));
        QCOMPARE(recovered.value("active_id").toString(), QString("old"));
        QCOMPARE(recovered.value("subscriptions").toArray().size(), 2);
        QCOMPARE(readBytes(store.file(provider)), QByteArray("test-cached-provider"));
        QCOMPARE(readBytes(store.file("profiles/active.yaml")), legacy);
        QCOMPARE(readBytes(store.file("profiles/active.yaml.before-migration")), direct);
        store.importLegacy();
        QCOMPARE(readObject(store.file(index)), recovered);
    }
    void tcpCongestionControl() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QProcess test;
        test.start("powershell.exe", {"-NoProfile", "-NonInteractive", "-ExecutionPolicy", "RemoteSigned",
                                      "-File", resourcePath("native/tests/tcp_congestion.ps1"),
                                      "-TestDirectory", dir.path()});
        QVERIFY(test.waitForFinished(20000));
        QVERIFY2(test.exitCode() == 0, test.readAllStandardError().constData());
    }
    void readOnlyHelperReportsTimeout() {
        QTemporaryDir dir;
        Storage storage(dir.path(), dir.path() + "/old");
        QVERIFY(writeBytes(dir.path() + "/scripts/slow.ps1", "param($ResultPath)\nStart-Sleep -Seconds 15"));
        const auto original = qgetenv("HEXAGON_RESOURCE_DIR");
        qputenv("HEXAGON_RESOURCE_DIR", dir.path().toUtf8());
        const auto restore = qScopeGuard([&] {
            if (original.isNull())
                qunsetenv("HEXAGON_RESOURCE_DIR");
            else
                qputenv("HEXAGON_RESOURCE_DIR", original);
        });
        QJsonObject result;
        HelperRunner helper(storage);
        helper.run("slow.ps1", {}, [&](QJsonObject value) { result = value; }, 250);
        QTRY_VERIFY_WITH_TIMEOUT(!result.isEmpty(), 5000);
        QVERIFY(!result.value("ok").toBool());
        QVERIFY(result.value("message").toString().contains("超时"));
    }
    void uiControlsPersist() {
        QTemporaryDir dir;
        Storage s(dir.path() + "/new", dir.path() + "/empty");
        s.importLegacy();
        MainWindow w(s, true);
        w.show();
        QTest::qWait(100);
        auto min = w.findChild<QPushButton *>("minimizeButton");
        QVERIFY(min);
        auto id = min;
        auto count = w.findChildren<QWidget *>().size();
        QTest::mouseMove(min, min->rect().center());
        QTest::qWait(100);
        QCOMPARE(w.findChild<QPushButton *>("minimizeButton"), id);
        QCOMPARE(w.findChildren<QWidget *>().size(), count);
        auto font = w.findChild<QSlider *>("fontScaleSlider");
        QVERIFY(font);
        font->setValue(200);
        QTest::qWait(150);
        QCOMPARE(w.findChild<QPushButton *>("minimizeButton"), id);
    }
    void hoverPaintPersists() {
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        MainWindow w(s, true);
        w.show();
        QTest::qWait(100);
        auto pages = w.findChild<QStackedWidget *>("pages");
        QVERIFY(pages);

        for (auto name : {"minimizeButton", "closeButton", "exitButton"}) {
            auto b = w.findChild<QPushButton *>(name);
            QVERIFY(b);
            auto id = b;
            b->setAttribute(Qt::WA_UnderMouse, false);
            QEvent leave(QEvent::Leave);
            QApplication::sendEvent(b, &leave);
            auto normal = b->grab().toImage().pixelColor(15, 6);
            QElapsedTimer timer;
            timer.start();
            const auto point = b->rect().center();
            // Drive the widget directly so the test works even when the app
            // starts hidden or another application owns the desktop cursor.
            b->setAttribute(Qt::WA_UnderMouse, true);
            QEnterEvent enter(point, b->mapTo(&w, point), b->mapToGlobal(point));
            QApplication::sendEvent(b, &enter);
            QTest::qWait(60);
            auto hover = b->grab().toImage().pixelColor(15, 6);
            QVERIFY2(hover != normal, name);
            QVERIFY(timer.elapsed() < 200);
            QTest::qWait(1400);
            QCOMPARE(b->grab().toImage().pixelColor(15, 6), hover);
            QCOMPARE(w.findChild<QPushButton *>(name), id);
            b->setAttribute(Qt::WA_UnderMouse, false);
            QApplication::sendEvent(b, &leave);
        }
    }

    void codexPagingDuringAccountWork() {
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        s.settings["theme"] = "midnight";
        QJsonArray accounts;
        for (int i = 0; i < 12; ++i)
            accounts.append(QJsonObject{{"id", QString::number(i)}, {"name", QString("账号 %1").arg(i)}});
        QVERIFY(writeObject(s.file("codex_profiles.json"), {{"selected_id", "0"}, {"accounts", accounts}}));
        MainWindow w(s, true);
        w.resize(1100, 600);
        w.show();
        w.findChild<QListWidget *>("navigation")->setCurrentRow(5);
        auto pager = w.findChild<QWidget *>("codexCards");
        QVERIFY(pager);
        auto findButton = [](QWidget *parent, const QString &text) -> QPushButton * {
            for (auto button : parent->findChildren<QPushButton *>())
                if (button->text() == text)
                    return button;
            return nullptr;
        };
        auto previous = findButton(pager, "上一页");
        auto next = findButton(pager, "下一页");
        auto usage = findButton(pager, "查额度");
        auto primary = findButton(pager->parentWidget()->parentWidget(), "授权添加账号");
        QVERIFY(previous && next && usage && primary);
        QTRY_VERIFY(next->isVisible() && usage->isVisible());
        auto counter = next->parentWidget()->findChild<QLabel *>();
        QVERIFY(counter);
        const auto initialCounter = counter->text();
        QVERIFY(!previous->isEnabled());

        auto checkButtonFeedback = [&](QPushButton *button) {
            const auto point = button->rect().center();
            const auto fill = [button] { return button->grab().toImage().pixelColor(12, 6); };
            button->setAttribute(Qt::WA_UnderMouse, false);
            QEvent leave(QEvent::Leave);
            QApplication::sendEvent(button, &leave);
            const auto normal = fill();
            button->setAttribute(Qt::WA_UnderMouse, true);
            QEnterEvent enter(point, button->mapTo(&w, point), button->mapToGlobal(point));
            QApplication::sendEvent(button, &enter);
            const auto hover = fill();
            QVERIFY2(hover != normal, qPrintable(button->text()));
            QTest::mousePress(button, Qt::LeftButton, {}, point);
            QVERIFY(button->isDown());
            const auto pressed = fill();
            QVERIFY2(pressed != hover && pressed != normal, qPrintable(button->text()));
        };

        checkButtonFeedback(primary);
        QTest::mouseRelease(primary, Qt::LeftButton, {}, QPoint(-1, -1));
        QVERIFY(!w.accounts.busy);

        w.accounts.busy = true;
        emit w.accounts.changed();
        QVERIFY(!usage->isEnabled());
        QVERIFY(!primary->isEnabled());
        QVERIFY(next->isEnabled());
        checkButtonFeedback(next);
        QTest::mouseRelease(next, Qt::LeftButton);
        QVERIFY(counter->text().startsWith("2 / "));
        QVERIFY(!usage->isVisible());
        QVERIFY(previous->isEnabled());

        QTest::mouseClick(previous, Qt::LeftButton);
        QCOMPARE(counter->text(), initialCounter);
        QVERIFY(usage->isVisible());
        QVERIFY(!usage->isEnabled());
        QVERIFY(!previous->isEnabled());
        w.accounts.busy = false;
        emit w.accounts.changed();
        QVERIFY(usage->isEnabled());
        QVERIFY(primary->isEnabled());
    }

    void codexUsageUpdatesWithoutNavigation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Storage s(dir.path() + "/data", dir.path() + "/old");
        s.importLegacy();
        const QJsonObject profile{{"id", "fixture"}, {"account_id", "fixture"}, {"name", "测试账号"},
                                  {"snapshot_path", dir.path() + "/snapshot"}, {"usage", QJsonObject{{"weekly", 72}}}};
        QVERIFY(writeObject(s.file("codex_profiles.json"), {{"accounts", QJsonArray{profile}}, {"selected_id", "fixture"}}));
        const auto fixture = dir.path() + "/scripts/windows_codex_profile_helper.ps1";
        QVERIFY(writeBytes(fixture, R"(param($Action, $ActiveHome, $CodexHome, $RelatedHomes, $ResultPath)
if ($Action -ne 'usage') { exit 1 }
$result = @{ok=$true; account=@{account_id='fixture'}; usage=@{weekly=31; updated_at='2026-12-01T09:00:00Z'}}
if (Test-Path (Join-Path $PSScriptRoot 'fail')) { $result = @{ok=$false; message_code='usage_forbidden'} }
[IO.File]::WriteAllText($ResultPath, ($result | ConvertTo-Json -Depth 5))
)"));
        const auto original = qgetenv("HEXAGON_RESOURCE_DIR");
        qputenv("HEXAGON_RESOURCE_DIR", dir.path().toUtf8());
        const auto restore = qScopeGuard([original] {
            if (original.isNull())
                qunsetenv("HEXAGON_RESOURCE_DIR");
            else
                qputenv("HEXAGON_RESOURCE_DIR", original);
        });
        MainWindow w(s, true);
        w.show();
        auto nav = w.findChild<QListWidget *>("navigation");
        nav->setCurrentRow(5);
        auto pager = w.findChild<QWidget *>("codexCards");
        QVERIFY(pager);
        auto query = [&]() -> QPushButton * {
            for (auto b : pager->findChildren<QPushButton *>())
                if (b->isVisible() && b->text() == "查额度")
                    return b;
            return nullptr;
        };
        auto statusContains = [&](const QString &text) {
            for (auto l : pager->findChildren<QLabel *>())
                if (l->isVisible() && l->text().contains(text))
                    return true;
            return false;
        };
        QTRY_VERIFY(query());
        QTest::mouseClick(query(), Qt::LeftButton);
        QVERIFY(statusContains("正在查询额度"));
        QTRY_VERIFY_WITH_TIMEOUT(statusContains("上次更新"), 10000);
        auto visibleBar = [&]() -> QProgressBar * {
            for (auto bar : pager->findChildren<QProgressBar *>())
                if (bar->isVisible())
                    return bar;
            return nullptr;
        };
        QVERIFY(visibleBar());
        QCOMPARE(visibleBar()->value(), 31);
        QVERIFY(writeBytes(dir.path() + "/scripts/fail", "1"));
        QTest::mouseClick(query(), Qt::LeftButton);
        QTRY_VERIFY_WITH_TIMEOUT(statusContains("拒绝访问"), 10000);
        QCOMPARE(visibleBar()->value(), 31);
        QCOMPARE(nav->currentRow(), 5);
    }
    void notificationsExpire() {
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        MainWindow w(s, true);
        w.show();
        w.findChild<QListWidget *>("navigation")->setCurrentRow(6);
        auto notification = w.findChild<QLabel *>("notification");
        QVERIFY(notification);
        auto pages = w.findChild<QStackedWidget *>("pages");
        auto pager = w.findChild<QWidget *>("antigravityCards");
        QCoreApplication::processEvents();
        const auto initialPageGeometry = pages->geometry();
        const auto initialPagerGeometry = pager->geometry();
        emit w.accounts.message("第一次提示", false);
        QVERIFY(notification->isVisible());
        QTest::qWait(1700);
        emit w.accounts.message("最新提示", true);
        QCOMPARE(notification->property("details").toString(), QString("最新提示"));
        QTest::qWait(1500);
        QVERIFY(notification->isVisible());
        QCOMPARE(pages->geometry(), initialPageGeometry);
        QCOMPARE(pager->geometry(), initialPagerGeometry);
        w.accounts.busy = true;
        emit w.accounts.changed();
        QCoreApplication::processEvents();
        QCOMPARE(pager->geometry(), initialPagerGeometry);
        w.accounts.busy = false;
        emit w.accounts.changed();
        QTRY_VERIFY_WITH_TIMEOUT(!notification->isVisible(), 1750);
        QCOMPARE(pages->geometry(), initialPageGeometry);
        QCOMPARE(pager->geometry(), initialPagerGeometry);
        for (auto label : w.findChildren<QLabel *>())
            QVERIFY(!label->isVisible() || !label->text().contains("最新提示"));
    }

    void buttonFeedbackAcrossPages() {
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        s.settings["theme"] = "midnight";
        MainWindow w(s, true);
        w.resize(1525, 805);
        w.show();
        auto navigation = w.findChild<QListWidget *>("navigation");
        auto pages = w.findChild<QStackedWidget *>("pages");
        auto window = w.windowHandle();
        const QPoint outsideButtons(80, 5);
        for (int i = 0; i < navigation->count(); ++i) {
            navigation->setCurrentRow(i);
            QCoreApplication::processEvents();
            for (auto button : pages->currentWidget()->findChildren<QPushButton *>()) {
                if (!button->isVisible() || !button->isEnabled())
                    continue;
                const auto point = button->mapTo(&w, button->rect().center());
                QCOMPARE(w.childAt(point), button);
                QTest::mouseMove(window, outsideButtons);
                const auto fill = [button] { return button->grab().toImage().pixelColor(button->width() / 2, 4); };
                const auto normal = fill();
                QElapsedTimer elapsed;
                elapsed.start();
                QTest::mouseMove(window, point);
                const auto hover = fill();
                QTest::mousePress(window, Qt::LeftButton, {}, point);
                const auto pressed = fill();
                QTest::mouseMove(window, outsideButtons);
                QTest::mouseRelease(window, Qt::LeftButton, {}, outsideButtons);
                QVERIFY2(hover != normal, qPrintable(button->text()));
                QVERIFY2(pressed != hover && pressed != normal, qPrintable(button->text()));
                QVERIFY2(elapsed.elapsed() < 250, qPrintable(button->text()));
            }
        }
    }

    void antigravityAccountCardsFit() {
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        s.settings["theme"] = "midnight";
        s.settings["font_percent"] = 150;
        const QJsonObject defaultQuota{{"models", QJsonArray{QJsonObject{}}}};
        const QJsonObject otherQuota{{"models", QJsonArray{QJsonObject{}, QJsonObject{}}}};
        QVERIFY(writeObject(s.runtime("antigravity-proxy/accounts/index.json"),
                            {{"default_account", "default"},
                             {"selected", "default"},
                             {"entries", QJsonArray{QJsonObject{{"id", "work"}, {"name", "工作账号"},
                                                                {"email", "work@example.com"}}}},
                             {"quotas", QJsonObject{{"default", defaultQuota}, {"work", otherQuota}}}}));
        MainWindow w(s, true);
        w.resize(1525, 805);
        w.show();
        w.findChild<QListWidget *>("navigation")->setCurrentRow(6);
        auto pager = w.findChild<QWidget *>("antigravityCards");
        QVERIFY(pager);
        const auto buttons = pager->findChildren<QPushButton *>();
        auto findButton = [&](const QString &text) {
            for (auto button : buttons)
                if (button->text() == text)
                    return button;
            return static_cast<QPushButton *>(nullptr);
        };
        auto next = findButton("下一页");
        auto firstQuota = findButton("查看额度 · 1");
        auto secondQuota = findButton("查看额度 · 2");
        auto quotaDialog = w.findChild<QDialog *>();
        QVERIFY(next && firstQuota && secondQuota);
        QVERIFY(quotaDialog);
        for (const auto size : {QSize(1525, 805), QSize(1093, 566)}) {
            w.resize(size);
            QTRY_VERIFY(firstQuota->isVisible());
            QTest::qWait(30);
            if (!secondQuota->isVisible()) {
                QVERIFY(next->isVisible() && next->isEnabled());
                next->click();
                QTRY_VERIFY(secondQuota->isVisible());
            }
            const auto quotaButtonPoint = secondQuota->mapTo(&w, secondQuota->rect().center());
            QCOMPARE(w.childAt(quotaButtonPoint), secondQuota);
            QTest::mouseClick(w.windowHandle(), Qt::LeftButton, {}, quotaButtonPoint);
            QVERIFY(quotaDialog->isVisible());
            quotaDialog->hide();
            for (auto button : buttons) {
                if (!button->isVisible())
                    continue;
                for (auto parent = button->parentWidget(); parent != &w; parent = parent->parentWidget()) {
                    const QRect bounds(button->mapTo(parent, QPoint()), button->size());
                    QVERIFY2(parent->rect().contains(bounds),
                             qPrintable(QString("%1 clipped at %2px of %3px in %4")
                                            .arg(button->text())
                                            .arg(bounds.bottom() + 1)
                                            .arg(parent->height())
                                            .arg(parent->metaObject()->className())));
                }
            }
        }
    }

    void legacyPageInteractions() {
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        s.settings["theme"] = "midnight";
        const QJsonObject imported{{"id", "fixture"}, {"type", "v2"}, {"name", "工作订阅"}};
        QVERIFY(writeObject(s.file("profiles/library/index.json"),
                            {{"active_id", "fixture"}, {"subscriptions", QJsonArray{imported}}}));
        const QJsonObject first{
            {"id", "personal"}, {"name", "个人账号"}, {"usage", QJsonObject{{"weekly", 17}}}};
        const QJsonObject second{
            {"id", "work"}, {"name", "工作账号"}, {"usage", QJsonObject{{"weekly", 74}}}};
        QVERIFY(writeObject(s.file("codex_profiles.json"),
                            {{"selected_id", "personal"}, {"accounts", QJsonArray{first, second}}}));
        MainWindow w(s, true);
        w.resize(1536, 816);
        w.show();
        w.proxy.proxies["六角选择"] =
            QJsonObject{{"now", "Tokyo"}, {"all", QJsonArray{"Tokyo", "Singapore", "Osaka"}}};
        emit w.proxy.nodesChanged();
        auto navigation = w.findChild<QListWidget *>("navigation");
        auto pages = w.findChild<QStackedWidget *>("pages");
        auto buttonOnPage = [&](const QString &text) -> QPushButton * {
            for (auto button : pages->currentWidget()->findChildren<QPushButton *>())
                if (button->text() == text && button->isVisibleTo(&w))
                    return button;
            return nullptr;
        };
        QCOMPARE(w.findChild<QComboBox *>("themeChoice")->currentData().toString(), QString("midnight"));
        QTRY_VERIFY(w.findChild<QPlainTextEdit *>("dashboardLog")->isVisibleTo(&w));
        QVERIFY(w.findChild<QWidget *>("trafficPlot")->isVisibleTo(&w));
        for (int index : {0, 1, 2, 4, 5, 6, 7}) {
            navigation->setCurrentRow(index);
            QTest::qWait(90);
            if (index == 1) {
                for (const auto &text : {QString("全部测速"), QString("选择"), QString("☆ 备选")})
                    QVERIFY2(buttonOnPage(text), qPrintable(text));
                QPointer<QPushButton> original = buttonOnPage("☆ 备选");
                emit w.proxy.nodesChanged();
                QCOMPARE(buttonOnPage("☆ 备选"), original.data());
                auto filter = w.findChild<QLineEdit *>("nodeFilter");
                QVERIFY(filter);
                filter->setFocus();
                QTest::keyClicks(filter, "unmatched");
                QVERIFY(!buttonOnPage("☆ 备选"));
                filter->setText("sinGapore");
                QVERIFY(buttonOnPage("☆ 备选"));
                filter->clear();
                QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                QVERIFY(original && filter->hasFocus());
                QCOMPARE(buttonOnPage("☆ 备选"), original.data());
                navigation->setCurrentRow(0);
                navigation->setCurrentRow(1);
                QCOMPARE(buttonOnPage("☆ 备选"), original.data());
                buttonOnPage("☆ 备选")->click();
                QTRY_VERIFY(buttonOnPage("★ 备选"));
                QCOMPARE(buttonOnPage("★ 备选"), original.data());
            } else if (index == 2) {
                QVERIFY(buttonOnPage("导入 V2"));
                QVERIFY(buttonOnPage("使用中"));
            } else if (index == 4) {
                QVERIFY(buttonOnPage("选择目录"));
                QVERIFY(buttonOnPage("保存命令"));
                QVERIFY(buttonOnPage("运行 / 发送"));
            } else if (index == 5) {
                QVERIFY(buttonOnPage("授权添加账号"));
                QVERIFY(buttonOnPage("查额度"));
                QVERIFY(buttonOnPage("切换"));
            } else if (index == 6) {
                QVERIFY(buttonOnPage("选择程序"));
                QVERIFY(buttonOnPage("切换"));
                QVERIFY(buttonOnPage("查看额度"));
            } else if (index == 7) {
                QVERIFY(buttonOnPage("应用窗口"));
                QVERIFY(buttonOnPage("检查并下载最新内核"));
                QVERIFY(buttonOnPage("保存端口"));
            }
            w.grab().save(resourcePath(QString("build/legacy-ui-page-%1.png").arg(index)));
        }
    }

    void layoutBounds() {
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        MainWindow w(s, true);
        w.show();
        auto slider = w.findChild<QSlider *>("fontScaleSlider");
        auto nav = w.findChild<QListWidget *>("navigation");
        auto pages = w.findChild<QStackedWidget *>("pages");
        for (int scale : {100, 150, 200}) {
            slider->setValue(scale);
            QTest::qWait(130);
            for (auto size : {QSize(1536, 816), QSize(1280, 672), QSize(1093, 566), QSize(2048, 1104)}) {
                w.resize(size);
                QTest::qWait(30);
                QCOMPARE(w.size(), size);
                for (int page = 0; page < nav->count(); ++page) {
                    nav->setCurrentRow(page);
                    QTest::qWait(10);
                    auto current = pages->currentWidget();
                    auto verify = [&] {
                        QTest::qWait(10);
                        for (auto button : current->findChildren<QPushButton *>())
                            if (button->isVisibleTo(&w)) {
                                auto r = QRect(button->mapTo(&w, QPoint()), button->size());
                                QVERIFY2(w.rect().contains(r),
                                         qPrintable(QString("%1% %2x%3 page %4 clipped: %5 %6,%7 %8x%9")
                                                        .arg(scale)
                                                        .arg(size.width())
                                                        .arg(size.height())
                                                        .arg(page)
                                                        .arg(button->text())
                                                        .arg(r.x())
                                                        .arg(r.y())
                                                        .arg(r.width())
                                                        .arg(r.height())));
                            }
                    };
                    for (auto tabs : current->findChildren<QTabWidget *>()) {
                        for (int t = 0; t < tabs->count(); ++t) {
                            tabs->setCurrentIndex(t);
                            verify();
                        }
                        tabs->setCurrentIndex(0);
                    }
                    for (auto tabs : current->findChildren<QTabBar *>()) {
                        if (!tabs->isVisibleTo(&w) || qobject_cast<QTabWidget *>(tabs->parentWidget()))
                            continue;
                        for (int t = 0; t < tabs->count(); ++t) {
                            tabs->setCurrentIndex(t);
                            verify();
                        }
                        tabs->setCurrentIndex(0);
                    }
                    verify();
                    QVERIFY(current->findChildren<QScrollArea *>().empty());
                    if (size == QSize(1536, 816) && scale == 150)
                        w.grab().save(resourcePath(QString("build/repaired-page-%1.png").arg(page)));
                }
                QVERIFY2(nav->visualItemRect(nav->item(nav->count() - 1)).bottom() <= nav->viewport()->height(),
                         "navigation must not scroll to reach Settings");
            }
        }
    }
    void corruptMetadataPreserved() {
        QTemporaryDir dir;
        writeBytes(dir.path() + "/settings.json", "{broken");
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, Storage(dir.path(), dir.path() + "/old"));
        QCOMPARE(readBytes(dir.path() + "/settings.json"), QByteArray("{broken"));
    }
    void accountMetadataOnlyRemoval() {
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        auto path = s.runtime("antigravity-proxy/accounts");
        writeObject(path + "/index.json",
                    {{"original_visible", true},
                     {"default_account", "b"},
                     {"entries", QJsonArray{QJsonObject{{"id", "b"}, {"name", "new"}}}}});
        writeBytes(path + "/default/auth.txt", "retain");
        AccountsService accounts(s);
        accounts.removeAntigravity("default");
        QVERIFY(!accounts.antigravityIndex.value("original_visible").toBool());
        QCOMPARE(readBytes(path + "/default/auth.txt"), QByteArray("retain"));
        accounts.removeAntigravity("b");
        QCOMPARE(accounts.antigravityAccounts().size(), 1);
    }
    void nodeInteractionsWithDelayedController() {
        if (qEnvironmentVariable("HEXAGON_LIVE_CORE") != "1")
            QSKIP("Enable the local controller integration tests");
        QTcpServer controller;
        QVERIFY(controller.listen(QHostAddress::LocalHost));
        QList<QTcpSocket *> requests;
        connect(&controller, &QTcpServer::newConnection, this, [&] {
            auto socket = controller.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, &controller, [&, socket] {
                if (socket->peek(socket->bytesAvailable()).contains("\r\n\r\n")) {
                    socket->readAll();
                    requests.append(socket);
                }
            });
        });
        auto reply = [](QTcpSocket *socket, const QByteArray &json) {
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                          QByteArray::number(json.size()) + "\r\n\r\n" + json);
            socket->disconnectFromHost();
        };
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        s.importLegacy();
        s.settings["controller_port"] = controller.serverPort();
        MainWindow w(s, true);
        w.show();
        w.showPage(1);
        w.proxy.connected = true;
        emit w.proxy.changed();
        auto page = w.findChild<QStackedWidget *>("pages")->currentWidget();
        auto button = [page](const QString &text) -> QPushButton * {
            for (auto b : page->findChildren<QPushButton *>())
                if (b->text() == text && b->isVisible())
                    return b;
            return nullptr;
        };
        auto refresh = button("刷新");
        QVERIFY(refresh && refresh->isEnabled());
        refresh->click();
        QCOMPARE(refresh->text(), QString("刷新中…"));
        QVERIFY(!refresh->isEnabled());
        w.proxy.refreshNodeList();
        QTRY_COMPARE(requests.size(), 1);
        const QJsonObject group{{"all", QJsonArray{"A"}}, {"now", "A"}};
        const QJsonObject nodes{{"proxies", QJsonObject{{"Test", group}}}, {"padding", QString(80000, 'x')}};
        reply(requests.first(), QJsonDocument(nodes).toJson());
        QTRY_VERIFY(refresh->isEnabled() && button("测"));
        auto test = button("测");
        auto batch = button("全部测速");
        QVERIFY(batch);
        test->click();
        QVERIFY(!test->isEnabled() && !batch->isEnabled());
        QCOMPARE(batch->text(), QString("测速中 · 剩余 1"));
        test->click();
        QTRY_COMPARE(requests.size(), 2);
        reply(requests.last(), "{\"delay\":33}");
        QTRY_VERIFY(test->isEnabled() && batch->isEnabled());
        auto delay = page->findChild<QLabel *>("statValue");
        QVERIFY(delay);
        QCOMPARE(delay->text(), QString("33 ms"));
        batch->click();
        QTRY_COMPARE(requests.size(), 3);
        w.proxy.connected = false;
        emit w.proxy.changed();
        reply(requests.last(), "{\"delay\":99}");
        QTest::qWait(100);
        QCOMPARE(delay->text(), QString("未测速"));
        QVERIFY(!refresh->isEnabled() && !test->isEnabled());
    }
    void liveCore() {
        if (qEnvironmentVariable("HEXAGON_LIVE_CORE") != "1")
            QSKIP("Enable HEXAGON_LIVE_CORE for real Mihomo integration");
        QTemporaryDir dir;
        Storage s(dir.path(), dir.path() + "/old");
        const auto old = s.legacy;
        const QByteArray profile =
            "proxy-providers:\n  legacy:\n    type: file\n    path: ./providers/library/legacy.txt\n"
            "proxy-groups:\n  - name: Test\n    type: select\n    use: [legacy]\n"
            "rules:\n  - MATCH,DIRECT\n";
        QVERIFY(writeBytes(old + "/profiles/active.yaml", profile));
        QVERIFY(writeBytes(old + "/profiles/library/legacy.yaml", profile));
        QVERIFY(writeObject(
            old + "/profiles/library/index.json",
            {{"active_id", "legacy"},
             {"subscriptions",
              QJsonArray{QJsonObject{{"id", "legacy"}, {"type", "v2"}, {"config_file", "legacy.yaml"}}}}}));
        QVERIFY(writeBytes(old + "/runtime/providers/library/legacy.txt",
                           "ss://YWVzLTEyOC1nY206dGVzdA@127.0.0.1:12345#Imported-A\n"
                           "ss://YWVzLTEyOC1nY206dGVzdA@127.0.0.1:12346#Imported-B\n"));
        s.importLegacy();
        QTcpServer mixed, controller;
        QVERIFY(mixed.listen(QHostAddress::LocalHost, 0));
        QVERIFY(controller.listen(QHostAddress::LocalHost, 0));
        s.settings["mixed_port"] = mixed.serverPort();
        s.settings["controller_port"] = controller.serverPort();
        mixed.close();
        controller.close();
        s.settings["core_source"] = qEnvironmentVariable("HEXAGON_TEST_CORE");
        ProxyService service(s);
        const auto stopCore = qScopeGuard([&] {
            service.stop();
            if (service.process.state() != QProcess::NotRunning)
                service.process.waitForFinished(3000);
        });
        service.start();
        QTRY_VERIFY_WITH_TIMEOUT(service.connected || !service.lastError.isEmpty(), 30000);
        QVERIFY2(service.connected, qPrintable(service.lastError));
        bool done = false;
        QJsonObject version;
        service.request("/version", "GET", {}, [&](QJsonObject r) {
            version = r;
            done = true;
        });
        QTRY_VERIFY_WITH_TIMEOUT(done, 5000);
        QVERIFY(version.value("ok").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(service.proxies.contains("Test"), 5000);
        const auto group = service.proxies.value("Test").toObject().value("all").toArray();
        QCOMPARE(group, QJsonArray({"Imported-A", "Imported-B"}));
        QTcpServer origin;
        QVERIFY(origin.listen(QHostAddress::LocalHost, 0));
        connect(&origin, &QTcpServer::newConnection, &origin, [&] {
            auto socket = origin.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                socket->readAll();
                socket->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nOK");
                socket->disconnectFromHost();
            });
        });
        QNetworkAccessManager client;
        client.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(s.mixedPort())));
        auto reply =
            client.get(QNetworkRequest(QUrl(QString("http://127.0.0.1:%1/").arg(origin.serverPort()))));
        QTRY_VERIFY_WITH_TIMEOUT(reply->isFinished(), 5000);
        QCOMPARE(reply->error(), QNetworkReply::NoError);
        QCOMPARE(reply->readAll(), QByteArray("OK"));
        service.stop();
        QTRY_COMPARE_WITH_TIMEOUT(service.process.state(), QProcess::NotRunning, 5000);
    }
};
QTEST_MAIN(NativeTests)
#include "tests.moc"
