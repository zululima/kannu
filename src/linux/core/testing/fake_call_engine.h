#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "kannu/call_engine.h"
#include "kannu/listeners.h"

namespace kannu::test {

// A call engine that connects nothing and records what it was asked. Its descriptions are
// "offer:" and "answer:" followed by the engine's name for the link.
class FakeCallEngine final : public CallEngine {
public:
    void setStartFailure(std::optional<Error> failure) {
        std::lock_guard lock(mutex_);
        startFailure_ = std::move(failure);
    }

    // Reports a link's state as WebRTC would, on the calling thread.
    void report(CallLinkState state, const std::string& link) { feeds_->deliver({link, state}); }
    int openFeeds() { return feeds_->count(); }

    int startCount() { return locked(startCount_); }
    int stopCount() { return locked(stopCount_); }
    bool isMuted() { return locked(isMuted_); }
    std::vector<std::string> offered() { return locked(offered_); }
    std::vector<std::pair<std::string, std::string>> answered() { return locked(answered_); }
    std::vector<std::pair<std::string, std::string>> accepted() { return locked(accepted_); }
    std::vector<std::string> closed() { return locked(closed_); }

    void start() override {
        std::lock_guard lock(mutex_);
        if (startFailure_) throw *startFailure_;
        ++startCount_;
    }
    void stop() override {
        std::lock_guard lock(mutex_);
        ++stopCount_;
    }
    void setMuted(bool muted) override {
        std::lock_guard lock(mutex_);
        isMuted_ = muted;
    }
    std::string offer(const std::string& link) override {
        std::lock_guard lock(mutex_);
        offered_.push_back(link);
        return "offer:" + link;
    }
    std::string answer(const std::string& link, const std::string& offer) override {
        std::lock_guard lock(mutex_);
        answered_.emplace_back(link, offer);
        return "answer:" + link;
    }
    void accept(const std::string& answer, const std::string& link) override {
        std::lock_guard lock(mutex_);
        accepted_.emplace_back(link, answer);
    }
    void close(const std::string& link) override {
        std::lock_guard lock(mutex_);
        closed_.push_back(link);
    }
    std::unique_ptr<Subscription> updates(
        std::function<void(const CallLinkUpdate&)> onUpdate) override {
        return feeds_->add(std::move(onUpdate));
    }

private:
    template <typename Value>
    Value locked(const Value& value) {
        std::lock_guard lock(mutex_);
        return value;
    }

    std::mutex mutex_;
    std::optional<Error> startFailure_;
    int startCount_ = 0;
    int stopCount_ = 0;
    bool isMuted_ = false;
    std::vector<std::string> offered_;
    std::vector<std::pair<std::string, std::string>> answered_;
    std::vector<std::pair<std::string, std::string>> accepted_;
    std::vector<std::string> closed_;
    std::shared_ptr<Listeners<CallLinkUpdate>> feeds_ =
        std::make_shared<Listeners<CallLinkUpdate>>();
};

}  // namespace kannu::test
