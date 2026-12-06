#include "native/auth/java_has_joined_verifier.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using native::auth::JavaHasJoinedVerifier;
using native::auth::JavaHttpResponse;
using native::auth::VerifiedJavaProfile;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void testBuildsCorrectHttpsUrlAndOptionalIp() {
    std::string error;
    const auto url = JavaHasJoinedVerifier::buildRequestUrl(
        "Steve", "-7c9d5b0044c130109a5d7b5fb5c317c02b4e28c1", "", error
    );
    check(error.empty(), "valid hasJoined URL arguments were rejected");
    check(url ==
        "https://sessionserver.mojang.com/session/minecraft/hasJoined?username=Steve&serverId=-7c9d5b0044c130109a5d7b5fb5c317c02b4e28c1",
        "hasJoined URL did not match the official query format");

    const auto withIp = JavaHasJoinedVerifier::buildRequestUrl(
        "Alex", "0", "2001:db8::1", error
    );
    check(error.empty(), "optional client IP was rejected");
    check(withIp.ends_with("&ip=2001%3Adb8%3A%3A1"),
        "optional client IP was not safely URL-encoded");
}

void testRejectsMalformedRequestValues() {
    std::string error;
    check(JavaHasJoinedVerifier::buildRequestUrl("Bad Name", "1234", "", error).empty(),
        "username with whitespace was accepted");
    check(!error.empty(), "invalid username did not provide an error");

    check(JavaHasJoinedVerifier::buildRequestUrl("Steve", "not-a-hash", "", error).empty(),
        "malformed server hash was accepted");
}

void testParsesAndNormalizesVerifiedProfile() {
    const std::string body = R"json({
        "id":"AABBCCDDEEFF00112233445566778899",
        "name":"sTeVe",
        "properties":[
            {"name":"textures","value":"eyJ0ZXh0dXJlcyI6e30=","signature":"abc"},
            {"name":"extra","value":"line\\nwith \\\"quotes\\\""}
        ]
    })json";
    VerifiedJavaProfile profile;
    std::string error;
    check(JavaHasJoinedVerifier::parseProfileResponse(body, "Steve", profile, error),
        "valid Mojang profile response was rejected: " + error);
    check(profile.uuid == "aabbccddeeff00112233445566778899",
        "profile UUID was not normalized");
    check(profile.name == "sTeVe", "returned profile name was changed");
}

void testRejectsInvalidUuidAndNameMismatch() {
    VerifiedJavaProfile profile;
    std::string error;

    check(!JavaHasJoinedVerifier::parseProfileResponse(
        R"({"id":"not-a-uuid","name":"Steve","properties":[]})",
        "Steve", profile, error
    ), "malformed profile UUID was accepted");

    check(!JavaHasJoinedVerifier::parseProfileResponse(
        R"({"id":"aabbccddeeff00112233445566778899","name":"Alex","properties":[]})",
        "Steve", profile, error
    ), "profile name mismatch was accepted");
}

void testVerifyCallsTransportAndAcceptsOnlyHttp200() {
    const std::string body =
        R"({"id":"0123456789abcdef0123456789abcdef","name":"Steve","properties":[]})";
    bool called = false;
    std::string requestedUrl;
    const native::auth::JavaHttpGet mock = [&](std::string const& url) {
        called = true;
        requestedUrl = url;
        return JavaHttpResponse{200, body, {}};
    };

    VerifiedJavaProfile profile;
    std::string error;
    check(JavaHasJoinedVerifier::verify("Steve", "1234abcd", "", mock, profile, error),
        "mocked successful hasJoined request failed: " + error);
    check(called, "hasJoined HTTP transport was not called");
    check(requestedUrl.find("username=Steve") != std::string::npos,
        "hasJoined HTTP transport received the wrong URL");
    check(profile.uuid == "0123456789abcdef0123456789abcdef",
        "verified UUID was not returned");

    const native::auth::JavaHttpGet notFound = [](std::string const&) {
        return JavaHttpResponse{204, {}, {}};
    };
    check(!JavaHasJoinedVerifier::verify("Steve", "1234abcd", "", notFound,
        profile, error), "HTTP 204 was incorrectly accepted as online authentication");
}

void testTransportErrorsAndMalformedBodiesFailClosed() {
    VerifiedJavaProfile profile;
    std::string error;
    const native::auth::JavaHttpGet transportFailure = [](std::string const&) {
        return JavaHttpResponse{0, {}, "TLS handshake failure"};
    };
    check(!JavaHasJoinedVerifier::verify("Steve", "1234abcd", "", transportFailure,
        profile, error), "HTTPS transport failure was accepted");

    const native::auth::JavaHttpGet malformedBody = [](std::string const&) {
        return JavaHttpResponse{200, R"({"id":"123","name":"Steve"})", {}};
    };
    check(!JavaHasJoinedVerifier::verify("Steve", "1234abcd", "", malformedBody,
        profile, error), "malformed Mojang profile JSON was accepted");
}

} // namespace

int main() {
    try {
        testBuildsCorrectHttpsUrlAndOptionalIp();
        testRejectsMalformedRequestValues();
        testParsesAndNormalizesVerifiedProfile();
        testRejectsInvalidUuidAndNameMismatch();
        testVerifyCallsTransportAndAcceptsOnlyHttp200();
        testTransportErrorsAndMalformedBodiesFailClosed();
        std::cout << "Native Java hasJoined verifier tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native Java hasJoined verifier tests failed: " << error.what() << '\n';
        return 1;
    }
}
