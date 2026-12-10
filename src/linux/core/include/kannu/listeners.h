#pragma once

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "kannu/chat_service.h"

namespace kannu {

// Handlers that a Subscription ends. Destroying the subscription waits for its handler if that
// runs, so no handler runs after it is gone; a handler never destroys its own subscription.
template <typename Value>
class Listeners : public std::enable_shared_from_this<Listeners<Value>> {
public:
    std::unique_ptr<Subscription> add(std::function<void(const Value&)> handler) {
        auto listener = std::make_shared<Listener>();
        listener->handler = std::move(handler);
        std::lock_guard lock(mutex_);
        const int id = next_++;
        all_.emplace(id, std::move(listener));
        return std::make_unique<Ending>(this->shared_from_this(), id);
    }

    int count() {
        std::lock_guard lock(mutex_);
        return static_cast<int>(all_.size());
    }

    void deliver(const Value& value) {
        std::vector<std::shared_ptr<Listener>> reached;
        {
            std::lock_guard lock(mutex_);
            for (const auto& [id, listener] : all_) reached.push_back(listener);
        }
        for (const auto& listener : reached) {
            std::lock_guard lock(listener->running);
            if (listener->isActive) listener->handler(value);
        }
    }

private:
    struct Listener {
        std::mutex running;
        bool isActive = true;
        std::function<void(const Value&)> handler;
    };

    class Ending final : public Subscription {
    public:
        Ending(std::shared_ptr<Listeners> listeners, int id)
            : listeners_(std::move(listeners)), id_(id) {}

        ~Ending() override {
            std::shared_ptr<Listener> listener;
            {
                std::lock_guard lock(listeners_->mutex_);
                auto found = listeners_->all_.find(id_);
                if (found == listeners_->all_.end()) return;
                listener = std::move(found->second);
                listeners_->all_.erase(found);
            }
            std::lock_guard lock(listener->running);
            listener->isActive = false;
        }

    private:
        std::shared_ptr<Listeners> listeners_;
        int id_;
    };

    std::mutex mutex_;
    int next_ = 0;
    std::map<int, std::shared_ptr<Listener>> all_;
};

}  // namespace kannu
