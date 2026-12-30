#include <QTest>
#include "core/Result.hpp"

using namespace cove;

class TestResult : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void testOkConstruction();
    void testErrorConstruction();
    void testValueAccess();
    void testErrorAccess();
    void testBoolConversion();
    void testMap();
    void testAndThen();
    void testOrElse();
    void testValueOr();
    void testVoidResult();
};

void TestResult::testOkConstruction() {
    Result<int> result = Ok(42);
    QVERIFY(result.isOk());
    QVERIFY(!result.isError());
    QCOMPARE(result.value(), 42);
}

void TestResult::testErrorConstruction() {
    Result<int> result{Err("Test error", 1)};
    QVERIFY(!result.isOk());
    QVERIFY(result.isError());
    QCOMPARE(result.error().code, 1);
    QCOMPARE(result.error().message, QString("Test error"));
}

void TestResult::testValueAccess() {
    Result<QString> result = Ok(QString("hello"));
    QCOMPARE(result.value(), QString("hello"));
}

void TestResult::testErrorAccess() {
    Result<int> result{Err("Not found", 2)};
    QCOMPARE(result.error().code, 2);
}

void TestResult::testBoolConversion() {
    Result<int> ok = Ok(1);
    Result<int> err{Err("error")};

    if (ok) {
        QVERIFY(true);
    } else {
        QFAIL("Ok result should convert to true");
    }

    if (err) {
        QFAIL("Error result should convert to false");
    } else {
        QVERIFY(true);
    }
}

void TestResult::testMap() {
    Result<int> result = Ok(21);
    auto mapped = result.map([](int v) { return v * 2; });

    QVERIFY(mapped.isOk());
    QCOMPARE(mapped.value(), 42);

    Result<int> error{Err("error")};
    auto mappedError = error.map([](int v) { return v * 2; });

    QVERIFY(mappedError.isError());
}

void TestResult::testAndThen() {
    auto divide = [](int v) -> Result<int> {
        if (v == 0) {
            return Result<int>(Err("Division by zero", 3));
        }
        return Ok(100 / v);
    };

    Result<int> result = Ok(10);
    auto chained = result.andThen(divide);

    QVERIFY(chained.isOk());
    QCOMPARE(chained.value(), 10);

    Result<int> zero = Ok(0);
    auto chainedZero = zero.andThen(divide);

    QVERIFY(chainedZero.isError());
}

void TestResult::testOrElse() {
    Result<int> error{Err("error")};
    auto recovered = error.orElse([](const Error&) -> Result<int> {
        return Ok(42);
    });

    QVERIFY(recovered.isOk());
    QCOMPARE(recovered.value(), 42);

    Result<int> ok = Ok(10);
    auto notRecovered = ok.orElse([](const Error&) -> Result<int> {
        return Ok(42);
    });

    QVERIFY(notRecovered.isOk());
    QCOMPARE(notRecovered.value(), 10);
}

void TestResult::testValueOr() {
    Result<int> ok = Ok(42);
    QCOMPARE(ok.valueOr(0), 42);

    Result<int> error{Err("error")};
    QCOMPARE(error.valueOr(99), 99);
}

void TestResult::testVoidResult() {
    Result<void> ok = Result<void>::ok();
    QVERIFY(ok.isOk());

    Result<void> error{Err("error")};
    QVERIFY(error.isError());
}

QTEST_MAIN(TestResult)
#include "TestResult.moc"
