#include <QElapsedTimer>
#include <QTest>
#include <QThread>
#include <atomic>
#include "transfer/BandwidthLimiter.hpp"

using namespace cove;

class TestBandwidthLimiter : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testUnlimited();
    void testLimitedRate();
    void testSetLimit();
    void testNegativeLimit();
    void testDisable();
    void testZeroAndNegativeBytes();
    void testCancelInterruptsThrottle();
    void testMultipleConsumers();
    void testMultiThreadedConsumers();
};

void TestBandwidthLimiter::testUnlimited() {
    BandwidthLimiter limiter;
    QVERIFY(!limiter.isEnabled());

    QElapsedTimer timer;
    timer.start();

    limiter.throttle(1000000); // 1MB

    QVERIFY2(timer.elapsed() < 50, qPrintable(QString("Expected < 50ms, got %1ms").arg(timer.elapsed())));
}

void TestBandwidthLimiter::testLimitedRate() {
    BandwidthLimiter limiter;
    limiter.setLimit(20000); // 20 KB/s
    QVERIFY(limiter.isEnabled());
    QCOMPARE(limiter.limit(), static_cast<qint64>(20000));

    QElapsedTimer timer;
    timer.start();

    // 4 KB at 20 KB/s should take ~200ms
    limiter.throttle(4000);

    const qint64 elapsed = timer.elapsed();
    QVERIFY2(elapsed >= 120, qPrintable(QString("Expected >= 120ms, got %1ms").arg(elapsed)));
}

void TestBandwidthLimiter::testSetLimit() {
    BandwidthLimiter limiter;

    limiter.setLimit(50000);
    QCOMPARE(limiter.limit(), static_cast<qint64>(50000));
    QVERIFY(limiter.isEnabled());

    limiter.setLimit(100000);
    QCOMPARE(limiter.limit(), static_cast<qint64>(100000));

    limiter.setLimit(0);
    QVERIFY(!limiter.isEnabled());
}

void TestBandwidthLimiter::testNegativeLimit() {
    BandwidthLimiter limiter;
    limiter.setLimit(-5000);
    QCOMPARE(limiter.limit(), static_cast<qint64>(0));
    QVERIFY(!limiter.isEnabled());
}

void TestBandwidthLimiter::testDisable() {
    BandwidthLimiter limiter;
    limiter.setLimit(1000);
    QVERIFY(limiter.isEnabled());

    limiter.setEnabled(false);
    QVERIFY(!limiter.isEnabled());

    QElapsedTimer timer;
    timer.start();
    limiter.throttle(1000000);
    QVERIFY2(timer.elapsed() < 50, qPrintable(QString("Expected < 50ms, got %1ms").arg(timer.elapsed())));
}

void TestBandwidthLimiter::testZeroAndNegativeBytes() {
    BandwidthLimiter limiter;
    limiter.setLimit(1000);

    QElapsedTimer timer;
    timer.start();

    limiter.throttle(0);
    limiter.throttle(-500);

    QVERIFY2(timer.elapsed() < 50, qPrintable(QString("Expected < 50ms, got %1ms").arg(timer.elapsed())));
}

void TestBandwidthLimiter::testCancelInterruptsThrottle() {
    BandwidthLimiter limiter;
    limiter.setLimit(1000); // 1 KB/s (10 KB would normally take ~10 seconds)

    std::atomic<bool> cancel{false};
    QThread* canceller = QThread::create([&cancel]() {
        QThread::msleep(80);
        cancel.store(true);
    });

    QElapsedTimer timer;
    timer.start();
    canceller->start();

    limiter.throttle(10000, &cancel);

    const qint64 elapsed = timer.elapsed();
    canceller->wait();
    delete canceller;

    QVERIFY2(elapsed < 500, qPrintable(QString("Cancel should abort throttle quickly, took %1ms").arg(elapsed)));
}

void TestBandwidthLimiter::testMultipleConsumers() {
    BandwidthLimiter limiter;
    limiter.setLimit(40000); // 40 KB/s

    QElapsedTimer timer;
    timer.start();

    // 10 * 2KB = 20KB at 40KB/s -> ~500ms
    for (int i = 0; i < 10; ++i) {
        limiter.throttle(2000);
    }

    const qint64 elapsed = timer.elapsed();
    QVERIFY2(elapsed >= 300, qPrintable(QString("Expected >= 300ms, got %1ms").arg(elapsed)));
}

void TestBandwidthLimiter::testMultiThreadedConsumers() {
    BandwidthLimiter limiter;
    limiter.setLimit(40000); // 40 KB/s shared across 2 threads

    QElapsedTimer timer;
    timer.start();

    auto workerFn = [&limiter]() {
        for (int i = 0; i < 5; ++i) {
            limiter.throttle(2000); // 10KB per thread -> 20KB combined
        }
    };

    QThread* t1 = QThread::create(workerFn);
    QThread* t2 = QThread::create(workerFn);
    t1->start();
    t2->start();
    QVERIFY(t1->wait(5000));
    QVERIFY(t2->wait(5000));
    delete t1;
    delete t2;

    const qint64 elapsed = timer.elapsed();
    QVERIFY2(elapsed >= 300, qPrintable(QString("Expected >= 300ms for 20KB @ 40KB/s, got %1ms").arg(elapsed)));
}

QTEST_MAIN(TestBandwidthLimiter)
#include "TestBandwidthLimiter.moc"
