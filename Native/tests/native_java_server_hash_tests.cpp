#include "native/auth/java_server_hash.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void testSha1SignedHexNegativeVector() {
    const auto result = native::auth::minecraftJavaServerHash("abc", {}, {});
    check(result == "-5666c1c9b8f97e9545c1da8e87af3d93632f2763",
        "Java signed SHA-1 hex encoding failed the abc vector");
}

void testEmptySecretAndPublicKeyVector() {
    const auto result = native::auth::minecraftJavaServerHash("", {}, {});
    check(result == "-25c65c11a194b4f2cdaa40106a9fe76f5027f8f7",
        "empty server hash vector did not match Java's signed representation");
}

void testCombinedServerIdSecretAndDerKeyVector() {
    std::vector<std::uint8_t> secret(16U);
    for (std::size_t i = 0U; i < secret.size(); ++i) {
        secret[i] = static_cast<std::uint8_t>(i);
    }
    const std::vector<std::uint8_t> publicKey{
        0x30U, 0x82U, 0x01U, 0x0AU, 0x02U, 0x82U, 0x01U, 0x01U
    };
    const auto result = native::auth::minecraftJavaServerHash("", secret, publicKey);
    check(result == "-52e00738802fc768b13e047b94290f6b8e929345",
        "Java server hash did not include secret then public key in the expected order");
}

void testPositiveServerHashVector() {
    std::vector<std::uint8_t> secret(16U);
    for (std::size_t i = 0U; i < secret.size(); ++i) {
        secret[i] = static_cast<std::uint8_t>(i);
    }
    const std::vector<std::uint8_t> publicKey{
        0x30U, 0x82U, 0x01U, 0x0AU, 0x02U, 0x82U, 0x01U, 0x01U
    };
    const auto result = native::auth::minecraftJavaServerHash("Notch", secret, publicKey);
    check(result == "2554a84a635e6c7a887074968852b5522f302e5b",
        "positive Java server hash vector failed");
}

} // namespace

int main() {
    try {
        testSha1SignedHexNegativeVector();
        testEmptySecretAndPublicKeyVector();
        testCombinedServerIdSecretAndDerKeyVector();
        testPositiveServerHashVector();
        std::cout << "Native Java server hash tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native Java server hash tests failed: " << error.what() << '\n';
        return 1;
    }
}
