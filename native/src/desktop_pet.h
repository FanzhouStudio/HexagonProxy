#pragma once
#include "pet_behavior.h"
#include "pet_voice.h"
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <optional>

class QLabel;
class QScreen;
namespace hexagon {
class Storage;

class DesktopPet : public QWidget {
    Q_OBJECT
  public:
    explicit DesktopPet(Storage &storage, QScreen *initialScreen);
  signals:
    void hideRequested();
    void settingsChanged();
  protected:
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
  private:
    Storage &store;
    PetBehavior behavior;
    PetVoice voice;
    QLabel *bubble;
    QTimer frames, bubbleTimeout;
    QElapsedTimer frameTime;
    QPointer<QScreen> monitor;
    QRect workArea;
    std::optional<PetTrack> track;
    double animationTime = 0;
    double edgeAngle = 0;
    QPoint pressedAt, dragOffset;
    bool pressed = false, dragging = false, menuOpen = false;
    void attachToEdge(QScreen *target, QPoint position);
    void step();
    void say(const QString &line);
    void positionBubble();
    void feed();
    void play();
    void wake();
    void saveMeal();
};
} // namespace hexagon
