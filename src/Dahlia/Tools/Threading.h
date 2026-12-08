#pragma once

#include "Dahlia/Tools/Tools-API.h"
#include <thread>

namespace DH {
    class DH_TOOLS_API Thread {
    public:
        Thread() : mThread(), mThreadFinished(false), mThreadStarted(false) {
        }
        template<typename Fn, typename... Args>
        Thread(Fn &&Fx, Args &&... Ax): mThread(std::forward<Fn>(Fx), std::forward<Args>(Ax)...), mThreadFinished(false), mThreadStarted(true)
        {}
        Thread(const Thread &) = delete;
        Thread(Thread &&t) noexcept : mThread(std::move(t.mThread)), mThreadFinished(t.mThreadFinished.load()),
                                      mThreadStarted(true) {
        }

        virtual ~Thread() {
            if (mThread.joinable()) {
                mThreadRequestStop.store(true);
                mThread.join();
            }
        }

        Thread &operator=(Thread &&t) noexcept {
            this->Stop();
            mThread = std::move(t.mThread);
            mThreadFinished.store(t.mThreadFinished.load());
            mThreadStarted = t.mThreadStarted;

            return *this;
        }

        template<class Fn, class... Args>
        void Start(Fn &&Fx, Args &&... Ax) {
            Stop();
            mThreadFinished.store(false);
            mThreadRequestStop.store(false);
            mThreadStarted = true;
            mThread = std::move(std::thread(std::forward<Fn>(Fx), std::forward<Args>(Ax)...));
        }

        void Stop() {
            if (!mThreadFinished.load()) {
                mThreadFinished.store(true);
                mThreadRequestStop.store(true);
            }
            if(mThread.joinable())
                mThread.join();
        }

        void Join() {
            if (mThread.joinable())
                mThread.join();
        }

        void Detach() {
            if (!mThreadFinished.load()) {
                mThread.detach();
            }
        }

        // Called from inside the worker, so it must not join (a thread cannot join itself); the owner joins in
        // Stop(), Join(), Start() or the destructor
        void MarkAsFinished() {
            mThreadFinished.store(true);
        }

        [[nodiscard]] bool ShouldStop() const { return mThreadRequestStop.load(); }
        [[nodiscard]] bool IsRunning() const { return (!mThreadFinished.load()) && mThreadStarted; }
        [[nodiscard]] bool HasFinished() const { return mThreadFinished.load() && mThreadStarted; }

        [[nodiscard]] std::thread &GetThread() { return mThread; }

    protected:
        std::thread mThread;
        bool mThreadStarted = false;
        std::atomic<bool> mThreadFinished;
        std::atomic<bool> mThreadRequestStop;
    };
}
