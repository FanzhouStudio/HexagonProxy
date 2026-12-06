#include "proxy.h"
#include <QtConcurrent>
#include <QDateTime>
#include <utility>
#include <QtNetwork>
#include <windows.h>
#include <wininet.h>
namespace hexagon {
static std::string s(const QString &v) {
    return v.toUtf8().toStdString();
}
static YAML::Node baseProfile() {
    auto p = YAML::Load(
        "mixed-port: 7890\nallow-lan: false\nmode: rule\nlog-level: info\nipv6: false\nunified-delay: "
        "true\ntcp-concurrent: true\nprofile: {store-selected: true}\nproxies: []\nproxy-groups: [{name: "
        "六角选择, type: select, proxies: [DIRECT]}]\nrules: [DOMAIN-SUFFIX,placeholder,DIRECT]\n");
    p["rule-providers"] = YAML::Load("hexagon-cn-domain: {type: file, behavior: domain, format: mrs, path: "
                                     "./rules/geosite-cn.mrs}\nhexagon-cn-ip: {type: file, behavior: ipcidr, "
                                     "format: mrs, path: ./rules/geoip-cn.mrs}\n");
    p["rules"] = YAML::Node(YAML::NodeType::Sequence);
    for (const auto &r : {"DOMAIN,localhost,DIRECT", "IP-CIDR,127.0.0.0/8,DIRECT,no-resolve",
                          "IP-CIDR,10.0.0.0/8,DIRECT,no-resolve", "IP-CIDR,172.16.0.0/12,DIRECT,no-resolve",
                          "IP-CIDR,192.168.0.0/16,DIRECT,no-resolve", "RULE-SET,hexagon-cn-domain,DIRECT",
                          "RULE-SET,hexagon-cn-ip,DIRECT,no-resolve", "MATCH,六角选择"})
        p["rules"].push_back(r);
    return p;
}
static QByteArray decode64(QByteArray b) {
    b.replace('-', '+');
    b.replace('_', '/');
    while (b.size() % 4)
        b += '=';
    return QByteArray::fromBase64(b);
}
YAML::Node profileFromText(const QByteArray &input) {
    auto bytes = input.trimmed();
    YAML::Node parsed;
    try {
        parsed = YAML::Load(bytes.toStdString());
        if (parsed.IsMap() && (parsed["proxies"] || parsed["proxy-providers"])) {
            if (parsed["proxies"].IsSequence() && !parsed["proxy-groups"]) {
                YAML::Node group;
                group["name"] = "六角选择";
                group["type"] = "select";
                for (const auto &node : parsed["proxies"])
                    if (node["name"].IsScalar())
                        group["proxies"].push_back(node["name"]);
                if (!group["proxies"])
                    group["proxies"].push_back("DIRECT");
                parsed["proxy-groups"].push_back(group);
            }
            if (!parsed["rules"])
                parsed["rules"].push_back(parsed["proxy-groups"].IsSequence() && parsed["proxy-groups"].size()
                                              ? "MATCH," + parsed["proxy-groups"][0]["name"].as<std::string>()
                                              : "MATCH,DIRECT");
            return parsed;
        }
    } catch (const YAML::Exception &) {
    }
    if (!bytes.contains("://"))
        bytes = decode64(bytes).trimmed();
    auto profile = baseProfile();
    YAML::Node nodes(YAML::NodeType::Sequence), names(YAML::NodeType::Sequence);
    QSet<QString> used;
    int counter = 0;
    for (auto line : QString::fromUtf8(bytes).split(QRegularExpression("[\\r\\n]+"), Qt::SkipEmptyParts)) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        auto u = QUrl(line);
        auto q = QUrlQuery(u);
        QString type = u.scheme().toLower();
        YAML::Node node;
        QString name = u.fragment(QUrl::FullyDecoded);
        if (type == "vmess") {
            auto v = QJsonDocument::fromJson(decode64(line.mid(8).toUtf8())).object();
            if (v.isEmpty())
                throw std::runtime_error("VMess 链接内容无效");
            name = v.value("ps").toString();
            node["type"] = "vmess";
            node["server"] = s(v.value("add").toString());
            node["port"] = v.value("port").toVariant().toInt();
            node["uuid"] = s(v.value("id").toString());
            node["alterId"] = v.value("aid").toVariant().toInt();
            node["cipher"] = "auto";
            const auto net = v.value("net").toString();
            if (net == "ws") {
                node["network"] = "ws";
                node["ws-opts"]["path"] = s(v.value("path").toString("/"));
                node["ws-opts"]["headers"]["Host"] = s(v.value("host").toString());
            } else if (net == "grpc") {
                node["network"] = "grpc";
                node["grpc-opts"]["grpc-service-name"] = s(v.value("path").toString());
            } else if (!net.isEmpty() && net != "tcp")
                throw std::runtime_error("暂不支持此 VMess 传输类型");
            node["tls"] = v.value("tls").toString() == "tls";
            if (!v.value("sni").toString().isEmpty())
                node["servername"] = s(v.value("sni").toString());
        } else if (type == "ss") {
            QString auth = u.userInfo();
            QString host = u.host();
            int port = u.port();
            if (host.isEmpty()) {
                auto decoded = QString::fromUtf8(decode64(line.mid(5).section('#', 0, 0).toUtf8()));
                auto address = QUrl("ss://" + decoded);
                auth = address.userInfo();
                host = address.host();
                port = address.port();
            }
            if (!auth.contains(':'))
                auth = QString::fromUtf8(decode64(auth.toUtf8()));
            if (!auth.contains(':') || host.isEmpty() || port <= 0)
                throw std::runtime_error("Shadowsocks 链接无效");
            node["type"] = "ss";
            node["server"] = s(host);
            node["port"] = port;
            node["cipher"] = s(auth.section(':', 0, 0));
            node["password"] = s(auth.section(':', 1));
            if (q.hasQueryItem("plugin"))
                throw std::runtime_error("带插件的 Shadowsocks 链接请导入完整 Mihomo YAML，避免丢失插件配置");
        } else if (type == "vless" || type == "trojan" || type == "hysteria2" || type == "hy2") {
            const bool hy = type == "hysteria2" || type == "hy2";
            node["type"] = hy ? "hysteria2" : s(type);
            node["server"] = s(u.host());
            node["port"] = u.port(hy ? 443 : 443);
            node[type == "vless" ? "uuid" : "password"] =
                s(QUrl::fromPercentEncoding(u.userInfo(QUrl::FullyEncoded).toUtf8()));
            const QString security = q.queryItemValue("security");
            if (!hy)
                node["tls"] = type == "trojan" || security == "tls" || security == "reality";
            const auto sni = q.queryItemValue("sni");
            if (!sni.isEmpty())
                node[hy ? "sni" : "servername"] = s(sni);
            node["skip-cert-verify"] =
                q.queryItemValue("insecure") == "1" || q.queryItemValue("allowInsecure") == "1";
            if (type == "vless" && !q.queryItemValue("flow").isEmpty())
                node["flow"] = s(q.queryItemValue("flow"));
            if (!q.queryItemValue("fp").isEmpty())
                node["client-fingerprint"] = s(q.queryItemValue("fp"));
            if (security == "reality") {
                node["reality-opts"]["public-key"] = s(q.queryItemValue("pbk"));
                node["reality-opts"]["short-id"] = s(q.queryItemValue("sid"));
            }
            const auto net = q.queryItemValue("type");
            if (net == "ws") {
                node["network"] = "ws";
                node["ws-opts"]["path"] = s(q.queryItemValue("path"));
                node["ws-opts"]["headers"]["Host"] = s(q.queryItemValue("host"));
            } else if (net == "grpc") {
                node["network"] = "grpc";
                node["grpc-opts"]["grpc-service-name"] = s(q.queryItemValue("serviceName"));
            } else if (!net.isEmpty() && net != "tcp")
                throw std::runtime_error("此传输类型请导入完整 Mihomo YAML");
            if (hy && !q.queryItemValue("obfs").isEmpty()) {
                node["obfs"] = s(q.queryItemValue("obfs"));
                node["obfs-password"] = s(q.queryItemValue("obfs-password"));
            }
        } else
            throw std::runtime_error(QString("无法识别的节点协议：%1").arg(type).toStdString());
        if (name.isEmpty())
            name = QString("节点 %1").arg(++counter);
        while (used.contains(name))
            name += " ·";
        used.insert(name);
        node["name"] = s(name);
        node["udp"] = true;
        nodes.push_back(node);
        names.push_back(s(name));
    }
    if (nodes.size() == 0)
        throw std::runtime_error("未找到有效节点或 Mihomo 配置");
    profile["proxies"] = nodes;
    profile["proxy-groups"][0]["proxies"] = names;
    return profile;
}
QByteArray makeRuntimeProfile(const QByteArray &source, int mixed, int controller, const QString &secret,
                              bool tun, const QJsonObject &routing, const QString &mode) {
    if (mixed < 1024 || mixed > 65535 || controller < 1024 || controller > 65535 || mixed == controller)
        throw std::runtime_error("代理端口和控制端口必须不同，范围为 1024～65535");
    auto p = source.isEmpty() ? baseProfile() : profileFromText(source);
    p["mixed-port"] = mixed;
    p["external-controller"] = s(QString("127.0.0.1:%1").arg(controller));
    p["secret"] = s(secret);
    p["allow-lan"] = false;
    p["find-process-mode"] = "always";
    if (!mode.isEmpty())
        p["mode"] = s(mode);
    p["tun"]["enable"] = tun;
    if (tun) {
        p["tun"]["stack"] = "mixed";
        p["tun"]["auto-route"] = true;
        p["tun"]["auto-detect-interface"] = true;
        p["tun"]["dns-hijack"].push_back("any:53");
        p["dns"]["enable"] = true;
        if (!p["dns"]["enhanced-mode"])
            p["dns"]["enhanced-mode"] = "fake-ip";
        if (!p["dns"]["nameserver"]) {
            p["dns"]["nameserver"].push_back("https://dns.alidns.com/dns-query");
            p["dns"]["nameserver"].push_back("https://1.1.1.1/dns-query");
        }
    }
    YAML::Node rules(YAML::NodeType::Sequence);
    QString routingGroup = "DIRECT";
    if (p["proxy-groups"].IsSequence())
        for (const auto &group : p["proxy-groups"]) {
            if (!group["name"].IsScalar())
                continue;
            const auto name = QString::fromStdString(group["name"].as<std::string>());
            if (routingGroup == "DIRECT" || name == "六角选择")
                routingGroup = name;
            if (name == "六角选择")
                break;
        }
    for (const auto &rule : {"DOMAIN,localhost,DIRECT", "IP-CIDR,127.0.0.0/8,DIRECT,no-resolve",
                             "IP-CIDR6,::1/128,DIRECT,no-resolve"})
        rules.push_back(rule);
    if (routing.value("enabled").toBool(true))
        for (const auto &value : routing.value("rules").toArray()) {
            auto r = value.toObject();
            auto process = r.value("process_name").toString();
            if (r.value("enabled").toBool(true) && !process.isEmpty() && !process.contains(',') &&
                !process.contains('\n'))
                rules.push_back(s("PROCESS-NAME," + process + "," +
                                  (r.value("target") == "direct" ? QString("DIRECT") : routingGroup)));
        }
    if (p["rules"].IsSequence())
        for (const auto &r : p["rules"])
            rules.push_back(r);
    else
        rules.push_back("MATCH,DIRECT");
    p["rules"] = rules;
    YAML::Emitter out;
    out << p;
    return QByteArray(out.c_str());
}

