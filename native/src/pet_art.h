#pragma once

class QPainter;
class QRectF;

namespace hexagon {

enum class PetPose { Idle, Crawl, Play, Sleep, Hungry, Eat, Drag };
enum class PetEdge { Bottom, Right, Top, Left };

inline constexpr int petWindowSize = 96;
inline constexpr double petTravelSpeed = 23.0; // logical pixels per second

void paintPet(QPainter &painter, const QRectF &bounds, PetPose pose, double seconds, PetEdge edge, bool speaking);

} // namespace hexagon
