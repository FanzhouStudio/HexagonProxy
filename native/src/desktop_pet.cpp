#include "desktop_pet.h"
#include "pet_art.h"
#include "storage.h"
#include <QtWidgets>
#include <cmath>

namespace hexagon {
DesktopPet::DesktopPet(Storage &storage, QScreen *initialScreen)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus),
      store(storage), behavior(QDateTime::currentSecsSinceEpoch(), storage.settings.value("pet_last_fed").toInteger(),
                               storage.settings.value("pet_hunger_notice").toInteger()) {
    setObjectName("desktopPet");
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedSize(96, 96);
    setCursor(Qt::OpenHandCursor);
    setAccessibleName("六角恐龙桌宠");
    setToolTip("单击互动，拖动换边，右键可喂食或陪玩");
    bubble = new QLabel(this, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                                  Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
    bubble->setObjectName("petSpeechBubble");
    bubble->setAttribute(Qt::WA_ShowWithoutActivating);
    bubble->setStyleSheet("QLabel { color: #503849; background: #fff5f8; border: 1px solid #d990ac;"
                          " border-radius: 9px; padding: 5px 9px; font-size: 13px; }");
    bubbleTimeout.setSingleShot(true);
    connect(&bubbleTimeout, &QTimer::timeout, bubble, &QWidget::hide);
    connect(&frames, &QTimer::timeout, this, &DesktopPet::step);
    voice.setMuted(!store.settings.value("pet_voice").toBool(true));
    if (!initialScreen)
        initialScreen = QGuiApplication::primaryScreen();
    QPoint start = initialScreen->availableGeometry().bottomRight() - QPoint(150, height() - 1);
    if (store.settings.contains("pet_x") && store.settings.contains("pet_y")) {
        const QPoint saved(store.settings.value("pet_x").toInt(), store.settings.value("pet_y").toInt());
        if (auto savedScreen = QGuiApplication::screenAt(saved + rect().center())) {
            initialScreen = savedScreen;
            start = saved;
        }
    }
    attachToEdge(initialScreen, start);
}

void DesktopPet::attachToEdge(QScreen *target, QPoint position) {
    monitor = target ? target : QGuiApplication::primaryScreen();
    if (!monitor)
        return;
    workArea = monitor->availableGeometry();
    track.emplace(workArea, size(), position);
    edgeAngle = track->rotation();
    move(track->position());
}

void DesktopPet::showEvent(QShowEvent *event) {
    QWidget::showEvent(event);
    if (!store.settings.value("pet_last_fed").toInteger())
        saveMeal();
    frameTime.start();
    frames.start(50);
}

void DesktopPet::hideEvent(QHideEvent *event) {
    frames.stop();
    bubbleTimeout.stop();
    bubble->hide();
    voice.stop();
    pressed = dragging = false;
    setCursor(Qt::OpenHandCursor);
    QWidget::hideEvent(event);
}

void DesktopPet::step() {
    const double elapsed = qMin(0.25, frameTime.restart() / 1000.0);
    if (dragging) {
        animationTime += elapsed;
        update();
        return;
    }
    if (menuOpen || pressed)
        return;
    if (!monitor || monitor->availableGeometry() != workArea)
        attachToEdge(monitor, pos());
    if (behavior.tick(elapsed, QDateTime::currentSecsSinceEpoch())) {
        saveMeal();
        say("肚子咕噜啦，点我喂一口吧。");
    }
    const auto pose = behavior.pose();
    if (pose == PetPose::Crawl && track) {
        track->advance(elapsed * 23.0);
        move(track->position());
    }
    if (track) {
        const double turn = std::remainder(track->rotation() - edgeAngle, 360.0);
        edgeAngle = std::remainder(edgeAngle + qBound(-360.0 * elapsed, turn, 360.0 * elapsed), 360.0);
    }
    animationTime += elapsed;
    const int interval = pose == PetPose::Sleep ? 160 : 50;
    if (frames.interval() != interval)
        frames.setInterval(interval);
    if (bubble->isVisible())
        positionBubble();
    update();
}

void DesktopPet::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    paintPet(painter, rect(), dragging ? PetPose::Drag : behavior.pose(), animationTime, true,
             dragging ? 0 : qRound(edgeAngle), voice.isSpeaking());
}

