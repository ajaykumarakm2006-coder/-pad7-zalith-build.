#pragma once

#include "ll/api/mod/NativeMod.h"

#include <future>
#include <thread>

namespace native_java_gateway {

class JavaStatusListener {
public:
    explicit JavaStatusListener(ll::mod::NativeMod& mod);
    ~JavaStatusListener();

    JavaStatusListener(JavaStatusListener const&)            = delete;
    JavaStatusListener& operator=(JavaStatusListener const&) = delete;

    bool start();
    void stop();

private:
    void run(std::stop_token token, std::promise<bool> startup);

    ll::mod::NativeMod& mMod;
    std::jthread        mThread;
};

} // namespace native_java_gateway
