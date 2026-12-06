#include "pet_behavior.h"
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>

namespace hexagon {
namespace {
constexpr qint64 mealInterval = 45 * 60;
constexpr double wakeInterval = 5 * 60;
}

PetBehavior::PetBehavior(qint64 nowSec, qint64 lastFedSec, qint64 lastHungerNoticeSec)
    : fedAt(lastFedSec > 0 ? std::min(lastFedSec, nowSec) : nowSec),
      announcedAt(lastHungerNoticeSec >= fedAt ? std::min(lastHungerNoticeSec, nowSec) : 0) {}

bool PetBehavior::isHungry(qint64 nowSec) const {
    return nowSec >= fedAt && nowSec - fedAt >= mealInterval;
}

void PetBehavior::start(PetPose next, double duration) {
    current = next;
    remaining = duration;
}

void PetBehavior::feed(qint64 nowSec) {
    fedAt = nowSec;
    announcedAt = 0;
    awakeSeconds = 0;
    start(PetPose::Eat, 3.5);
}

void PetBehavior::play() {
    awakeSeconds = 0;
    walksSincePlay = 0;
    start(PetPose::Play, 7);
}

void PetBehavior::sleep() {
    start(PetPose::Sleep, QRandomGenerator::global()->bounded(60, 100));
}

void PetBehavior::wake() {
    if (current == PetPose::Sleep) {
        awakeSeconds = 0;
        start(PetPose::Idle, 2);
    }
}

bool PetBehavior::tick(double elapsedSec, qint64 nowSec) {
    if (!std::isfinite(elapsedSec) || elapsedSec < 0)
        return false;
    remaining -= elapsedSec;
    if (current == PetPose::Sleep) {
        if (remaining <= 0)
            wake();
        return false;
    }
    awakeSeconds += elapsedSec;
    if ((current == PetPose::Idle || current == PetPose::Crawl) && !announcedAt && isHungry(nowSec)) {
        announcedAt = nowSec;
        start(PetPose::Hungry, 6);
        return true;
    }
    if (remaining > 0)
        return false;
    if (awakeSeconds >= wakeInterval) {
        sleep();
    } else if (current == PetPose::Idle) {
        ++walksSincePlay;
        start(PetPose::Crawl, QRandomGenerator::global()->bounded(18, 36));
    } else if (current == PetPose::Crawl && walksSincePlay >= 2) {
        walksSincePlay = 0;
        start(PetPose::Play, 7);
    } else {
        start(PetPose::Idle, QRandomGenerator::global()->bounded(3, 8));
    }
    return false;
}

PetTrack::PetTrack(const QRect &workArea, QSize petSize, QPoint topLeft)
    : origin(workArea.topLeft()), width(std::max(0, workArea.width() - petSize.width())),
      height(std::max(0, workArea.height() - petSize.height())) {
    const int x = std::clamp(topLeft.x() - origin.x(), 0, width);
    const int y = std::clamp(topLeft.y() - origin.y(), 0, height);
    const int closest = std::min({height - y, width - x, y, x});
    if (closest == height - y)
        distance = x;
    else if (closest == width - x)
        distance = width + height - y;
    else if (closest == y)
        distance = width + height + width - x;
    else
        distance = 2 * width + height + y;
}

void PetTrack::advance(double pixels) {
    const double perimeter = 2.0 * (width + height);
    if (perimeter <= 0 || !std::isfinite(pixels))
        return;
    distance = std::fmod(distance + pixels, perimeter);
    if (distance < 0)
        distance += perimeter;
}

PetEdge PetTrack::edge() const {
    if (distance < width || (!width && !height))
        return PetEdge::Bottom;
    if (distance < width + height)
        return PetEdge::Right;
    if (distance < 2 * width + height)
        return PetEdge::Top;
    return PetEdge::Left;
}

QPoint PetTrack::position() const {
    switch (edge()) {
    case PetEdge::Bottom:
        return origin + QPoint(qRound(distance), height);
    case PetEdge::Right:
        return origin + QPoint(width, qRound(width + height - distance));
    case PetEdge::Top:
        return origin + QPoint(qRound(2 * width + height - distance), 0);
    case PetEdge::Left:
        return origin + QPoint(0, qRound(distance - (2 * width + height)));
    }
    Q_UNREACHABLE();
}
} // namespace hexagon