void DesktopPet::positionBubble() {
    QPoint at(x() + (width() - bubble->width()) / 2, y() - bubble->height() - 3);
    if (at.y() < workArea.top())
        at.setY(y() + height() + 3);
    at.setX(qBound(workArea.left(), at.x(), qMax(workArea.left(), workArea.right() - bubble->width() + 1)));
    at.setY(qBound(workArea.top(), at.y(), qMax(workArea.top(), workArea.bottom() - bubble->height() + 1)));
    bubble->move(at);
}

void DesktopPet::say(const QString &line) {
    bubble->setText(line);
    bubble->adjustSize();
    positionBubble();
    bubble->show();
    bubbleTimeout.start(3800);
    voice.speak(line);
    update();
}

void DesktopPet::saveMeal() {
    store.settings["pet_last_fed"] = behavior.lastFedSec();
    store.settings["pet_hunger_notice"] = behavior.lastHungerNoticeSec();
    emit settingsChanged();
}

void DesktopPet::feed() {
    behavior.feed(QDateTime::currentSecsSinceEpoch());
    saveMeal();
    say("啊呜，好吃！");
}
void DesktopPet::play() {
    behavior.play();
    say("来，一起玩球！");
}
void DesktopPet::wake() {
    behavior.wake();
    say("唔……我醒啦。");
}

void DesktopPet::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton)
        return;
    pressed = true;
    pressedAt = event->globalPosition().toPoint();
    dragOffset = pressedAt - pos();
}
void DesktopPet::mouseMoveEvent(QMouseEvent *event) {
    if (!pressed || !(event->buttons() & Qt::LeftButton))
        return;
    const auto global = event->globalPosition().toPoint();
    if (!dragging && (global - pressedAt).manhattanLength() < QApplication::startDragDistance())
        return;
    if (!dragging) {
        dragging = true;
        bubble->hide();
        setCursor(Qt::ClosedHandCursor);
    }
    move(global - dragOffset);
    update();
}
void DesktopPet::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton || !pressed)
        return;
    pressed = false;
    if (dragging) {
        dragging = false;
        setCursor(Qt::OpenHandCursor);
        auto target = QGuiApplication::screenAt(event->globalPosition().toPoint());
        attachToEdge(target ? target : monitor.data(), pos());
        store.settings["pet_x"] = x();
        store.settings["pet_y"] = y();
        emit settingsChanged();
    } else if (behavior.pose() == PetPose::Sleep) {
        wake();
    } else if (behavior.isHungry(QDateTime::currentSecsSinceEpoch())) {
        feed();
    } else {
        play();
    }
    update();
}

void DesktopPet::contextMenuEvent(QContextMenuEvent *event) {
    menuOpen = true;
    bubble->hide();
    QMenu menu;
    menu.addAction("喂一口", this, &DesktopPet::feed);
    menu.addAction("陪它玩球", this, &DesktopPet::play);
    if (behavior.pose() == PetPose::Sleep)
        menu.addAction("轻轻叫醒", this, &DesktopPet::wake);
    else
        menu.addAction("让它睡一会儿", this, [this] {
            behavior.sleep();
            say("晚安，眯一会儿。");
        });
    menu.addSeparator();
    auto audio = menu.addAction("允许桌宠说话");
    audio->setCheckable(true);
    audio->setChecked(store.settings.value("pet_voice").toBool(true));
    connect(audio, &QAction::toggled, this, [this](bool enabled) {
        voice.setMuted(!enabled);
        store.settings["pet_voice"] = enabled;
        emit settingsChanged();
    });
    menu.addAction("隐藏六角恐龙", this, &DesktopPet::hideRequested);
    menu.exec(event->globalPos());
    menuOpen = false;
    update();
}
} // namespace hexagon
