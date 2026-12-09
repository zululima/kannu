#pragma once

#include <QCoreApplication>
#include <QPointer>
#include <QThreadPool>

#include <exception>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

#include "kannu/models.h"

namespace kannu::models {

// Runs body on the application's thread, unless the guarded object is gone by then. The
// guard is made on that thread; it may be copied on any other.
inline void post(const QPointer<QObject>& guard, std::function<void()> body) {
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [guard, body = std::move(body)] {
            if (guard) body();
        },
        Qt::QueuedConnection);
}

// Every ChatService call blocks until Marmot answers, so it runs on the thread pool. Its result
// or its error comes back on the application's thread, unless the guarded object is gone.
template <typename Work, typename Done>
void inBackground(QObject* receiver, Work work, Done done,
                  std::function<void(const Error&)> failed) {
    QPointer<QObject> guard(receiver);
    QThreadPool::globalInstance()->start(
        [guard, work = std::move(work), done = std::move(done), failed = std::move(failed)]() mutable {
            using Result = std::invoke_result_t<Work&>;
            std::function<void()> deliver;
            try {
                if constexpr (std::is_void_v<Result>) {
                    work();
                    deliver = [done]() mutable { done(); };
                } else {
                    auto result = std::make_shared<Result>(work());
                    deliver = [done, result]() mutable { done(std::move(*result)); };
                }
            } catch (const Error& error) {
                deliver = [failed, error] { failed(error); };
            } catch (const std::exception& error) {
                deliver = [failed, error = Error(Error::Code::other, error.what())] { failed(error); };
            }
            post(guard, std::move(deliver));
        });
}

}  // namespace kannu::models