using PreparedProfile = QPair<QByteArray, QString>;

static PreparedProfile prepareRuntimeProfile(const QString &rules, const QByteArray &source,
                                             const QJsonObject &routing, int mixed, int controller,
                                             const QString &secret, bool tun, const QString &mode = {}) {
    try {
        for (const auto &name : {"geosite-cn.mrs", "geoip-cn.mrs"}) {
            const auto target = QDir(rules).filePath(name);
            if (!QFile::exists(target)) {
                QString error;
                const auto data = readBytes(resourcePath("third_party/meta-rules-dat/" + QString(name)));
                if (data.isEmpty() || !writeBytes(target, data, &error))
                    return {{}, "本地路由资源缺失：" + QString(name) + " " + error};
            }
        }
        return {makeRuntimeProfile(source, mixed, controller, secret, tun, routing, mode), {}};
    } catch (const std::exception &e) {
        return {{}, QString::fromUtf8(e.what())};
    }
}
ProxyService::ProxyService(Storage &storage, QObject *parent)
    : QObject(parent), store(storage), api(this), downloads(this), process(this), poll(this),
      failoverTimer(this) {
    hiddenProcess(&process);
    process.setWorkingDirectory(store.runtime());
    connect(&process, &QProcess::readyReadStandardError, this, [this] {
        coreOutput += QString::fromUtf8(process.readAllStandardError());
        coreOutput = coreOutput.right(6000);
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this] {
        const auto text = QString::fromUtf8(process.readAllStandardOutput());
        coreOutput = (coreOutput + text).right(6000);
    });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            busy = false;
            fail("内核无法启动：" + process.errorString());
        }
    });
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        const bool crashed = wantRunning;
        connected = false;
        busy = false;
        setSystemProxy(false);
        emit changed();
        if (crashed)
            fail(QString("内核退出（%1）：%2").arg(code).arg(coreOutput.right(1800)));
    });
    connect(&poll, &QTimer::timeout, this, &ProxyService::refresh);
    poll.setInterval(2000);
    auto failover = readObject(store.file("node_failover.json"));
    failoverTimer.setInterval(
        qBound(5, failover.value("settings").toObject().value("probe_interval_sec").toInt(10), 300) * 1000);
    connect(&failoverTimer, &QTimer::timeout, this, &ProxyService::checkFailover);
    connect(&subscriptionTimer, &QTimer::timeout, this, &ProxyService::updateDueSubscription);
    subscriptionTimer.start(5000);
    if (!store.settings.contains("controller_secret")) {
        store.settings["controller_secret"] = randomId();
        store.saveSettings();
    }
}
QString ProxyService::corePath() const {
    return store.runtime("mihomo.exe");
}
QString ProxyService::pendingCorePath() const {
    return store.runtime("mihomo.pending.exe");
}
bool ProxyService::hasPendingCore() const {
    return QFileInfo(pendingCorePath()).isFile();
}
// Source and destination are on the same volume. A sharing violation leaves the current core intact.
static bool moveCore(const QString &source, const QString &destination, bool replace) {
    return MoveFileExW(reinterpret_cast<LPCWSTR>(source.utf16()),
                       reinterpret_cast<LPCWSTR>(destination.utf16()),
                       MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0));
}
QString ProxyService::controlSecret() const {
    return store.settings.value("controller_secret").toString();
}
void ProxyService::fail(const QString &m) {
    if (subscriptionRecovery && subscriptionRecovery->starting && !connected && !busy)
        completeSubscriptionRecovery(m);
    lastError = m;
    emit errorOccurred(m);
    emit logged(m);
    emit changed();
}
void ProxyService::start(bool useSystemProxy) {
    if (busy || updatingSubscription || downloading || installingBundle || applyingPending ||
        process.state() != QProcess::NotRunning)
        return;
    QTcpServer a, b;
    if (!a.listen(QHostAddress::LocalHost, store.mixedPort()) ||
        !b.listen(QHostAddress::LocalHost, store.controllerPort())) {
        fail(QString("代理端口 %1 或控制端口 %2 已被占用，请先断开旧版代理后重试。")
                 .arg(store.mixedPort())
                 .arg(store.controllerPort()));
        return;
    }
    if (tunEnabled) {
        BOOL admin = FALSE;
        SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
        PSID group = nullptr;
        if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID, DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0,
                                     0, 0, &group)) {
            CheckTokenMembership(nullptr, group, &admin);
            FreeSid(group);
        }
        if (!admin) {
            fail("TUN 需要管理员权限，请以管理员身份启动 HexagonProxy。");
            return;
        }
    }
    enableSystemProxyOnConnect = useSystemProxy && !tunEnabled;
    busy = true;
    const auto epoch = ++generation;
    nodesLoaded = false;
    nodeRequestPending = false;
    trafficRequestPending = false;
    lastError.clear();
    emit changed();
    QDir().mkpath(store.runtime());
    if (hasPendingCore()) {
        applyingPending = true;
        setCoreStatus("正在启用已下载的更新…");
        const auto pending = pendingCorePath();
        runProcess(
            this, pending, {"-v"},
            [this, epoch, pending](int code, QByteArray out, QByteArray) {
                applyingPending = false;
                if (epoch != generation)
                    return;
                if (code || !out.toLower().contains("mihomo")) {
                    QFile::remove(pending);
                    setCoreStatus("待启用的内核验证失败，继续使用原内核。");
                } else if (!moveCore(pending, corePath(), true)) {
                    setCoreStatus("当前内核文件被占用，保留更新供下次启动时重试。");
                    if (!QFileInfo(corePath()).isFile()) {
                        busy = false;
                        fail("无法启用暂存的 Mihomo 内核，请检查运行目录的访问权限。");
                        return;
                    }
                } else {
                    setCoreStatus("已启用更新：" + QString::fromUtf8(out).section('\n', 0, 0).trimmed());
                }
                prepareInstalledCore(epoch);
            },
            10000);
        return;
    }
    prepareInstalledCore(epoch);
}
void ProxyService::prepareInstalledCore(quint64 epoch) {
    if (!QFile::exists(corePath())) {
        auto source = store.settings.value("core_source").toString();
        if (source.isEmpty() || !QFileInfo(source).isFile()) {
            beginBundleInstall(false, epoch);
            return;
        }
        auto temp = std::make_shared<QTemporaryDir>(store.runtime("core-import-XXXXXX"));
        const auto candidate = temp->filePath("legacy.exe");
        auto watcher = new QFutureWatcher<bool>(this);
        connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, epoch, temp, candidate] {
            bool ok = watcher->result();
            watcher->deleteLater();
            if (epoch != generation)
                return;
            if ((ok && moveCore(candidate, corePath(), false)) || QFileInfo(corePath()).isFile())
                launchPrepared();
            else
                beginBundleInstall(false, epoch);
        });
        watcher->setFuture(QtConcurrent::run([source, temp, candidate] {
            return temp->isValid() && QFileInfo(source).size() > 0 && QFile::copy(source, candidate);
        }));
    } else
        launchPrepared();
}
void ProxyService::launchPrepared() {
    auto watcher = new QFutureWatcher<PreparedProfile>(this);
    connect(watcher, &QFutureWatcher<PreparedProfile>::finished, this, [this, watcher, epoch = generation] {
        const auto [yaml, failure] = watcher->result();
        watcher->deleteLater();
        if (epoch != generation)
            return;
        QString error;
        if (!failure.isEmpty() || !writeBytes(store.runtime("native.yaml"), yaml, &error)) {
            busy = false;
            fail(failure.isEmpty() ? error : failure);
            return;
        }
        runProcess(this, corePath(), {"-t", "-d", store.runtime(), "-f", store.runtime("native.yaml")},
                   [this, epoch](int code, QByteArray out, QByteArray err) {
                       if (epoch != generation)
                           return;
                       if (code != 0) {
                           busy = false;
                           fail("配置校验失败：" + QString::fromUtf8(out + err).right(2000));
                           return;
                       }
                       coreOutput.clear();
                       wantRunning = true;
                       healthFailures = 0;
                       try {
                           const auto configured = YAML::Load(readBytes(store.runtime("native.yaml")).constData());
                           mode = QString::fromStdString(configured["mode"].as<std::string>("rule"));
                       } catch (const YAML::Exception &) {
                           mode = "rule";
                       }
                       process.start(corePath(), {"-d", store.runtime(), "-f", store.runtime("native.yaml")});
                       poll.start();
                       QTimer::singleShot(400, this, &ProxyService::refresh);
                   });
    });
    watcher->setFuture(QtConcurrent::run([rules = store.runtime("rules"), source = store.file("profiles/active.yaml"),
                                          routing = store.file("application_routing.json"), mixed = store.mixedPort(),
                                          controller = store.controllerPort(), secret = controlSecret(), tun = tunEnabled] {
        return prepareRuntimeProfile(rules, readBytes(source), readObject(routing), mixed, controller, secret, tun);
    }));
}
void ProxyService::stop() {
    if (subscriptionRecovery)
        completeSubscriptionRecovery("重新连接已取消。");
    enableSystemProxyOnConnect = false;
    ++generation;
    const auto epoch = generation;
    wantRunning = false;
    poll.stop();
    failoverTimer.stop();
    probePending = false;
    nodeFailures = 0;
    setSystemProxy(false);
    connected = false;
    busy = false;
    if (process.state() != QProcess::NotRunning) {
        process.terminate();
        QTimer::singleShot(2000, &process, [this, epoch] {
            if (generation == epoch && process.state() != QProcess::NotRunning)
                process.kill();
        });
    }
    emit changed();
}
void ProxyService::shutdown() {
    subscriptionTimer.stop();
    stop();
}
void ProxyService::request(const QString &endpoint, const QByteArray &method, const QJsonObject &body,
                           JsonCallback cb) {
    api.request(
        QUrl(QString("http://127.0.0.1:%1%2").arg(store.controllerPort()).arg(endpoint)), method,
        body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson(QJsonDocument::Compact),
        {{"Authorization", "Bearer " + controlSecret().toUtf8()}, {"Content-Type", "application/json"}},
        [this, cb = std::move(cb)](QByteArray data, QString error) {
            const bool large = data.size() > 64 * 1024;
            auto parse = [data = std::move(data), error = std::move(error)] {
                auto value = QJsonDocument::fromJson(data).object();
                value["ok"] = error.isEmpty();
                if (!error.isEmpty())
                    value["message"] = error;
                return value;
            };
            if (!large) {
                cb(parse());
                return;
            }
            auto watcher = new QFutureWatcher<QJsonObject>(this);
            connect(watcher, &QFutureWatcher<QJsonObject>::finished, this, [watcher, cb] {
                watcher->deleteLater();
                cb(watcher->result());
            });
            watcher->setFuture(QtConcurrent::run(std::move(parse)));
        });
}
void ProxyService::refresh() {
    if (process.state() == QProcess::NotRunning)
        return;
    request("/version", "GET", {}, [this, epoch = generation](QJsonObject v) {
        if (epoch != generation || !wantRunning || process.state() == QProcess::NotRunning)
            return;
        if (!v.value("ok").toBool()) {
            if (++healthFailures > 8) {
                busy = false;
                fail("控制接口尚未就绪：" + v.value("message").toString() + "\n" + coreOutput.right(700));
            }
            return;
        }
        healthFailures = 0;
        if (!connected) {
            connected = true;
            failoverTimer.start();
            busy = false;
            if (std::exchange(enableSystemProxyOnConnect, false)) {
                QString error;
                if (!setSystemProxy(true, &error))
                    fail("内核已启动，Windows 系统代理未接通：" + error);
            }
            emit logged("Mihomo 控制接口已连接");
            if (subscriptionRecovery)
                completeSubscriptionRecovery();
            emit changed();
        }
        if (!nodesLoaded)
            refreshNodeList();
    });
    if (connected && !trafficRequestPending) {
        trafficRequestPending = true;
        request("/connections", "GET", {}, [this, epoch = generation](QJsonObject c) {
            if (epoch != generation)
                return;
            trafficRequestPending = false;
            if (connected && c.value("ok").toBool()) {
                connections = c;
                emit trafficChanged(c);
            }
        });
    }
}
void ProxyService::refreshNodeList() {
    if (!connected || nodeRequestPending)
        return;
    nodeRequestPending = true;
    request("/proxies", "GET", {}, [this, epoch = generation, revision = nodeListRevision](QJsonObject p) {
        if (epoch != generation || revision != nodeListRevision)
            return;
        nodeRequestPending = false;
        if (!connected)
            return;
        if (!p.value("ok").toBool() || !p.value("proxies").isObject()) {
            emit nodeListFinished(p.value("message").toString("未收到有效的节点列表"));
            return;
        }
        nodesLoaded = true;
        auto updated = p.value("proxies").toObject();
        if (updated != proxies) {
            proxies = updated;
            emit nodesChanged();
        }
        emit nodeListFinished({});
    });
}
void ProxyService::setMode(const QString &value) {
    if (updatingSubscription || !QStringList{"rule", "global", "direct"}.contains(value))
        return;
    request("/configs", "PATCH", {{"mode", value}}, [this, value](QJsonObject r) {
        if (r.value("ok").toBool()) {
            mode = value;
            emit changed();
        } else
            fail(r.value("message").toString());
    });
}
void ProxyService::selectNode(const QString &group, const QString &node) {
    if (updatingSubscription)
        return;
    request("/proxies/" + QString::fromLatin1(QUrl::toPercentEncoding(group)), "PUT", {{"name", node}},
            [this, group, node](QJsonObject r) {
                if (!r.value("ok").toBool()) {
                    fail(r.value("message").toString());
                    return;
                }
                auto p = proxies.value(group).toObject();
                p["now"] = node;
                proxies[group] = p;
                emit nodesChanged();
                emit logged("已切换节点：" + node);
            });
}
void ProxyService::testNode(const QString &name, JsonCallback cb) {
    request("/proxies/" + QString::fromLatin1(QUrl::toPercentEncoding(name)) +
                "/delay?timeout=6000&url=https%3A%2F%2Fwww.gstatic.com%2Fgenerate_204",
            "GET", {}, std::move(cb));
}
void ProxyService::toggleBackup(const QString &group, const QString &node) {
    if (group.isEmpty() || node.isEmpty())
        return;
    auto state = readObject(store.file("node_failover.json"));
    auto items = state.value("backups").toArray();
    bool removed = false;
    for (qsizetype i = 0; i < items.size(); ++i) {
        auto item = items[i].toObject();
        if (item.value("group") == group && item.value("node") == node) {
            items.removeAt(i);
            removed = true;
            break;
        }
    }
    if (!removed)
        items.append(QJsonObject{{"group", group}, {"node", node}});
    state["backups"] = items;
    QString e;
    if (!writeObject(store.file("node_failover.json"), state, &e))
        fail(e);
    else
        emit nodesChanged();
}
void ProxyService::checkFailover() {
    auto state = readObject(store.file("node_failover.json"));
    if (!connected || updatingSubscription || probePending || !state.value("enabled").toBool(true) ||
        mode == "direct")
        return;
    if (lastSwitch.isValid() &&
        lastSwitch.elapsed() < state.value("settings").toObject().value("cooldown_sec").toInt(30) * 1000)
        return;
    QString group = mode == "global" ? "GLOBAL" : "六角选择";
    if (!proxies.contains(group))
        return;
    auto current = proxies.value(group).toObject().value("now").toString();
    if (current.isEmpty() || current == "DIRECT" || current == "REJECT")
        return;
    probePending = true;
    auto epoch = generation;
    testNode(current, [this, state, group, current, epoch](QJsonObject result) {
        probePending = false;
        if (epoch != generation || proxies.value(group).toObject().value("now").toString() != current)
            return;
        if (result.value("ok").toBool() && result.value("delay").toInt() > 0) {
            nodeFailures = 0;
            return;
        }
        if (++nodeFailures < state.value("settings").toObject().value("failure_threshold").toInt(2))
            return;
        QStringList candidates;
        for (auto value : state.value("backups").toArray()) {
            auto b = value.toObject();
            if (b.value("group") == group && b.value("node") != current)
                candidates << b.value("node").toString();
        }
        if (candidates.isEmpty()) {
            emit logged("当前节点连续探测失败；请在节点页标记备选节点");
            nodeFailures = 0;
            return;
        }
        probePending = true;
        tryBackup(candidates, 0, group, current, epoch);
    });
}
void ProxyService::tryBackup(QStringList candidates, int index, QString group, QString current,
                             quint64 epoch) {
    if (index >= candidates.size() || epoch != generation || !connected ||
        proxies.value(group).toObject().value("now").toString() != current) {
        probePending = false;
        nodeFailures = 0;
        return;
    }
    auto candidate = candidates[index];
    testNode(candidate, [this, candidates, index, group, current, epoch, candidate](QJsonObject result) {
        if (epoch != generation) {
            probePending = false;
            return;
        }
        int delay = result.value("delay").toInt();
        if (result.value("ok").toBool() && delay > 0 && delay <= 5000) {
            probePending = false;
            nodeFailures = 0;
            lastSwitch.start();
            if (proxies.value(group).toObject().value("now").toString() == current) {
                selectNode(group, candidate);
                emit logged("自动故障切换：" + candidate);
            }
            return;
        }
        tryBackup(candidates, index + 1, group, current, epoch);
    });
}
bool ProxyService::setSystemProxy(bool enable, QString *error) {
    if (!enable && !systemEnabled)
        return true;
    if (enable && !connected) {
        if (error)
            *error = "请先连接代理";
        return false;
    }
    if (enable && tunEnabled) {
        if (error)
            *error = "TUN 与系统代理互斥，请先停用 TUN";
        return false;
    }
    QSettings reg("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings",
                  QSettings::NativeFormat);
    if (enable) {
        if (!systemEnabled) {
            QJsonObject backup;
            for (const auto &k : {"ProxyEnable", "ProxyServer", "ProxyOverride"})
                backup[k] = QJsonObject{{"exists", reg.contains(k)},
                                        {"value", QJsonValue::fromVariant(reg.value(k))}};
            if (!writeObject(store.file("native-proxy-backup.json"), backup, error))
                return false;
        }
        reg.setValue("ProxyEnable", 1);
        reg.setValue("ProxyServer", QString("127.0.0.1:%1").arg(store.mixedPort()));
        reg.setValue("ProxyOverride", "<local>;localhost;127.*;10.*;192.168.*");
    } else if (systemEnabled) {
        const QString ours = QString("127.0.0.1:%1").arg(store.mixedPort());
        if (reg.value("ProxyServer").toString() == ours) {
            const auto backup = readObject(store.file("native-proxy-backup.json"));
            for (const auto &k : {"ProxyEnable", "ProxyServer", "ProxyOverride"}) {
                auto item = backup.value(k).toObject();
                if (item.value("exists").toBool()) {
                    const auto value = item.value("value");
                    if (QLatin1StringView(k) == "ProxyEnable")
                        reg.setValue(k, value.toInt());
                    else
                        reg.setValue(k, value.toString());
                } else
                    reg.remove(k);
            }
        }
    }
    reg.sync();
    if (reg.status() != QSettings::NoError) {
        if (error)
            *error = "Windows 代理设置写入失败";
        return false;
    }
    systemEnabled = enable;
    InternetSetOptionW(nullptr, INTERNET_OPTION_SETTINGS_CHANGED, nullptr, 0);
    InternetSetOptionW(nullptr, INTERNET_OPTION_REFRESH, nullptr, 0);
    emit changed();
    return true;
}
QJsonObject ProxyService::subscriptions() const {
    return readObject(store.file("profiles/library/index.json"));
}
void ProxyService::importSubscription(const QString &name, const QString &source) {
    if (subscriptionBusy()) {
        fail("请等待当前订阅操作完成后再导入。");
        return;
    }
    auto save = [this, name, source](QByteArray text, QString error) {
        if (subscriptionBusy()) {
            fail("请等待当前订阅操作完成后再导入。");
            return;
        }
        if (!error.isEmpty()) {
            fail(error);
            return;
        }
        try {
            auto p = profileFromText(text);
            YAML::Emitter out;
            out << p;
            auto index = subscriptions();
            auto items = index.value("subscriptions").toArray();
            QString id = randomId();
            QJsonObject item{{"id", id},
                             {"name", name.isEmpty() ? QString("订阅 %1").arg(items.size() + 1) : name},
                             {"type", source.startsWith("http") ? "http" : "local"},
                             {"url", source.startsWith("http") ? source : QString()},
                             {"config_file", id + ".yaml"}};
            QString e;
            if (!writeBytes(store.file("profiles/library/" + id + ".yaml"), QByteArray(out.c_str()), &e))
                throw std::runtime_error(e.toStdString());
            items.append(item);
            index["subscriptions"] = items;
            if (!writeObject(store.file("profiles/library/index.json"), index, &e))
                throw std::runtime_error(e.toStdString());
            emit subscriptionsChanged();
            if (!busy && process.state() == QProcess::NotRunning)
                activateSubscription(id);
            else {
                emit logged("已导入订阅，可手动切换。");
                emit subscriptionApplied("已导入订阅，可手动切换。");
            }
        } catch (const std::exception &e) {
            fail(QString::fromUtf8(e.what()));
        }
    };
    if (source.startsWith("https://") || source.startsWith("http://"))
        downloads.get(QUrl(source), save, 60000, true);
    else
        save(QFile::exists(source) ? readBytes(source) : source.toUtf8(), {});
}
static QJsonObject subscriptionItem(const QJsonObject &index, const QString &id) {
    for (const auto &value : index.value("subscriptions").toArray())
        if (value.toObject().value("id") == id)
            return value.toObject();
    return {};
}

