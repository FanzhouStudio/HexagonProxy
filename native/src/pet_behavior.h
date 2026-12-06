#pragma once
#include "pet_art.h"
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QtGlobal>

namespace hexagon {

class PetBehavior {
  public:
    explicit PetBehavior(qint64 nowSec, qint64 lastFedSec = 0, qint64 lastHungerNoticeSec = 0);
    // Advance visible activity by monotonic elapsed time. Hunger follows the saved wall clock.
    // Returns true once when the pet requests its next meal.
    bool tick(double elapsedSec, qint64 nowSec);
    void feed(qint64 nowSec);
    void play();
    void sleep();
    void wake();
    PetPose pose() const { return current; }
    qint64 lastFedSec() const { return fedAt; }
    qint64 lastHungerNoticeSec() const { return announcedAt; }
    bool isHungry(qint64 nowSec) const;

  private:
    void start(PetPose next, double duration);
    PetPose current = PetPose::Idle;
    double remaining = 2;
    double awakeSeconds = 0;
    int walksSincePlay = 0;
    qint64 fedAt;
    qint64 announcedAt;
};

// The track is the perimeter available to the window's top-left corner. Its origin is the
// bottom-left, travelling along the bottom to the right, up, left, and down.
class PetTrack {
  public:
    PetTrack(const QRect &workArea, QSize petSize, QPoint topLeft);
    void advance(double pixels);
    QPoint position() const;
    int rotation() const;

  private:
    QPoint origin;
    int width, height;
    double distance = 0;
};

} // namespace hexagon
