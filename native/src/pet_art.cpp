#include "pet_art.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace hexagon {
namespace {

const QColor face("#ffe1ec"), belly("#ffd6e5"), outline("#d97b9d");
const QColor gill("#f08cb6"), gillEdge("#d9709c"), paw("#ef9fbd");
const QColor eye("#503849"), mouth("#80516b"), blush("#f0a2bd");
constexpr double tau = 2.0 * std::numbers::pi;

QPen line(const QColor &color, double width) {
    return QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

void drawGill(QPainter &p, bool right, double angle) {
    p.save();
    p.translate(right ? 72 : 28, 57);
    p.scale(right ? -1 : 1, 1);
    p.rotate(angle);
    QPainterPath fronds;
    fronds.moveTo(4, -4);
    fronds.cubicTo(-9, -5, -17, -13, -17, -23);
    fronds.cubicTo(-6, -21, 1, -13, 4, -4);
    fronds.moveTo(1, 4);
    fronds.cubicTo(-11, 6, -21, 1, -25, -8);
    fronds.cubicTo(-15, -10, -5, -5, 1, 4);
    fronds.moveTo(3, 10);
    fronds.cubicTo(-7, 17, -17, 17, -24, 11);
    fronds.cubicTo(-17, 5, -6, 5, 3, 10);
    p.setBrush(gill);
    p.setPen(line(gillEdge, 1.5));
    p.drawPath(fronds);
    p.restore();
}

void drawFoot(QPainter &p, double x, double y, double angle) {
    p.save();
    p.translate(x, y);
    p.rotate(angle);
    p.setPen(line(outline, 1.6));
    p.setBrush(paw);
    p.drawEllipse(QRectF(-4, -1, 11, 6));
    p.restore();
}

void drawBall(QPainter &p, double t) {
    // Each bounce starts and ends beside the outstretched paw.
    const double bounce = std::abs(std::sin(t * std::numbers::pi));
    p.save();
    p.translate(70 + 17 * bounce, 87 - 24 * bounce);
    p.rotate(60 * bounce);
    p.setPen(line(QColor("#477f83"), 1.6));
    p.setBrush(QColor("#82ced1"));
    p.drawEllipse(QPointF(0, 0), 7, 7);
    QPainterPath seam;
    seam.moveTo(-3, -6);
    seam.quadTo(4, 0, 1, 6);
    p.setBrush(Qt::NoBrush);
    p.drawPath(seam);
    p.restore();
}

void drawSleepMark(QPainter &p, double t, bool faceRight) {
    const double phase = std::fmod(t, 2.8) / 2.8;
    p.save();
    p.setOpacity(p.opacity() * std::sin(std::numbers::pi * phase));
    p.translate(67 + 4 * phase, 48 - 8 * phase);
    p.scale(faceRight ? 1 : -1, 1);
    p.setPen(line(mouth, 1.8));
    p.setBrush(Qt::NoBrush);
    const QPointF points[] = {{0, 0}, {6, 0}, {0, 6}, {6, 6}};
    p.drawPolyline(points, 4);
    p.restore();
}

void drawFace(QPainter &p, PetPose pose, double t, bool speaking) {
    p.setPen(line(outline, 2));
    p.setBrush(face);
    QPainterPath head;
    head.moveTo(23, 56);
    head.cubicTo(23, 41, 33, 31, 50, 31);
    head.cubicTo(67, 31, 77, 41, 77, 56);
    head.cubicTo(77, 72, 68, 81, 50, 81);
    head.cubicTo(32, 81, 23, 72, 23, 56);
    p.drawPath(head);

    const double gaze = pose == PetPose::Play ? 3.5 : pose == PetPose::Crawl ? 2 : 0;
    const bool blink = std::fmod(t + 2.2, 4.9) < 0.15;
    for (double x : {36., 64.}) {
        p.setBrush(Qt::NoBrush);
        if (pose == PetPose::Sleep || blink) {
            p.setPen(line(eye, 1.8));
            QPainterPath lid;
            lid.moveTo(x - 3, 56);
            lid.quadTo(x, 59, x + 3, 56);
            p.drawPath(lid);
        } else {
            p.setPen(line(eye, 3.2));
            p.drawLine(QPointF(x + gaze, 54), QPointF(x + gaze, pose == PetPose::Hungry ? 59 : 57));
        }
        const double cheek = x < 50 ? x - 3 : x + 3;
        p.setPen(line(blush, 2.6));
        p.drawLine(QPointF(cheek - 1.4, 63), QPointF(cheek + 1.4, 63));
    }

    p.setPen(line(mouth, 1.8));
    if (speaking || pose == PetPose::Eat || pose == PetPose::Hungry) {
        const double opening = speaking || pose == PetPose::Eat ? 1.8 + 1.4 * std::sin(t * 17) : 1.9;
        p.setBrush(mouth);
        p.drawEllipse(QPointF(50 + gaze, 66), 3.2, opening);
    } else {
        p.setBrush(Qt::NoBrush);
        QPainterPath smile;
        smile.moveTo(45 + gaze, 66);
        smile.quadTo(50 + gaze, pose == PetPose::Sleep ? 68 : 71, 55 + gaze, 66);
        p.drawPath(smile);
    }
}

} // namespace

void paintPet(QPainter &p, const QRectF &bounds, PetPose pose, double seconds, bool faceRight,
              int edgeRotation, bool speaking) {
    const double side = std::min(bounds.width(), bounds.height());
    if (side <= 0)
        return;
    const double t = std::max(0., seconds);
    const double breath = std::sin(t * tau / (pose == PetPose::Sleep ? 3.7 : 2.8));
    const double step = std::sin(t * tau * 1.6);
    const double bounce = std::abs(std::sin(t * std::numbers::pi));
    const bool crawl = pose == PetPose::Crawl;
    const bool sleep = pose == PetPose::Sleep;
    const bool play = pose == PetPose::Play;
    const bool dragged = pose == PetPose::Drag;

    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(bounds.center());
    p.rotate(edgeRotation);
    p.scale((faceRight ? 1 : -1) * side / 100., side / 100.);
    p.translate(-50, -50);
    p.save();
    // Keep the feet at the contact edge as the pet crouches or settles down.
    p.translate(play ? -2 : 0, 97);
    p.scale(play ? 0.92 : 1, sleep ? 0.62 + 0.012 * breath : crawl ? 0.86 : 1);
    p.translate(0, -97);
    if (dragged) {
        p.translate(50, 45);
        p.rotate(5 * std::sin(t * 4.5));
        p.translate(-50, -45);
    }
    const double bob = crawl ? -1.7 * std::abs(step) : play ? -1.5 * bounce : -0.65 * breath;
    p.translate(0, bob);

    QPainterPath tail;
    const double tailY = sleep ? 84 + breath : 75 + 4 * std::sin(t * (crawl ? 8 : 3));
    tail.moveTo(45, 88);
    tail.cubicTo(31, 97, 14, 94, 13, tailY);
    tail.cubicTo(18, tailY - 5, 22, 87, 38, 81);
    tail.closeSubpath();
    p.setPen(line(outline, 1.8));
    p.setBrush(paw);
    p.drawPath(tail);
    drawFoot(p, 36 + (crawl ? step * 4 : 0), dragged ? 93 : 91, dragged ? 24 : -5);
    drawFoot(p, 57 - (crawl ? step * 4 : 0), dragged ? 93 : 91, dragged ? -24 : 5);
    p.setBrush(belly);
    p.setPen(line(outline, 1.8));
    p.drawEllipse(QRectF(34, 65, 33, 28));

    p.save();
    if (sleep || play || pose == PetPose::Eat) {
        p.translate(50, 74);
        p.rotate(sleep ? 7 : play ? 6 * (1 - bounce) : 3 * std::sin(t * 12));
        p.translate(-50, -74);
    }
    const double gillAngle = sleep ? -13 + breath : dragged ? 9 + 3 * breath : 3 * breath;
    drawGill(p, false, gillAngle + (crawl ? 4 * step : 0));
    drawGill(p, true, gillAngle);
    drawFace(p, pose, t, speaking);
    p.restore();

    const bool pawsIn = pose == PetPose::Hungry || pose == PetPose::Eat;
    const double pawY = pose == PetPose::Eat ? 72 + 2 * std::sin(12 * t) : 83;
    drawFoot(p, pawsIn ? 41 : 30, pawsIn ? pawY : 82, pawsIn ? -27 : 14);
    drawFoot(p, pawsIn ? 54 : 64, pawsIn ? pawY : 82, play ? 30 * (1 - bounce) : -14);
    if (pose == PetPose::Eat) {
        p.setPen(line(QColor("#a76c42"), 1.3));
        p.setBrush(QColor("#ffd595"));
        p.drawEllipse(QPointF(51, pawY - 1), 3.9, 2.8);
    }
    p.restore();

    if (play)
        drawBall(p, t);
    if (sleep)
        drawSleepMark(p, t, faceRight);
    p.restore();
}

} // namespace hexagon
