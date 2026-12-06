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
constexpr double gaitPeriod = 1.2;
constexpr double strideLength = petTravelSpeed * 100.0 / petWindowSize * gaitPeriod;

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

void drawFace(QPainter &p, PetPose pose, double t, bool speaking, bool inProfile = false) {
    p.setPen(line(outline, 2));
    p.setBrush(face);
    QPainterPath head;
    head.moveTo(23, 56);
    head.cubicTo(23, 41, 33, 31, 50, 31);
    if (inProfile) {
        head.cubicTo(64, 31, 71, 40, 73, 50);
        head.cubicTo(74, 55, 79, 57, 79, 62);
        head.cubicTo(79, 70, 66, 80, 51, 81);
    } else {
        head.cubicTo(67, 31, 77, 41, 77, 56);
        head.cubicTo(77, 72, 68, 81, 50, 81);
    }
    head.cubicTo(32, 81, 23, 72, 23, 56);
    p.drawPath(head);

    const double gaze = pose == PetPose::Play ? 2.5 : 0;
    const double mouthCenter = inProfile ? 58 : 50;
    const bool blink = std::fmod(t + 2.2, 4.9) < 0.15;
    for (double baseX : {36., 64.}) {
        const double x = inProfile ? (baseX < 50 ? 42. : 68.) : baseX;
        const double eyeSize = inProfile && baseX > 50 ? 0.7 : 1.;
        p.setBrush(Qt::NoBrush);
        if (pose == PetPose::Sleep || blink) {
            p.setPen(line(eye, 1.8));
            QPainterPath lid;
            lid.moveTo(x - 3 * eyeSize, 56);
            lid.quadTo(x, 59, x + 3 * eyeSize, 56);
            p.drawPath(lid);
        } else {
            p.setPen(line(eye, 3.2 * eyeSize));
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
        p.drawEllipse(QPointF(mouthCenter + gaze, 66), 3.2, opening);
    } else {
        p.setBrush(Qt::NoBrush);
        QPainterPath smile;
        smile.moveTo(mouthCenter - 5 + gaze, 66);
        smile.quadTo(mouthCenter + gaze, pose == PetPose::Sleep ? 68 : 71, mouthCenter + 5 + gaze, 66);
        p.drawPath(smile);
    }
}

// Short alternating steps keep the belly against the wall. A planted paw
// stays at the same desktop coordinate until the opposite paw takes the load.
QPointF wallGrip(double phase, double restY, bool climbing, bool goingUp) {
    if (!climbing)
        return {97., restY};
    constexpr double planted = 0.6;
    const double reach = std::max(0., (phase - planted) / (1. - planted));
    const double swing = reach * reach * (3. - 2. * reach);
    const double lift = std::sin(reach * std::numbers::pi);
    const double travel = strideLength * 0.5 * (phase - planted / 2 - swing);
    return {97. - 3. * lift * lift, restY + (goingUp ? travel : -travel)};
}

void drawWallPaw(QPainter &p, QPointF base, QPointF tip, bool near) {
    const QPointF offset = tip - base;
    const double length = std::hypot(offset.x(), offset.y());
    p.save();
    p.translate(base);
    p.rotate(std::atan2(offset.y(), offset.x()) * 360. / tau);
    p.scale(1, near ? 1. : .75);
    // A folded leg with a broad haunch and two soft webbed toes in one silhouette.
    QPainterPath foot;
    foot.moveTo(-2, -3.6);
    foot.cubicTo(.5, -6, length - 5, -2.8, length - 3, -3.8);
    foot.cubicTo(length, -6, length + 2.4, -4.1, length + .8, -1.1);
    foot.cubicTo(length + 3.1, -.7, length + 2.5, 2.7, length - .6, 3.1);
    foot.cubicTo(length - 5, 3.1, 3, 6.5, -.5, 5.1);
    foot.cubicTo(-4.1, 4, -4.7, -1.7, -2, -3.6);
    p.setPen(line(outline, 1.5));
    p.setBrush(near ? belly : paw);
    p.drawPath(foot);
    p.restore();
}

void drawWallPet(QPainter &p, PetPose pose, double t, bool rightWall, bool speaking) {
    const bool climbing = pose == PetPose::Crawl;
    const bool asleep = pose == PetPose::Sleep;
    const bool playing = pose == PetPose::Play;
    const bool snacking = pose == PetPose::Hungry || pose == PetPose::Eat;
    const double phase = std::fmod(t / (gaitPeriod * .5), 1.);
    const double opposite = std::fmod(phase + 0.5, 1.);
    const double sway = climbing ? std::cos(tau * phase) : std::sin(t * 2) * 0.45;
    const QPointF shift(sway * .5, asleep ? 1.4 : .55 * sway);

    p.save();
    if (!rightWall) {
        p.translate(100, 0);
        p.scale(-1, 1);
    }
    p.translate(-1.1, 0); // Leave room for the outline of the toes touching the wall.
    // Only the tips of the far pair show beyond the silhouette.
    drawWallPaw(p, QPointF(89, 49) + shift, wallGrip(opposite, 47, climbing, rightWall), false);
    drawWallPaw(p, QPointF(88, 70) + shift, wallGrip(phase, 70, climbing, rightWall), false);

    p.save();
    p.translate(shift);
    p.setPen(line(outline, 1.7));
    p.setBrush(paw);
    QPainterPath tail;
    const double tipY = 79 + (asleep ? 1 : 2.5) * sway;
    tail.moveTo(77, 69);
    tail.cubicTo(66, 86, 47, 93, 34, tipY);
    tail.cubicTo(27, tipY - 10, 34, tipY - 12, 39, tipY - 6);
    tail.cubicTo(49, tipY + 3, 57, 70, 63, 66);
    tail.closeSubpath();
    p.drawPath(tail);
    p.setBrush(belly);
    QPainterPath body;
    body.moveTo(76, 45);
    body.cubicTo(91, 44, 97, 57, 94, 70);
    body.cubicTo(92, 82, 78, 86, 66, 80);
    body.cubicTo(53, 74, 59, 55, 76, 45);
    p.drawPath(body);

    p.save();
    p.translate(73, 42);
    p.rotate(asleep ? 5. : 1.6 * sway);
    p.scale(.85, .85);
    p.translate(-50, -56);
    drawGill(p, false, asleep ? -12. : 4. * sway);
    // The fronds on the far cheek recede behind the head.
    p.save();
    p.translate(65, 51);
    p.scale(.49, .73);
    p.translate(-72, -57);
    drawGill(p, true, 18. + sway);
    p.restore();
    drawFace(p, pose, t, speaking, true);
    p.restore();
    p.restore();

    drawWallPaw(p, QPointF(85, 76) + shift, wallGrip(opposite, 79, climbing, rightWall), true);
    if (snacking) {
        const QPointF hand = QPointF(78, 54 + .8 * std::sin(t * 12)) + shift;
        drawWallPaw(p, QPointF(76, 63) + shift, hand, true);
        if (pose == PetPose::Eat) {
            p.setPen(line(QColor("#a76c42"), 1.2));
            p.setBrush(QColor("#ffd595"));
            p.drawEllipse(hand + QPointF(1.5, -2), 3.6, 2.6);
        }
    } else if (playing) {
        const double tap = std::abs(std::sin(t * std::numbers::pi));
        drawWallPaw(p, QPointF(65, 63) + shift, {55 + 2 * tap, 62 - 3 * tap}, true);
        p.save();
        p.translate(94, 8);
        p.scale(-.65, .65);
        drawBall(p, t);
        p.restore();
    } else {
        drawWallPaw(p, QPointF(86, 60) + shift, wallGrip(phase, 59, climbing, rightWall), true);
    }
    if (asleep) {
        p.translate(-40, -26);
        drawSleepMark(p, t, rightWall);
    }
    p.restore();
}

// During contact the paw travels back through the window at the speed of the track,
// so it stays still on the desktop. The other paw lifts and catches up.
struct PawStep {
    double travel;
    double lift;
};

PawStep pawStep(double t, double offset) {
    const double phase = std::fmod(t / gaitPeriod + offset, 1.);
    constexpr double contact = 0.56;
    constexpr double span = strideLength * contact;
    if (phase < contact)
        return {span * (phase / contact - 0.5), 0};
    const double swing = (phase - contact) / (1.0 - contact);
    const double ease = swing * swing * (3 - 2 * swing);
    return {span * (0.5 - ease), std::sin(swing * std::numbers::pi)};
}

void strokeLimb(QPainter &p, QPointF root, QPointF joint, QPointF tip, double width) {
    QPainterPath limb(root);
    limb.quadTo(joint, tip);
    p.setBrush(Qt::NoBrush);
    p.setPen(line(outline, width + 2.5));
    p.drawPath(limb);
    p.setPen(line(paw, width));
    p.drawPath(limb);
}

void drawTail(QPainter &p, double tailY) {
    QPainterPath tail;
    tail.moveTo(45, 88);
    tail.cubicTo(31, 97, 14, 94, 13, tailY);
    tail.cubicTo(18, tailY - 5, 22, 87, 38, 81);
    tail.closeSubpath();
    p.setPen(line(outline, 1.8));
    p.setBrush(paw);
    p.drawPath(tail);
}

void drawSnack(QPainter &p, QPointF center) {
    p.setPen(line(QColor("#a76c42"), 1.3));
    p.setBrush(QColor("#ffd595"));
    p.drawEllipse(center, 3.9, 2.8);
}

// A short, tapered paw with a broad pad. The root overlaps the belly.
void drawGroundPaw(QPainter &p, QPointF root, QPointF pad) {
    const QLineF axis(root, pad);
    const double length = axis.length();
    p.save();
    p.translate(root);
    p.rotate(-axis.angle());
    QPainterPath shape;
    shape.moveTo(-1, -2.5);
    shape.cubicTo(length * .45, -3.4, length + 3, -4.8, length + 3, 0);
    shape.cubicTo(length + 3, 4.2, length * .40, 4.1, -1, 2.5);
    shape.quadTo(-3, 0, -1, -2.5);
    p.setBrush(paw);
    p.setPen(line(outline, 1.5));
    p.drawPath(shape);
    p.restore();
}

void drawFloorPet(QPainter &p, PetPose pose, double t, bool speaking) {
    const double breath = std::sin(t * tau / (pose == PetPose::Sleep ? 3.7 : 2.8));
    const double step = std::sin(t * tau / gaitPeriod);
    const double bounce = std::abs(std::sin(t * std::numbers::pi));
    const bool crawl = pose == PetPose::Crawl;
    const bool sleep = pose == PetPose::Sleep;
    const bool play = pose == PetPose::Play;
    const bool dragged = pose == PetPose::Drag;

    if (crawl) {
        for (int i = 0; i < 2; ++i) {
            const auto foot = pawStep(t, 0.5 * i);
            const double x = 41 + 18 * i - foot.travel;
            drawGroundPaw(p, {42. + 16 * i, 87}, {x, 96 - 4 * foot.lift});
        }
    }
    p.save();
    if (dragged) {
        p.translate(50, 45);
        p.rotate(5 * std::sin(t * 4.5));
        p.translate(-50, -45);
    }
    const double bob = crawl ? -1.7 * std::abs(step) : play ? -1.5 * bounce : -0.65 * breath;
    p.translate(play ? -2 : 0, bob - (sleep ? 1.3 : 0));

    const double tailY = sleep ? 84 + breath : 75 + 4 * std::sin(t * (crawl ? 8 : 3));
    drawTail(p, tailY);
    if (!crawl) {
        drawGroundPaw(p, {43, 88}, {sleep ? 45. : 40., 94});
        drawGroundPaw(p, {58, 88}, {sleep ? 55. : 61., 94});
    }
    p.setBrush(belly);
    p.setPen(line(outline, 1.8));
    p.drawEllipse(QRectF(34, sleep ? 70 : 65, 33, 28));

    p.save();
    if (sleep)
        p.translate(-1.3, 9);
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
    const double pawY = pose == PetPose::Eat ? 74 + std::sin(12 * t) : sleep ? 89 : 82;
    const double armStep = crawl ? 2 * step : 0;
    drawGroundPaw(p, {39, sleep ? 86. : 81.}, {pawsIn ? 46. : 35., pawY + armStep});
    drawGroundPaw(p, {62, sleep ? 86. : 81.}, {pawsIn ? 56. : 66., pawY - armStep - (play ? 2 * bounce : 0)});
    if (pose == PetPose::Eat)
        drawSnack(p, {51, pawY - 1});
    p.restore();

    if (play)
        drawBall(p, t);
    if (sleep)
        drawSleepMark(p, t, true);
}

void drawSwingSeat(QPainter &p, QPointF center) {
    p.save();
    p.translate(center);
    QPainterPath plank;
    plank.moveTo(-31, -2);
    plank.quadTo(0, 2, 31, -2);
    plank.quadTo(33, -2, 32, 1);
    plank.lineTo(31, 4);
    plank.quadTo(0, 9, -31, 4);
    plank.quadTo(-34, 1, -31, -2);
    p.setBrush(QColor("#e3b480"));
    p.setPen(line(QColor("#8f644a"), 1.6));
    p.drawPath(plank);
    QPainterPath rim;
    rim.moveTo(-28, 0);
    rim.quadTo(0, 3.7, 28, 0);
    p.setBrush(Qt::NoBrush);
    p.setPen(line(QColor("#ffdfa8"), 1.3));
    p.drawPath(rim);
    p.restore();
}

// The two ropes form a parallelogram: their lengths and the seat width remain
// fixed, and each paw lies on its own rope throughout the whole swing.
void drawHangingPet(QPainter &p, PetPose pose, double t, bool speaking) {
    const bool sleep = pose == PetPose::Sleep;
    const double breath = std::sin(t * tau / (sleep ? 3.7 : 2.8));
    const double wave = std::sin(t * tau / 2.25);
    const double amplitude = pose == PetPose::Crawl || pose == PetPose::Play ? 0.10 : sleep ? 0.018 : 0.045;
    const double angle = amplitude * wave;
    const QPointF drop(80 * std::sin(angle), 80 * std::cos(angle));
    const QPointF seat = QPointF(50, 2.4) + drop;
    constexpr double ropeX[] = {24., 76.};
    for (double x : ropeX) {
        const QPointF hook(x, 2.4);
        p.setPen(line(QColor("#826653"), 3.3));
        p.drawLine(hook, hook + drop);
        p.setPen(line(QColor("#e6c59b"), 1.6));
        p.drawLine(hook, hook + drop);
        p.setPen(line(QColor("#786555"), 1.2));
        p.setBrush(QColor("#e8d8bb"));
        p.drawEllipse(hook, 3.0, 1.6);
    }

    drawSwingSeat(p, seat);
    QTransform body;
    body.translate(seat.x(), seat.y() - 1.5);
    body.rotate(-18 * angle);
    body.scale(0.83, 0.83);
    body.translate(-50, -90);
    p.save();
    p.setTransform(body, true);
    drawTail(p, 77 + 20 * angle);
    p.setBrush(belly);
    p.setPen(line(outline, 1.8));
    p.drawEllipse(QRectF(34, 65, 33, 28));
    // Two little hind paws hang over the rounded front of the plank.
    for (int i = 0; i < 2; ++i) {
        p.save();
        p.translate(41 + 19 * i, 89);
        p.rotate((i ? -9 : 9) + 75 * angle);
        p.setBrush(paw);
        p.drawEllipse(QRectF(-4.2, -1.5, 8.4, sleep ? 9.5 : 12.));
        p.restore();
    }
    p.save();
    p.translate(0, sleep ? 3 + breath * 0.3 : 0.5 * breath);
    drawGill(p, false, (sleep ? -10 : 0) + 3 * breath + 18 * angle);
    drawGill(p, true, (sleep ? -10 : 0) + 3 * breath - 18 * angle);
    drawFace(p, pose, t, speaking);
    if (pose == PetPose::Eat)
        drawSnack(p, {50, 70 + std::sin(t * 12)});
    p.restore();
    p.restore();

    for (int i = 0; i < 2; ++i) {
        const QPointF shoulder = body.map(QPointF(i ? 66 : 34, 79));
        const QPointF grip = QPointF(ropeX[i], 2.4) + 0.80 * drop;
        strokeLimb(p, shoulder, {(shoulder.x() + grip.x()) / 2, shoulder.y() + 2}, grip, 5.2);
        p.setPen(line(outline, 1.5));
        p.setBrush(paw);
        p.drawEllipse(grip, 4.1, 3.7);
        // A tiny thumb wrapping across the near side of the rope.
        p.setPen(line(outline, 1.1));
        p.drawLine(grip + QPointF(i ? -2.3 : 2.3, -0.7), grip + QPointF(0, 0.2));
    }
    if (pose == PetPose::Play) {
        p.save();
        p.translate(seat + QPointF(-33, -42));
        p.scale(0.58, 0.58);
        drawBall(p, t);
        p.restore();
    }
    if (sleep) {
        p.save();
        p.translate(-5, -25);
        drawSleepMark(p, t, true);
        p.restore();
    }
}

} // namespace

void paintPet(QPainter &p, const QRectF &bounds, PetPose pose, double seconds, PetEdge edge, bool speaking) {
    const double side = std::min(bounds.width(), bounds.height());
    if (side <= 0)
        return;
    const double t = std::max(0., seconds);
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(bounds.center() - QPointF(side / 2, side / 2));
    p.scale(side / 100, side / 100);
    if (pose == PetPose::Drag || edge == PetEdge::Bottom)
        drawFloorPet(p, pose, t, speaking);
    else if (edge == PetEdge::Top)
        drawHangingPet(p, pose, t, speaking);
    else
        drawWallPet(p, pose, t, edge == PetEdge::Right, speaking);
    p.restore();
}

} // namespace hexagon
