#pragma once

#include <QCoreApplication>
#include <QThread>

#include <functional>

namespace kannu::test {

// Runs the event loop until the condition holds, for up to two seconds, without a fixed sleep.
inline bool eventually(const std::function<bool()>& condition) {
    for (int i = 0; i < 400; ++i) {
        if (condition()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(5);
    }
    return condition();
}

}  // namespace kannu::test
