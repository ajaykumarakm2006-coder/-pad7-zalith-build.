#pragma once

#include "native/auth/java_has_joined_verifier.hpp"
#include "native/net/java_tcp_gateway.hpp"

#include <array>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace native::auth {

struct JavaLoginAuthenticatorConfig {
    std::size_t worker_count{2U};
    std::size_t max_pending_verifications{48U};
    // Leave empty unless session verification must bind to the original
    // client IP, equivalent to prevent-proxy-connections behaviour.
    std::string client_ip;
};

struct JavaLoginAuthenticatorCallbacks {
    // Runs on an authentication worker thread, never on BDS's server thread
    // or the socket I/O thread. The receiver must schedule any BDS operation
    // onto the BDS server thread before registering a player.
    std::function<void(
        net::ConnectionId,
        VerifiedJavaProfile const&,
        std::array<std::uint8_t, 16> const& untrusted_login_start_uuid
    )> on_authenticated;

    // Optional failure observer. If absent, the Java TCP connection is closed.
    std::function<void(net::ConnectionId, std::string const&)> on_rejected;
};

// Bridges the gateway's Login Start / Encryption Response callbacks to
// Mojang's online-mode hasJoined verifier. RSA and AES setup run in the
// gateway's I/O callback; blocking HTTPS requests are queued onto a fixed,
// bounded worker pool. It does not create a BDS player or map a Bedrock account.
class JavaLoginAuthenticator final {
public:
    JavaLoginAuthenticator(
        net::JavaTcpGateway& gateway,
        JavaHttpGet http_get,
        JavaLoginAuthenticatorCallbacks callbacks,
        JavaLoginAuthenticatorConfig config = {}
    );
    ~JavaLoginAuthenticator();

    JavaLoginAuthenticator(JavaLoginAuthenticator const&) = delete;
    JavaLoginAuthenticator& operator=(JavaLoginAuthenticator const&) = delete;

    [[nodiscard]] bool onLoginStart(
        net::ConnectionId connection,
        protocol::JavaProtocolResult const& event
    );

    [[nodiscard]] bool onEncryptionResponse(
        net::ConnectionId connection,
        protocol::JavaProtocolResult const& event
    );

    // Connect this to JavaTcpGatewayCallbacks::on_disconnect.
    void onDisconnect(net::ConnectionId connection) noexcept;

    // Stop accepting authentication jobs, drop queued work, and join workers.
    // Call during module shutdown after stopping new gateway callbacks.
    void stop() noexcept;

    [[nodiscard]] std::size_t pendingVerifications() const noexcept;

private:
    struct PendingLogin;
    struct VerificationJob {
        net::ConnectionId connection{0U};
        std::shared_ptr<PendingLogin> login;
        std::string serverHash;
    };

    void workerLoop() noexcept;

    net::JavaTcpGateway& mGateway;
    JavaHttpGet mHttpGet;
    JavaLoginAuthenticatorCallbacks mCallbacks;
    JavaLoginAuthenticatorConfig mConfig;

    mutable std::mutex mMutex;
    std::condition_variable mCondition;
    std::unordered_map<net::ConnectionId, std::shared_ptr<PendingLogin>> mConnections;
    std::deque<VerificationJob> mJobs;
    std::vector<std::thread> mWorkers;
    bool mStopping{false};
};

} // namespace native::auth
