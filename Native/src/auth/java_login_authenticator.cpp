#include "native/auth/java_login_authenticator.hpp"

#include "native/auth/java_encryption_session.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

namespace native::auth {

struct JavaLoginAuthenticator::PendingLogin {
    std::string username;
    std::array<std::uint8_t, 16> loginStartUuid{};
    std::shared_ptr<JavaEncryptionSession> encryption;
    bool encryptionResponseSeen{false};
    bool verificationComplete{false};
};

struct JavaLoginAuthenticator::VerificationJob {
    net::ConnectionId connection{0U};
    std::shared_ptr<PendingLogin> login;
    std::string serverHash;
};

JavaLoginAuthenticator::JavaLoginAuthenticator(
    net::JavaTcpGateway& gateway,
    JavaHttpGet http_get,
    JavaLoginAuthenticatorCallbacks callbacks,
    JavaLoginAuthenticatorConfig config
)
    : mGateway(gateway),
      mHttpGet(std::move(http_get)),
      mCallbacks(std::move(callbacks)),
      mConfig(std::move(config)) {
    if (!mHttpGet) {
        throw std::invalid_argument("Java login authenticator requires an HTTPS GET transport");
    }
    if (!mCallbacks.on_authenticated) {
        throw std::invalid_argument("Java login authenticator requires an authenticated callback");
    }
    if (mConfig.worker_count == 0U || mConfig.worker_count > 8U ||
        mConfig.max_pending_verifications == 0U) {
        throw std::invalid_argument("Java login authenticator worker/queue limits are invalid");
    }

    mWorkers.reserve(mConfig.worker_count);
    try {
        for (std::size_t i = 0U; i < mConfig.worker_count; ++i) {
            mWorkers.emplace_back([this] { workerLoop(); });
        }
    } catch (...) {
        stop();
        throw;
    }
}

JavaLoginAuthenticator::~JavaLoginAuthenticator() {
    stop();
}

bool JavaLoginAuthenticator::onLoginStart(
    net::ConnectionId connection,
    protocol::JavaProtocolResult const& event
) {
    if (connection == 0U ||
        event.event != protocol::JavaProtocolEvent::login_start ||
        event.login_username.empty()) {
        return false;
    }

    std::string error;
    auto encryption = JavaEncryptionSession::create("", error);
    if (!encryption) {
        return false;
    }

    auto pending = std::make_shared<PendingLogin>();
    pending->username = event.login_username;
    pending->loginStartUuid = event.login_uuid;
    pending->encryption = std::shared_ptr<JavaEncryptionSession>(std::move(encryption));
    const auto encryptionRequest = pending->encryption->buildEncryptionRequestPacket();

    {
        std::lock_guard lock(mMutex);
        if (mStopping || mConnections.contains(connection)) {
            return false;
        }
        mConnections.emplace(connection, pending);
    }

    if (!mGateway.sendPacket(connection, encryptionRequest)) {
        onDisconnect(connection);
        return false;
    }
    return true;
}

bool JavaLoginAuthenticator::onEncryptionResponse(
    net::ConnectionId connection,
    protocol::JavaProtocolResult const& event
) {
    if (connection == 0U ||
        event.event != protocol::JavaProtocolEvent::encryption_response) {
        return false;
    }

    std::shared_ptr<PendingLogin> pending;
    {
        std::lock_guard lock(mMutex);
        if (mStopping) {
            return false;
        }
        const auto found = mConnections.find(connection);
        if (found == mConnections.end() || found->second->encryptionResponseSeen) {
            return false;
        }
        pending = found->second;
        pending->encryptionResponseSeen = true;
    }

    std::string serverHash;
    std::string error;
    if (!pending->encryption->acceptEncryptionResponse(
            event.encrypted_shared_secret,
            event.encrypted_verify_token,
            serverHash,
            error
        )) {
        onDisconnect(connection);
        return false;
    }

    if (!mGateway.enableEncryption(connection, pending->encryption, error)) {
        onDisconnect(connection);
        return false;
    }

    {
        std::lock_guard lock(mMutex);
        const auto found = mConnections.find(connection);
        if (mStopping || found == mConnections.end() || found->second != pending) {
            return false;
        }
        if (mJobs.size() >= mConfig.max_pending_verifications) {
            mConnections.erase(found);
            return false;
        }
        mJobs.push_back(VerificationJob{
            .connection = connection,
            .login = pending,
            .serverHash = std::move(serverHash)
        });
    }
    mCondition.notify_one();
    return true;
}

void JavaLoginAuthenticator::onDisconnect(net::ConnectionId connection) noexcept {
    std::lock_guard lock(mMutex);
    mConnections.erase(connection);
}

void JavaLoginAuthenticator::stop() noexcept {
    {
        std::lock_guard lock(mMutex);
        if (mStopping) {
            return;
        }
        mStopping = true;
        mJobs.clear();
        mConnections.clear();
    }
    mCondition.notify_all();

    for (auto& worker : mWorkers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    mWorkers.clear();
}

std::size_t JavaLoginAuthenticator::pendingVerifications() const noexcept {
    std::lock_guard lock(mMutex);
    return mJobs.size();
}

void JavaLoginAuthenticator::workerLoop() noexcept {
    for (;;) {
        VerificationJob job;
        {
            std::unique_lock lock(mMutex);
            mCondition.wait(lock, [this] {
                return mStopping || !mJobs.empty();
            });
            if (mStopping) {
                return;
            }
            job = std::move(mJobs.front());
            mJobs.pop_front();
        }

        VerifiedJavaProfile profile;
        std::string error;
        const bool verified = JavaHasJoinedVerifier::verify(
            job.login->username,
            job.serverHash,
            mConfig.client_ip,
            mHttpGet,
            profile,
            error
        );

        bool connectionStillPending = false;
        {
            std::lock_guard lock(mMutex);
            const auto found = mConnections.find(job.connection);
            connectionStillPending =
                !mStopping &&
                found != mConnections.end() &&
                found->second == job.login;
            if (connectionStillPending && !verified) {
                mConnections.erase(found);
            } else if (connectionStillPending) {
                job.login->verificationComplete = true;
            }
        }

        if (!connectionStillPending) {
            continue;
        }

        if (!verified) {
            if (mCallbacks.on_rejected) {
                try {
                    mCallbacks.on_rejected(job.connection, error);
                } catch (...) {
                    // The connection is still closed below if an observer throws.
                }
            }
            (void)mGateway.disconnect(job.connection, net::DisconnectReason::protocol_error);
            continue;
        }

        try {
            mCallbacks.on_authenticated(
                job.connection,
                profile,
                job.login->loginStartUuid
            );
        } catch (...) {
            (void)mGateway.disconnect(job.connection, net::DisconnectReason::callback_error);
        }
    }
}

} // namespace native::auth