static QString libraryFile(const Storage &store, const QJsonObject &item) {
    const auto file = item.value("config_file").toString();
    return file.isEmpty() || QFileInfo(file).fileName() != file || file == "." || file == ".."
               ? QString() : store.file("profiles/library/" + file);
}

static void updateSubscriptionItem(QJsonObject &index, const QJsonObject &item) {
    auto items = index.value("subscriptions").toArray();
    for (qsizetype i = 0; i < items.size(); ++i) {
        if (items[i].toObject().value("id") == item.value("id")) {
            items[i] = item;
            break;
        }
    }
    index["subscriptions"] = items;
}

static bool saveSubscriptionFiles(const QList<QPair<QString, QByteArray>> &files, QString &error) {
    QList<std::optional<QByteArray>> previous;
    for (const auto &[path, data] : files) {
        QFile file(path);
        if (!file.exists()) {
            previous.append(std::nullopt);
        } else {
            if (!file.open(QIODevice::ReadOnly)) {
                error = file.errorString();
                return false;
            }
            previous.append(file.readAll());
            if (file.error() != QFileDevice::NoError) {
                error = file.errorString();
                return false;
            }
        }
    }
    for (qsizetype i = 0; i < files.size(); ++i) {
        if (writeBytes(files[i].first, files[i].second, &error))
            continue;
        while (i > 0) {
            --i;
            const auto &path = files[i].first;
            const auto &old = previous[i];
            if (!(old ? writeBytes(path, *old) : QFile::remove(path)))
                error += "\n无法恢复 " + QFileInfo(path).fileName();
        }
        return false;
    }
    return true;
}

