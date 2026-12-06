#pragma once

class QPainter;
class QRectF;

namespace hexagon {

enum class PetPose { Idle, Crawl, Play, Sleep, Hungry, Eat, Drag };

void paintPet(QPainter &painter, const QRectF &bounds, PetPose pose, double seconds, bool faceRight,
              int edgeRotation, bool speaking);

} // namespace hexagon
