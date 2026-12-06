#include "pet_behavior.h"
#include <QPainter>
#include <QtTest>

using namespace hexagon;

class PetBehaviorTests : public QObject {
    Q_OBJECT
  private slots:
    void faceKeepsItsOrientationAndShape() {
        // Test the visible face. A perimeter test alone still passes with the old upside-down sprite.
        for (auto edge : {PetEdge::Bottom, PetEdge::Right, PetEdge::Top, PetEdge::Left}) {
            double restingAspect = 0;
            for (auto pose : {PetPose::Idle, PetPose::Crawl, PetPose::Sleep, PetPose::Play,
                              PetPose::Hungry, PetPose::Eat}) {
                QImage frame(200, 200, QImage::Format_ARGB32_Premultiplied);
                frame.fill(Qt::transparent);
                QPainter p(&frame);
                paintPet(p, frame.rect(), pose, 0.4, edge, false);
                p.end();
                QRect eyes, cheeks, face;
                for (int y = 0; y < frame.height(); ++y) {
                    for (int x = 0; x < frame.width(); ++x) {
                        const auto pixel = frame.pixel(x, y);
                        if (pixel == qRgb(255, 225, 236))
                            face |= QRect(x, y, 1, 1);
                        if (pixel == qRgb(80, 56, 73))
                            eyes |= QRect(x, y, 1, 1);
                        if (pixel == qRgb(240, 162, 189))
                            cheeks |= QRect(x, y, 1, 1);
                    }
                }
                // Food can cover the mouth. The cheeks remain visible in every pose.
                const QByteArray context = "edge=" + QByteArray::number(int(edge)) +
                                           " pose=" + QByteArray::number(int(pose));
                QVERIFY2(!face.isEmpty() && !eyes.isEmpty() && !cheeks.isEmpty(), context.constData());
                QVERIFY2(eyes.center().y() < cheeks.center().y(), context.constData());
                const double aspect = double(face.width()) / face.height();
                if (pose == PetPose::Idle)
                    restingAspect = aspect;
                QVERIFY2(qAbs(aspect / restingAspect - 1.) < 0.12, context.constData());
            }
        }
    }

    void followsAllFourEdges() {
        const QRect work(-200, -30, 180, 120);
        const QSize pet(20, 20);
        const QPoint start(-200, 70);
        PetTrack track(work, pet, start);
        QCOMPARE(track.position(), start);
        QCOMPARE(track.edge(), PetEdge::Bottom);
        track.advance(160);
        QCOMPARE(track.position(), QPoint(-40, 70));
        QCOMPARE(track.edge(), PetEdge::Right);
        track.advance(100);
        QCOMPARE(track.position(), QPoint(-40, -30));
        QCOMPARE(track.edge(), PetEdge::Top);
        track.advance(160);
        QCOMPARE(track.position(), QPoint(-200, -30));
        QCOMPARE(track.edge(), PetEdge::Left);
        track.advance(100);
        QCOMPARE(track.position(), start);
        track.advance(520 * 10 + 0.25);
        track.advance(0.75);
        QCOMPARE(track.position(), start + QPoint(1, 0));
    }

    void projectsDropsIntoAvailableGeometry() {
        const QRect work(50, 80, 250, 150);
        const QSize pet(30, 30);
        QCOMPARE(PetTrack(work, pet, {74, 151}).position(), QPoint(50, 151));
        QCOMPARE(PetTrack(work, pet, {160, 90}).position(), QPoint(160, 80));
        QCOMPARE(PetTrack(work, pet, {269, 130}).position(), QPoint(270, 130));
        QCOMPARE(PetTrack(work, pet, {160, 260}).position(), QPoint(160, 200));
        PetTrack tiny(QRect(-40, 10, 15, 20), pet, {});
        tiny.advance(1000);
        QCOMPARE(tiny.position(), QPoint(-40, 10));
        PetTrack skinny(QRect(20, 30, 30, 130), pet, {30, 80});
        for (int i = 0; i < 30; ++i) {
            skinny.advance(9.25);
            QCOMPARE(skinny.position().x(), 20);
            QVERIFY(skinny.position().y() >= 30 && skinny.position().y() <= 130);
        }
    }

    void crawlsPlaysNapsAndWakesByItself() {
        PetBehavior pet(100000);
        bool crawled = false, played = false, slept = false, woke = false;
        for (int sec = 1; sec <= 500; ++sec) {
            QVERIFY(!pet.tick(1, 100000 + sec));
            crawled |= pet.pose() == PetPose::Crawl;
            played |= pet.pose() == PetPose::Play;
            if (pet.pose() == PetPose::Sleep)
                slept = true;
            else if (slept)
                woke = true;
        }
        QVERIFY(crawled);
        QVERIFY(played);
        QVERIFY(slept);
        QVERIFY(woke);
    }

    void hungerPersistsAndOnlyAnnouncesOncePerMeal() {
        constexpr qint64 start = 100000;
        constexpr qint64 meal = start + 45 * 60;
        PetBehavior first(start);
        QCOMPARE(first.lastFedSec(), start);
        QVERIFY(!first.tick(0, meal - 1));
        QVERIFY(first.tick(0, meal));
        QCOMPARE(first.pose(), PetPose::Hungry);
        QVERIFY(first.isHungry(meal));
        QVERIFY(!first.tick(1, meal + 1));

        PetBehavior reloaded(meal + 10, first.lastFedSec(), first.lastHungerNoticeSec());
        QVERIFY(reloaded.isHungry(meal + 10));
        QVERIFY(!reloaded.tick(0, meal + 10));
        reloaded.feed(meal + 10);
        QCOMPARE(reloaded.pose(), PetPose::Eat);
        QVERIFY(!reloaded.isHungry(meal + 10));
        PetBehavior fed(meal + 20, reloaded.lastFedSec(), reloaded.lastHungerNoticeSec());
        QVERIFY(!fed.tick(1, meal + 20));
        QVERIFY(fed.tick(1, meal + 10 + 45 * 60));
        PetBehavior newSession(start + 86400, start);
        QVERIFY(newSession.tick(0, start + 86400));
    }

    void sleepingDefersHungerAndInteractionWakesPet() {
        PetBehavior pet(100000);
        pet.sleep();
        QCOMPARE(pet.pose(), PetPose::Sleep);
        QVERIFY(!pet.tick(0, 104000));
        pet.wake();
        QCOMPARE(pet.pose(), PetPose::Idle);
        QVERIFY(pet.tick(0, 104000));
        pet.play();
        QCOMPARE(pet.pose(), PetPose::Play);
        pet.sleep();
        pet.feed(104001);
        QCOMPARE(pet.pose(), PetPose::Eat);
        QVERIFY(!pet.isHungry(104001));
    }
};

QTEST_APPLESS_MAIN(PetBehaviorTests)
#include "pet_behavior_tests.moc"