void ProxyService::showSubscriptionStatus(const QString &id, SubscriptionStatus status) {
    subscriptionStatuses.insert(id, std::move(status));
    emit subscriptionStatusChanged(id);
}

static QString subscriptionProblem(QString message) {
    // Download and validation diagnostics can include the subscription URL and its access token.
    static const QRegularExpression url(R"([a-zA-Z][a-zA-Z0-9+.-]*://[^\s'"<>]+)");
    return message.trimmed().replace(url, "[链接已隐藏]");
}

void ProxyService::finishSubscription(const QString &message, bool success, bool automatic, const QString &outcome) {
    const auto id = std::exchange(subscriptionOperationId, {});
    if (automatic && !success)
        subscriptionRetryAt[id] = QDateTime::currentSecsSinceEpoch() + 300;
    if (success) {
        showSubscriptionStatus(id, {message, {}});
    } else {
        const auto result = outcome.isEmpty() ? QString("已保留原配置，未应用新订阅。") : outcome;
        showSubscriptionStatus(id, {result, subscriptionProblem(message), true});
    }
    updatingSubscription = false;
    emit subscriptionsChanged();
    emit changed();
    if (automatic) {
        emit logged(success ? message : subscriptionProblem(message) + " " + outcome);
    } else if (success) {
        emit logged(message);
        emit subscriptionApplied(message);
    } else {
        fail(subscriptionProblem(message) + (outcome.isEmpty() ? QString() : "\n" + outcome));
    }
}

