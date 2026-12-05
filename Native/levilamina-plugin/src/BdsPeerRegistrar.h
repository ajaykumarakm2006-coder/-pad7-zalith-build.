#pragma once

#include "JavaTranslationPeer.h"

#include "mc/network/NetworkIdentifier.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace native_java_gateway {

struct BdsPeerRegistrationResult {
    bool accepted{false};
    std::optional<NetworkIdentifier> identifier;
    std::string error;
};

// Schedules peer registration on BDS's server thread. It is intentionally not
// invoked automatically by module startup: callers must provide a real
// translated peer and must own its lifetime through login/disconnect.
class BdsPeerRegistrar final {
public:
    using Completion = std::function<void(BdsPeerRegistrationResult)>;

    [[nodiscard]] static bool schedule(
        std::shared_ptr<JavaTranslationPeer> peer,
        Completion completion,
        std::string& error
    );
};

} // namespace native_java_gateway