void ProxyService::completeSubscriptionRecovery(const QString &error) {
    const auto recovery = std::exchange(subscriptionRecovery, std::nullopt).value();
    const QString result = error.isEmpty() ? "已用原订阅重新连接。" : "已保留原订阅，重新连接失败。";
    auto detail = subscriptionProblem(recovery.error);
    if (!error.isEmpty())
        detail += "\n" + subscriptionProblem(error);
    showSubscriptionStatus(recovery.id, {result, detail, true});
}

void ProxyService::reloadSubscriptionConfig(const QByteArray &yaml, std::function<void(int, QString)> complete) {
    QNetworkRequest request(QUrl(QString("http://127.0.0.1:%1/configs?force=true").arg(store.controllerPort())));
    request.setRawHeader("Authorization", "Bearer " + controlSecret().toUtf8());
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    const QJsonObject body{{"payload", QString::fromUtf8(yaml)}};
    auto reply = api.manager.put(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QTimer::singleShot(30000, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [reply, complete = std::move(complete)] {
        int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString message;
        if (status != 204 || reply->error() != QNetworkReply::NoError) {
            const auto data = reply->isOpen() ? reply->readAll() : QByteArray();
            message = QJsonDocument::fromJson(data).object().value("message").toString(reply->errorString());
            if (status == 204)
                status = 0;
        }
        reply->deleteLater();
        complete(status, message);
    });
}

void ProxyService::recoverSubscriptionConfig(quint64 epoch, const QByteArray &previous, QString error,
                                              bool automatic, bool reloadUncertain) {
    showSubscriptionStatus(subscriptionOperationId, {"正在恢复原订阅…", subscriptionProblem(error), true});
    auto complete = [this, epoch, error, automatic](bool restored) {
        if (epoch != generation) {
            finishSubscription("订阅操作已取消", false, automatic);
            return;
        }
        if (restored && process.state() == QProcess::Running) {
            finishSubscription(error, false, automatic, "已恢复原来的运行配置。");
            refreshNodeList();
            return;
        }
        const bool useSystemProxy = systemEnabled || enableSystemProxyOnConnect;
        const auto restartEpoch = generation + 1;
        auto restart = [this, restartEpoch, useSystemProxy] {
            if (generation != restartEpoch || !subscriptionRecovery)
                return;
            subscriptionRecovery->starting = true;
            start(useSystemProxy);
            if (subscriptionRecovery && !busy && process.state() == QProcess::NotRunning)
                completeSubscriptionRecovery("内核无法启动，请重试连接。");
        };
        if (process.state() != QProcess::NotRunning)
            connect(&process, &QProcess::finished, this, [this, restart] {
                QTimer::singleShot(0, this, restart);
            }, Qt::SingleShotConnection);
        else
            QTimer::singleShot(0, this, restart);
        const auto id = subscriptionOperationId;
        stop();
        finishSubscription(error, false, automatic, "已保留原订阅，正在重新连接…");
        subscriptionRecovery = SubscriptionRecovery{id, error};
    };
    // A timed-out write may still be running in the controller. Restart with the saved config in that case.
    if (reloadUncertain || process.state() != QProcess::Running) {
        complete(false);
        return;
    }
    reloadSubscriptionConfig(previous, [complete](int status, const QString &) { complete(status == 204); });
}

void ProxyService::applySubscription(QString id, QByteArray source, bool refresh, bool automatic) {
    auto index = subscriptions();
    auto item = subscriptionItem(index, id);
    const auto path = libraryFile(store, item);
    if (item.isEmpty() || path.isEmpty() || source.isEmpty()) {
        finishSubscription("无法读取订阅配置", false, automatic);
        return;
    }
    const bool apply = !refresh || index.value("active_id") == id;
    const bool live = apply && connected;
    const auto epoch = generation;
    const auto name = item.value("name").toString("订阅");
    const auto runtimePath = store.runtime("native.yaml");
    auto previous = live ? readBytes(runtimePath) : QByteArray();
    if (live && previous.isEmpty()) {
        finishSubscription("无法备份当前运行配置，已取消订阅操作", false, automatic);
        return;
    }
    if (live) {
        try {
            auto p = YAML::Load(previous.constData());
            p["mode"] = s(mode);
            previous = QByteArray::fromStdString(YAML::Dump(p));
        } catch (const std::exception &) {
            finishSubscription("无法读取当前运行配置，已取消订阅操作", false, automatic);
            return;
        }
    }
    auto commit = [this, index, item, id, source, path, name, runtimePath, apply, live, refresh, automatic,
                   epoch, previous](const QByteArray &runtime) mutable {
        if (epoch != generation || (live && process.state() != QProcess::Running)) {
            if (live && epoch == generation) {
                recoverSubscriptionConfig(epoch, previous, "内核在应用订阅时退出。", automatic, true);
                return;
            }
            finishSubscription("订阅操作已取消", false, automatic);
            return;
        }
        if (!live)
            showSubscriptionStatus(id, {"正在保存订阅…", {}});
        QList<QPair<QString, QByteArray>> files;
        if (refresh) {
            const auto minutes = item.value("update_interval_minutes").toInt();
            const auto now = QDateTime::currentSecsSinceEpoch();
            item["last_success_at"] = now;
            item["next_update_at"] = minutes > 0 ? now + qint64(minutes) * 60 : 0;
            updateSubscriptionItem(index, item);
            files.append({path, source});
        }
        if (apply) {
            index["active_id"] = id;
            files.append({store.file("profiles/active.yaml"), source});
        }
        if (live)
            files.append({runtimePath, runtime});
        files.append({store.file("profiles/library/index.json"), QJsonDocument(index).toJson()});
        QString error;
        if (!saveSubscriptionFiles(files, error)) {
            const auto message = "保存订阅失败：" + error;
            if (live)
                recoverSubscriptionConfig(epoch, previous, message, automatic, false);
            else
                finishSubscription(message, false, automatic, "保存失败，未切换订阅。");
            return;
        }
        subscriptionRetryAt.remove(id);
        if (live) {
            ++nodeListRevision;
            nodeRequestPending = false;
            nodesLoaded = false;
            connections = {};
            nodeFailures = 0;
        }
        const QString action = refresh ? "订阅已刷新：" : "已选择订阅：";
        finishSubscription(action + name + (live ? "，已生效" : apply ? "，连接时生效" : ""), true, automatic);
        if (live)
            refreshNodeList();
    };
    if (!apply || (!live && !QFileInfo(corePath()).isFile())) {
        // The first connection will install the bundled core and validate its configuration.
        try {
            profileFromText(source);
        } catch (const std::exception &e) {
            finishSubscription("配置校验失败：" + QString::fromUtf8(e.what()), false, automatic);
            return;
        }
        commit({});
        return;
    }
    auto watcher = new QFutureWatcher<PreparedProfile>(this);
    connect(watcher, &QFutureWatcher<PreparedProfile>::finished, this,
            [this, watcher, commit, epoch, live, previous, automatic]() mutable {
        const auto [runtime, failure] = watcher->result();
        watcher->deleteLater();
        auto temp = std::make_shared<QTemporaryDir>(store.runtime("subscription-XXXXXX"));
        QString error;
        const auto candidate = temp->filePath("candidate.yaml");
        if (epoch != generation || (live && !connected)) {
            finishSubscription("订阅操作已取消", false, automatic);
        } else if (!failure.isEmpty() || !temp->isValid() || !writeBytes(candidate, runtime, &error)) {
            if (!temp->isValid())
                error = temp->errorString();
            finishSubscription("无法准备订阅配置：" + (failure.isEmpty() ? error : failure), false, automatic);
        } else {
            runProcess(this, corePath(), {"-t", "-d", store.runtime(), "-f", candidate},
                       [this, commit, temp, epoch, live, previous, automatic, runtime](int code, QByteArray out,
                                                                                     QByteArray err) mutable {
                if (epoch != generation || (live && !connected)) {
                    finishSubscription("订阅操作已取消", false, automatic);
                } else if (code != 0) {
                    finishSubscription("配置校验失败：" + QString::fromUtf8(out + err).right(1800), false, automatic);
                } else if (!live) {
                    commit(runtime);
                } else {
                    showSubscriptionStatus(subscriptionOperationId, {"正在应用到 Mihomo…", {}});
                    reloadSubscriptionConfig(runtime, [this, commit, epoch, previous, automatic, runtime]
                                                       (int status, QString message) mutable {
                        if (epoch != generation)
                            finishSubscription("订阅操作已取消", false, automatic);
                        else if (status == 204)
                            commit(runtime);
                        else
                            recoverSubscriptionConfig(epoch, previous, "无法应用订阅：" + message,
                                                      automatic, status == 0);
                    });
                }
            });
        }
    });
    watcher->setFuture(QtConcurrent::run([rules = store.runtime("rules"), source, routing = readObject(store.file("application_routing.json")),
                                          mixed = store.mixedPort(), controller = store.controllerPort(),
                                          secret = controlSecret(), tun = tunEnabled, mode = live ? mode : QString()] {
        return prepareRuntimeProfile(rules, source, routing, mixed, controller, secret, tun, mode);
    }));
}

void ProxyService::activateSubscription(const QString &id) {
    if (subscriptionBusy() || busy || (process.state() != QProcess::NotRunning && !connected)) {
        fail("请等待当前连接或订阅操作完成。");
        return;
    }
    const auto path = libraryFile(store, subscriptionItem(subscriptions(), id));
    subscriptionOperationId = id;
    updatingSubscription = true;
    showSubscriptionStatus(id, {"正在校验配置…", {}});
    emit changed();
    applySubscription(id, path.isEmpty() ? QByteArray() : readBytes(path), false, false);
}

void ProxyService::removeSubscription(const QString &id) {
    if (subscriptionBusy()) {
        fail("请等待当前订阅操作完成。");
        return;
    }
    auto index = subscriptions();
    if (index.value("active_id") == id) {
        fail("请先选择其他订阅，再删除当前订阅。");
        return;
    }
    auto items = index.value("subscriptions").toArray();
    for (qsizetype i = 0; i < items.size(); ++i)
        if (items[i].toObject().value("id") == id) {
            items.removeAt(i);
            break;
        }
    index["subscriptions"] = items;
    QString e;
    if (!writeObject(store.file("profiles/library/index.json"), index, &e))
        fail(e);
    else {
        subscriptionRetryAt.remove(id);
        subscriptionStatuses.remove(id);
        emit subscriptionsChanged();
    }
}
void ProxyService::refreshSubscription(const QString &id) {
    refreshSubscription(id, false);
}

void ProxyService::refreshSubscription(const QString &id, bool automatic) {
    if (subscriptionBusy() || busy || (process.state() != QProcess::NotRunning && !connected)) {
        if (!automatic)
            fail("请等待当前连接或订阅操作完成。");
        return;
    }
    const auto item = subscriptionItem(subscriptions(), id);
    const auto url = item.value("url").toString();
    if (url.isEmpty()) {
        if (!automatic)
            fail("本地配置没有可刷新的订阅地址。");
        return;
    }
    subscriptionOperationId = id;
    updatingSubscription = true;
    showSubscriptionStatus(id, {automatic ? "自动更新：正在下载订阅…" : "正在下载订阅…", {}});
    emit changed();
    downloads.get(QUrl(url), [this, id, automatic](QByteArray data, QString error) {
        if (!error.isEmpty()) {
            finishSubscription("刷新订阅失败：" + error, false, automatic);
            return;
        }
        showSubscriptionStatus(id, {"正在校验配置…", {}});
        try {
            applySubscription(id, QByteArray::fromStdString(YAML::Dump(profileFromText(data))), true, automatic);
        } catch (const std::exception &e) {
            finishSubscription("配置校验失败：" + QString::fromUtf8(e.what()), false, automatic);
        }
    }, 60000, true);
}

void ProxyService::setSubscriptionUpdateInterval(const QString &id, int minutes) {
    if (subscriptionBusy()) {
        fail("请等待当前订阅操作完成。");
        return;
    }
    auto index = subscriptions();
    auto item = subscriptionItem(index, id);
    if (item.value("url").toString().isEmpty() || minutes < 0 || minutes > 10080)
        return;
    item["update_interval_minutes"] = minutes;
    item["next_update_at"] = minutes > 0 ? QDateTime::currentSecsSinceEpoch() + qint64(minutes) * 60 : 0;
    updateSubscriptionItem(index, item);
    QString error;
    if (!writeObject(store.file("profiles/library/index.json"), index, &error)) {
        fail("无法保存自动更新间隔：" + error);
        return;
    }
    subscriptionRetryAt.remove(id);
    emit subscriptionsChanged();
}

void ProxyService::updateDueSubscription() {
    if (subscriptionBusy() || busy || (process.state() != QProcess::NotRunning && !connected))
        return;
    const auto now = QDateTime::currentSecsSinceEpoch();
    for (const auto &value : subscriptions().value("subscriptions").toArray()) {
        const auto item = value.toObject();
        const auto id = item.value("id").toString();
        const auto minutes = item.value("update_interval_minutes").toInt();
        const auto next = subscriptionNextUpdate(item);
        if (minutes <= 0 || minutes > 10080 || id.isEmpty() || item.value("url").toString().isEmpty() ||
            next > now)
            continue;
        refreshSubscription(id, true);
        return;
    }
}

qint64 ProxyService::subscriptionNextUpdate(const QJsonObject &item) const {
    return qMax(item.value("next_update_at").toInteger(),
                subscriptionRetryAt.value(item.value("id").toString()));
}

QJsonObject selectWindowsCore(const QJsonArray &assets) {
    QJsonObject best;
    int rank = 999;
    for (auto value : assets) {
        auto item = value.toObject();
        auto name = item.value("name").toString();
        const bool archive = name.endsWith(".zip") || name.endsWith(".gz");
        int score = name.startsWith("mihomo-windows-amd64-compatible-") ? 0
                    : name.startsWith("mihomo-windows-amd64-v1-v")      ? 1
                                                                        : 999;
        auto url = QUrl(item.value("browser_download_url").toString());
        auto digest = item.value("digest").toString();
        if (archive && score < rank && url.scheme() == "https" && url.host() == "github.com" &&
            url.path().startsWith("/MetaCubeX/mihomo/releases/download/") &&
            QRegularExpression("^sha256:[a-fA-F0-9]{64}$").match(digest).hasMatch()) {
            rank = score;
            best = item;
        }
    }
    return best;
}
QJsonArray coreAssetsFromHtml(const QByteArray &html) {
    QJsonArray assets;
    for (const auto &block : QString::fromUtf8(html).split("</li>")) {
        auto link = QRegularExpression("href=\"(/MetaCubeX/mihomo/releases/download/[^\"<>]+/([^/\"<>]+))\"")
                        .match(block);
        auto digest = QRegularExpression("sha256:([a-fA-F0-9]{64})").match(block);
        if (link.hasMatch() && digest.hasMatch())
            assets.append(QJsonObject{{"name", link.captured(2)},
                                      {"browser_download_url", "https://github.com" + link.captured(1)},
                                      {"digest", "sha256:" + digest.captured(1)}});
    }
    return assets;
}
void ProxyService::downloadCore(bool releasePage) {
    if (downloading || installingBundle || applyingPending || busy ||
        (!connected && process.state() != QProcess::NotRunning)) {
        fail("请等待当前内核操作完成后再更新。");
        return;
    }
    updateProxyPort = connected ? store.mixedPort() : 0;
    busy = !connected;
    downloading = true;
    lastError.clear();
    setCoreStatus(connected ? "正在通过当前代理查询 Mihomo 官方发布…" : "正在查询 Mihomo 官方发布…");
    if (releasePage) {
        downloadCoreFromReleasePage("使用官方发布页通道");
        return;
    }
    fetchCoreUrl(
        QUrl("https://api.github.com/repos/MetaCubeX/mihomo/releases/latest"),
        [this](QByteArray data, QString error) {
            auto selected =
                selectWindowsCore(QJsonDocument::fromJson(data).object().value("assets").toArray());
            if (!error.isEmpty() || selected.isEmpty()) {
                downloadCoreFromReleasePage(error.isEmpty() ? "API 返回的资源列表缺少可校验的兼容内核"
                                                            : error);
                return;
            }
            installDownloadedCore(selected.value("browser_download_url").toString(),
                                  selected.value("digest").toString().mid(7),
                                  selected.value("name").toString());
        },
        20000);
}
void ProxyService::fetchCoreUrl(QUrl url, BytesCallback callback, int timeout) {
    if (!updateProxyPort) {
        coreDownloads.get(url, std::move(callback), timeout, true);
        return;
    }
    coreDownloads.manager.setProxy(
        QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", quint16(updateProxyPort)));
    coreDownloads.request(url, "GET", {}, {}, std::move(callback), timeout);
}
void ProxyService::downloadCoreFromReleasePage(const QString &apiError) {
    emit logged("API 查询未完成，改用 GitHub 官方发布页：" + apiError);
    fetchCoreUrl(
        QUrl("https://github.com/MetaCubeX/mihomo/releases/latest"),
        [this, apiError](QByteArray html, QString error) {
            auto tag =
                QRegularExpression("/MetaCubeX/mihomo/releases/expanded_assets/(v[0-9][a-zA-Z0-9.\\-]*)")
                    .match(QString::fromUtf8(html));
            if (!error.isEmpty() || !tag.hasMatch()) {
                finishCoreOperation({}, "查询官方发布失败。API：" + apiError + "；发布页：" +
                                            (error.isEmpty() ? "未识别发布标签" : error));
                return;
            }
            fetchCoreUrl(
                QUrl("https://github.com/MetaCubeX/mihomo/releases/expanded_assets/" + tag.captured(1)),
                [this](QByteArray assets, QString failure) {
                    auto selected = selectWindowsCore(coreAssetsFromHtml(assets));
                    if (!failure.isEmpty() || selected.isEmpty()) {
                        finishCoreOperation(
                            {},
                            "读取官方 Windows x64 下载资源失败：" +
                                (failure.isEmpty() ? "未识别 ZIP/GZIP 地址或 SHA256，请稍后重试" : failure));
                        return;
                    }
                    installDownloadedCore(selected.value("browser_download_url").toString(),
                                          selected.value("digest").toString().mid(7),
                                          selected.value("name").toString());
                },
                20000);
        },
        20000);
}
void ProxyService::setCoreStatus(const QString &status) {
    coreInstallStatus = status;
    emit logged(status);
    emit changed();
}
void ProxyService::finishCoreOperation(QString status, QString error) {
    installingBundle = downloading = busy = false;
    updateProxyPort = 0;
    if (error.isEmpty()) {
        setCoreStatus(status);
    } else {
        coreInstallStatus = error;
        fail(error);
    }
}
void ProxyService::installDownloadedCore(const QString &url, const QString &digest, const QString &name) {
    setCoreStatus("正在下载 Mihomo（已收 0.0 MiB）：" + name);
    coreDownloads.progress = [this, lastUpdate = QElapsedTimer()](qint64 received, qint64 total) mutable {
        if (received <= 0 || (received != total && lastUpdate.isValid() && lastUpdate.elapsed() < 500))
            return;
        lastUpdate.start();
        const auto mib = [](qint64 bytes) { return QString::number(bytes / (1024.0 * 1024.0), 'f', 1); };
        coreInstallStatus = total > 0 ? QString("正在下载 Mihomo：已收 %1 / %2 MiB").arg(mib(received), mib(total))
                                      : QString("正在下载 Mihomo：已收 %1 MiB").arg(mib(received));
        emit coreDownloadProgress(coreInstallStatus);
    };
    fetchCoreUrl(
        QUrl(url),
        [this, digest, name](QByteArray data, QString error) {
            coreDownloads.progress = {};
            if (!error.isEmpty()) {
                finishCoreOperation({}, error);
                return;
            }
            setCoreStatus("正在校验并解压官方内核…");
            prepareCoreArchive(name, digest, std::move(data), {}, true, {});
        },
        30000); // QNetworkRequest transfer timeout measures inactivity, not total download time.
}

void ProxyService::installBundledCore(bool restore) {
    if (busy || downloading || installingBundle || applyingPending || connected ||
        process.state() != QProcess::NotRunning) {
        fail("请先断开代理并等待当前内核操作完成，再加载内置内核。");
        return;
    }
    lastError.clear();
    if (hasPendingCore()) {
        fail("已暂存内核更新，请先启动代理以应用更新。");
        return;
    }
    if (!restore && QFileInfo(corePath()).isFile()) {
        setCoreStatus("已保留现有内核。");
        return;
    }
    beginBundleInstall(restore, {});
}

void ProxyService::beginBundleInstall(bool replaceExisting, std::optional<quint64> startEpoch) {
    installingBundle = busy = true;
    QDir().mkpath(store.runtime());
    const auto dir = QDir(resourcePath("third_party/mihomo"));
    const auto manifest = readObject(dir.filePath("manifest.json"));
    const auto name = manifest.value("archive").toString();
    static const QRegularExpression safeName(R"(^[a-zA-Z0-9_.-]+\.(zip|gz)$)");
    if (!safeName.match(name).hasMatch() || !QFileInfo(dir.filePath(name)).isFile()) {
        finishCoreOperation({}, "内置内核压缩包缺失，请重新获取完整客户端，或使用在线更新。");
        return;
    }
    setCoreStatus("正在离线加载内置 Mihomo " + manifest.value("version").toString() + "…");
    prepareCoreArchive(name, manifest.value("sha256").toString(), {}, dir.filePath(name), replaceExisting,
                       startEpoch);
}

void ProxyService::prepareCoreArchive(QString name, QString digest, QByteArray bytes, QString localArchive,
                                      bool replaceExisting, std::optional<quint64> startEpoch) {
    QDir().mkpath(store.runtime());
    auto temp = std::make_shared<QTemporaryDir>(store.runtime("core-install-XXXXXX"));
    if (!temp->isValid()) {
        finishCoreOperation({}, "无法创建内核临时目录：" + temp->errorString());
        return;
    }
    const auto archive = temp->filePath(name.endsWith(".zip") ? "core.zip" : "core.gz");
    const auto staged = temp->filePath("candidate.exe");
    const auto script = temp->filePath("expand.ps1");
    auto watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [=, this] {
        auto failure = watcher->result();
        watcher->deleteLater();
        if (!failure.isEmpty()) {
            finishCoreOperation({}, failure);
            return;
        }
        runProcess(
            this, "powershell.exe",
            {"-NoProfile", "-NonInteractive", "-ExecutionPolicy", "RemoteSigned", "-File", script, "-Source",
             archive, "-Target", staged},
            [=, this](int code, QByteArray, QByteArray err) {
                if (code) {
                    finishCoreOperation({}, "解压内核失败：" + QString::fromUtf8(err).right(1000));
                    return;
                }
                runProcess(
                    this, staged, {"-v"},
                    [=, this](int result, QByteArray out, QByteArray err2) {
                        // temp owns the validated candidate until the atomic move completes.
                        Q_UNUSED(temp);
                        if (startEpoch && *startEpoch != generation) {
                            finishCoreOperation("已取消启动。");
                            return;
                        }
                        if (result || !out.toLower().contains("mihomo")) {
                            finishCoreOperation({}, "内核可执行文件验证失败：" +
                                                        QString::fromUtf8(err2).right(1000));
                            return;
                        }
                        const bool defer = downloading && (updateProxyPort != 0 || hasPendingCore() ||
                                                           process.state() != QProcess::NotRunning);
                        const auto destination = defer ? pendingCorePath() : corePath();
                        if (!moveCore(staged, destination, replaceExisting) &&
                            (replaceExisting || !QFileInfo(destination).isFile())) {
                            finishCoreOperation(
                                {}, "无法保存已验证的内核，请检查目录权限或文件占用。原内核已保留。");
                            return;
                        }
                        const auto version = QString::fromUtf8(out).section('\n', 0, 0).trimmed().left(160);
                        const QString status =
                            defer ? "更新已暂存，下次启动代理时生效：" + version
                                  : (installingBundle ? "已加载内置内核：" : "已安装最新内核：") + version;
                        if (startEpoch) {
                            installingBundle = false;
                            setCoreStatus(status);
                            launchPrepared();
                        } else {
                            finishCoreOperation(status);
                        }
                    },
                    10000);
            });
    });
    watcher->setFuture(QtConcurrent::run(
        [temp, archive, script, digest, bytes = std::move(bytes), localArchive]() mutable -> QString {
            if (!localArchive.isEmpty())
                bytes = readBytes(localArchive);
            if (bytes.isEmpty() || digest.size() != 64 ||
                QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() !=
                    digest.toLower().toLatin1())
                return "内核压缩包 SHA256 不匹配或文件不可读，未安装。";
            QString error;
            if (!writeBytes(archive, bytes, &error))
                return "无法保存临时内核压缩包：" + error;
            const QByteArray extraction = R"PS(param([string]$Source,[string]$Target)
$ErrorActionPreference='Stop'
if($Source.EndsWith('.zip')){
 Add-Type -AssemblyName System.IO.Compression.FileSystem
 $zip=[IO.Compression.ZipFile]::OpenRead($Source)
 try{
  $entries=@($zip.Entries | Where-Object {$_.Name -match '^mihomo.*\.exe$' -and $_.FullName -eq $_.Name})
  if($entries.Count -ne 1){throw 'ZIP must contain exactly one top-level Mihomo executable'}
  [IO.Compression.ZipFileExtensions]::ExtractToFile($entries[0],$Target,$true)
 }finally{$zip.Dispose()}
}else{
 $i=[IO.File]::OpenRead($Source);$g=[IO.Compression.GzipStream]::new($i,[IO.Compression.CompressionMode]::Decompress)
 $o=[IO.File]::Create($Target);try{$g.CopyTo($o)}finally{$o.Dispose();$g.Dispose();$i.Dispose()}
}
)PS";
            if (!writeBytes(script, extraction, &error))
                return "无法准备内核解压：" + error;
            return {};
        }));
}
} // namespace hexagon
