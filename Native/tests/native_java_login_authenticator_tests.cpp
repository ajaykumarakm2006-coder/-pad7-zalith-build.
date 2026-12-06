#include "native/auth/java_login_authenticator.hpp"
#include "native/auth/java_encryption_session.hpp"
#include "native/net/java_tcp_gateway.hpp"
#include "native/protocol/java_var_int.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <iostream>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

namespace {

using native::net::ConnectionId;
using native::net::JavaTcpGateway;
using native::net::JavaTcpGatewayCallbacks;
using native::net::JavaTcpGatewayConfig;
using native::auth::JavaLoginAuthenticator;
using native::auth::JavaLoginAuthenticatorCallbacks;
using native::auth::JavaLoginAuthenticatorConfig;

void check(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

#ifdef _WIN32
using TestSocket = SOCKET;
constexpr TestSocket InvalidSocket = INVALID_SOCKET;
void closeSocket(TestSocket socket) { closesocket(socket); }
#else
using TestSocket = int;
constexpr TestSocket InvalidSocket = -1;
void closeSocket(TestSocket socket) { ::close(socket); }
#endif

class SocketRuntime final {
public:
    SocketRuntime() {
#ifdef _WIN32
        WSADATA data{};
        check(WSAStartup(MAKEWORD(2, 2), &data) == 0,
            "test socket WSAStartup failed");
#endif
    }
    ~SocketRuntime() {
#ifdef _WIN32
        WSACleanup();
#endif
    }
};

void setTimeout(TestSocket socket, unsigned long milliseconds) {
#ifdef _WIN32
    DWORD timeout = static_cast<DWORD>(milliseconds);
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO,
        reinterpret_cast<char const*>(&timeout), static_cast<int>(sizeof(timeout)));
#else
    timeval timeout{};
    timeout.tv_sec = static_cast<time_t>(milliseconds / 1000UL);
    timeout.tv_usec = static_cast<suseconds_t>((milliseconds % 1000UL) * 1000UL);
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
#endif
}

void sendAll(TestSocket socket, std::span<std::uint8_t const> bytes) {
    std::size_t offset = 0U;
    while (offset < bytes.size()) {
#ifdef _WIN32
        const int sent = ::send(
            socket,
            reinterpret_cast<char const*>(bytes.data() + offset),
            static_cast<int>(bytes.size() - offset),
            0
        );
#else
        const int sent = static_cast<int>(::send(
            socket, bytes.data() + offset, bytes.size() - offset, 0
        ));
#endif
        check(sent > 0, "test client could not send all bytes");
        offset += static_cast<std::size_t>(sent);
    }
}

void receiveExact(TestSocket socket, std::span<std::uint8_t> bytes) {
    std::size_t offset = 0U;
    while (offset < bytes.size()) {
#ifdef _WIN32
        const int received = ::recv(
            socket,
            reinterpret_cast<char*>(bytes.data() + offset),
            static_cast<int>(bytes.size() - offset),
            0
        );
#else
        const int received = static_cast<int>(::recv(
            socket, bytes.data() + offset, bytes.size() - offset, 0
        ));
#endif
        check(received > 0, "test client could not receive all bytes");
        offset += static_cast<std::size_t>(received);
    }
}

TestSocket connectLoopback(std::uint16_t port) {
    TestSocket socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    check(socket != InvalidSocket, "test client socket creation failed");
    setTimeout(socket, 5000UL);

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    check(inet_pton(AF_INET, "127.0.0.1", &address.sin_addr) == 1,
        "invalid test loopback address");
#ifdef _WIN32
    const int connected = ::connect(
        socket, reinterpret_cast<sockaddr const*>(&address),
        static_cast<int>(sizeof(address))
    );
#else
    const int connected = ::connect(
        socket, reinterpret_cast<sockaddr const*>(&address), sizeof(address)
    );
#endif
    if (connected != 0) {
        closeSocket(socket);
        throw std::runtime_error("test client could not connect to Java gateway");
    }
    return socket;
}

std::uint32_t readVarIntFromBytes(
    std::span<std::uint8_t const> bytes,
    std::size_t& offset
) {
    std::uint32_t value = 0U;
    unsigned int shift = 0U;
    for (unsigned int i = 0U; i < 5U; ++i) {
        check(offset < bytes.size(), "unexpected end of packet VarInt");
        const auto byte = bytes[offset++];
        value |= static_cast<std::uint32_t>(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0U) {
            return value;
        }
        shift += 7U;
    }
    throw std::runtime_error("packet contains an overlong VarInt");
}

std::vector<std::uint8_t> receiveFrame(TestSocket socket) {
    std::vector<std::uint8_t> prefix;
    std::uint32_t length = 0U;
    unsigned int shift = 0U;
    bool complete = false;
    for (unsigned int i = 0U; i < 5U; ++i) {
        std::uint8_t byte = 0U;
        receiveExact(socket, std::span<std::uint8_t>(&byte, 1U));
        prefix.push_back(byte);
        length |= static_cast<std::uint32_t>(byte & 0x7FU) << shift;
        if ((byte & 0x80U) == 0U) {
            complete = true;
            break;
        }
        shift += 7U;
    }
    check(complete && length > 0U && length <= 4096U,
        "server returned invalid Java frame length");
    std::vector<std::uint8_t> payload(length);
    receiveExact(socket, payload);
    return payload;
}

void sendFramedPacket(TestSocket socket, std::span<std::uint8_t const> payload) {
    auto wire = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(payload.size())
    );
    wire.insert(wire.end(), payload.begin(), payload.end());
    sendAll(socket, wire);
}

std::vector<std::uint8_t> readByteArray(
    std::span<std::uint8_t const> packet,
    std::size_t& offset
) {
    const auto length = readVarIntFromBytes(packet, offset);
    check(length <= packet.size() - offset,
        "Encryption Request byte array exceeds packet bounds");
    std::vector<std::uint8_t> output(
        packet.begin() + static_cast<std::ptrdiff_t>(offset),
        packet.begin() + static_cast<std::ptrdiff_t>(offset + length)
    );
    offset += length;
    return output;
}

void appendByteArray(
    std::vector<std::uint8_t>& packet,
    std::span<std::uint8_t const> bytes
) {
    const auto length = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(bytes.size())
    );
    packet.insert(packet.end(), length.begin(), length.end());
    packet.insert(packet.end(), bytes.begin(), bytes.end());
}

std::vector<std::uint8_t> rsaEncrypt(
    std::span<std::uint8_t const> publicKeyDer,
    std::span<std::uint8_t const> plaintext
) {
    const unsigned char* cursor = publicKeyDer.data();
    EVP_PKEY* key = d2i_PUBKEY(
        nullptr, &cursor, static_cast<long>(publicKeyDer.size())
    );
    check(key != nullptr, "client could not decode server RSA public key");
    EVP_PKEY_CTX* context = EVP_PKEY_CTX_new(key, nullptr);
    EVP_PKEY_free(key);
    check(context != nullptr, "client could not create RSA context");
    check(EVP_PKEY_encrypt_init(context) > 0 &&
        EVP_PKEY_CTX_set_rsa_padding(context, RSA_PKCS1_PADDING) > 0,
        "client RSA encryption initialization failed");

    std::size_t outputLength = 0U;
    check(EVP_PKEY_encrypt(
        context, nullptr, &outputLength, plaintext.data(), plaintext.size()
    ) > 0, "client RSA output size query failed");
    std::vector<std::uint8_t> encrypted(outputLength);
    check(EVP_PKEY_encrypt(
        context, encrypted.data(), &outputLength, plaintext.data(), plaintext.size()
    ) > 0, "client RSA encryption failed");
    encrypted.resize(outputLength);
    EVP_PKEY_CTX_free(context);
    return encrypted;
}

std::vector<std::uint8_t> aesEncrypt(
    EVP_CIPHER_CTX* context,
    std::span<std::uint8_t const> plaintext
) {
    std::vector<std::uint8_t> output(plaintext.size() + EVP_MAX_BLOCK_LENGTH);
    int outputLength = 0;
    check(EVP_EncryptUpdate(
        context, output.data(), &outputLength,
        plaintext.data(), static_cast<int>(plaintext.size())
    ) == 1, "client AES CFB8 encrypt failed");
    check(outputLength >= 0 &&
        static_cast<std::size_t>(outputLength) == plaintext.size(),
        "client AES CFB8 encrypt returned wrong output size");
    output.resize(static_cast<std::size_t>(outputLength));
    return output;
}

std::vector<std::uint8_t> aesDecrypt(
    EVP_CIPHER_CTX* context,
    std::span<std::uint8_t const> ciphertext
) {
    std::vector<std::uint8_t> output(ciphertext.size() + EVP_MAX_BLOCK_LENGTH);
    int outputLength = 0;
    check(EVP_DecryptUpdate(
        context, output.data(), &outputLength,
        ciphertext.data(), static_cast<int>(ciphertext.size())
    ) == 1, "client AES CFB8 decrypt failed");
    check(outputLength >= 0 &&
        static_cast<std::size_t>(outputLength) == ciphertext.size(),
        "client AES CFB8 decrypt returned wrong output size");
    output.resize(static_cast<std::size_t>(outputLength));
    return output;
}

void testWorkerBasedHasJoinedAuthentication() {
    JavaTcpGateway gateway;
    std::mutex mutex;
    std::condition_variable condition;
    bool authenticated = false;
    bool rejected = false;
    bool httpCalled = false;
    bool replyQueued = false;
    std::string httpUrl;
    std::string verifiedName;
    std::string verifiedUuid;
    std::array<std::uint8_t, 16> untrustedLoginUuid{};
    std::thread::id authenticationCallbackThread{};
    const auto callerThread = std::this_thread::get_id();

    const native::auth::JavaHttpGet mockHttp = [&](std::string const& url) {
        {
            std::lock_guard lock(mutex);
            httpCalled = true;
            httpUrl = url;
        }
        condition.notify_all();
        return native::auth::JavaHttpResponse{
            200,
            R"({"id":"00112233445566778899aabbccddeeff","name":"NativeWorker","properties":[]})",
            {}
        };
    };

    JavaLoginAuthenticatorCallbacks authCallbacks;
    authCallbacks.on_authenticated = [&](
        ConnectionId connection,
        native::auth::VerifiedJavaProfile const& profile,
        std::array<std::uint8_t, 16> const& clientUuid
    ) {
        const std::array<std::uint8_t, 3> marker{0x55U, 0xAAU, 0x10U};
        const bool queued = gateway.sendPacket(connection, marker);
        {
            std::lock_guard lock(mutex);
            authenticated = true;
            verifiedName = profile.name;
            verifiedUuid = profile.uuid;
            untrustedLoginUuid = clientUuid;
            authenticationCallbackThread = std::this_thread::get_id();
            replyQueued = queued;
        }
        condition.notify_all();
    };
    authCallbacks.on_rejected = [&](ConnectionId, std::string const&) {
        {
            std::lock_guard lock(mutex);
            rejected = true;
        }
        condition.notify_all();
    };

    JavaLoginAuthenticatorConfig authConfig;
    authConfig.worker_count = 1U;
    authConfig.max_pending_verifications = 4U;
    JavaLoginAuthenticator authenticator(
        gateway, mockHttp, std::move(authCallbacks), authConfig
    );

    JavaTcpGatewayCallbacks gatewayCallbacks;
    gatewayCallbacks.on_login_start = [&](ConnectionId connection,
        native::protocol::JavaProtocolResult const& event) {
        return authenticator.onLoginStart(connection, event);
    };
    gatewayCallbacks.on_encryption_response = [&](ConnectionId connection,
        native::protocol::JavaProtocolResult const& event) {
        return authenticator.onEncryptionResponse(connection, event);
    };
    gatewayCallbacks.on_disconnect = [&](ConnectionId connection,
        native::net::DisconnectReason) {
        authenticator.onDisconnect(connection);
    };

    JavaTcpGatewayConfig gatewayConfig;
    gatewayConfig.tcp.bind_address = "127.0.0.1";
    gatewayConfig.tcp.port = 0U;
    gatewayConfig.tcp.max_connections = 2U;
    gatewayConfig.tcp.max_queued_bytes_per_connection = 4096U;
    gatewayConfig.tcp.max_queued_bytes_total = 16384U;
    gatewayConfig.sessions.max_sessions = 2U;
    gatewayConfig.sessions.max_frame_bytes = 2048U;
    gatewayConfig.sessions.max_input_chunk_bytes = 2048U;
    gatewayConfig.sessions.max_total_buffered_bytes = 4096U;

    std::string error;
    check(gateway.start(gatewayConfig, std::move(gatewayCallbacks), error),
        "authenticator gateway start failed: " + error);

    SocketRuntime runtime;
    TestSocket client = connectLoopback(gateway.boundPort());

    const std::string host = "localhost";
    std::vector<std::uint8_t> handshake{0x00U};
    const auto protocolVersion = native::protocol::encodeVarInt(777);
    handshake.insert(handshake.end(), protocolVersion.begin(), protocolVersion.end());
    const auto hostLength = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(host.size())
    );
    handshake.insert(handshake.end(), hostLength.begin(), hostLength.end());
    handshake.insert(handshake.end(), host.begin(), host.end());
    handshake.push_back(0x63U);
    handshake.push_back(0xDDU);
    handshake.push_back(0x02U);
    sendFramedPacket(client, handshake);

    const std::string username = "NativeWorker";
    std::vector<std::uint8_t> loginStart{0x00U};
    const auto usernameLength = native::protocol::encodeVarInt(
        static_cast<std::int32_t>(username.size())
    );
    loginStart.insert(loginStart.end(), usernameLength.begin(), usernameLength.end());
    loginStart.insert(loginStart.end(), username.begin(), username.end());
    // Deliberately fake UUID bytes: the callback must use the Mojang-verified
    // profile UUID, never this pre-authentication Login Start value.
    untrustedLoginUuid.fill(0xAAU);
    loginStart.insert(
        loginStart.end(), untrustedLoginUuid.begin(), untrustedLoginUuid.end()
    );
    sendFramedPacket(client, loginStart);

    const auto encryptionRequest = receiveFrame(client);
    std::size_t offset = 0U;
    check(readVarIntFromBytes(encryptionRequest, offset) == 1U,
        "authenticator did not send Encryption Request");
    check(readVarIntFromBytes(encryptionRequest, offset) == 0U,
        "vanilla server ID was not empty");
    const auto publicKey = readByteArray(encryptionRequest, offset);
    const auto verifyToken = readByteArray(encryptionRequest, offset);
    check(offset + 1U == encryptionRequest.size() && encryptionRequest[offset] == 1U,
        "Encryption Request did not ask for online authentication");

    std::array<std::uint8_t, 16> sharedSecret{};
    for (std::size_t i = 0U; i < sharedSecret.size(); ++i) {
        sharedSecret[i] = static_cast<std::uint8_t>(i * 5U + 7U);
    }
    const auto encryptedSecret = rsaEncrypt(publicKey, sharedSecret);
    const auto encryptedToken = rsaEncrypt(publicKey, verifyToken);
    std::vector<std::uint8_t> encryptionResponse{0x01U};
    appendByteArray(encryptionResponse, encryptedSecret);
    appendByteArray(encryptionResponse, encryptedToken);

    EVP_CIPHER_CTX* clientEncrypt = EVP_CIPHER_CTX_new();
    EVP_CIPHER_CTX* clientDecrypt = EVP_CIPHER_CTX_new();
    check(clientEncrypt != nullptr && clientDecrypt != nullptr,
        "client CFB8 context allocation failed");
    check(EVP_EncryptInit_ex(
        clientEncrypt, EVP_aes_128_cfb8(), nullptr,
        sharedSecret.data(), sharedSecret.data()
    ) == 1, "client outbound CFB8 initialization failed");
    check(EVP_DecryptInit_ex(
        clientDecrypt, EVP_aes_128_cfb8(), nullptr,
        sharedSecret.data(), sharedSecret.data()
    ) == 1, "client inbound CFB8 initialization failed");

    // Encryption Response travels unencrypted; the gateway switches the stream
    // after its RSA/token checks, then the verifier is queued off the I/O thread.
    sendFramedPacket(client, encryptionResponse);

    {
        std::unique_lock lock(mutex);
        check(condition.wait_for(lock, std::chrono::seconds(5), [&] {
            return authenticated || rejected;
        }), "worker-based hasJoined authentication did not complete");
        check(!rejected, "mock hasJoined response was rejected");
        check(httpCalled, "mock HTTPS transport was not called");
        check(httpUrl.find("username=NativeWorker") != std::string::npos,
            "hasJoined request did not include the Login Start username");
        check(httpUrl.find("&serverId=") != std::string::npos,
            "hasJoined request omitted the Java server hash");
        check(verifiedName == "NativeWorker",
            "authenticated callback did not receive the verified profile name");
        check(verifiedUuid == "00112233445566778899aabbccddeeff",
            "authenticated callback did not receive the verified Mojang UUID");
        check(authenticationCallbackThread != callerThread,
            "hasJoined verification callback ran on the caller thread");
        check(replyQueued,
            "authenticated callback could not queue an encrypted response");
        check(untrustedLoginUuid == std::array<std::uint8_t, 16>{
            0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU,
            0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU, 0xAAU
        }, "client-supplied UUID was unexpectedly rewritten");
        check(verifiedUuid != "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
            "client-supplied UUID was mistaken for the verified profile UUID");
    }

    // Gateway encrypts packet-length prefix and payload with the stream cipher.
    const auto encryptedReply = [&] {
        std::array<std::uint8_t, 4> bytes{};
        receiveExact(client, bytes);
        return std::vector<std::uint8_t>(bytes.begin(), bytes.end());
    }();
    const auto decryptedReply = aesDecrypt(clientDecrypt, encryptedReply);
    const std::array<std::uint8_t, 4> expectedReply{0x03U, 0x55U, 0xAAU, 0x10U};
    check(std::equal(
        decryptedReply.begin(), decryptedReply.end(),
        expectedReply.begin(), expectedReply.end()
    ), "authenticated callback response was not correctly AES-encrypted");

    EVP_CIPHER_CTX_free(clientEncrypt);
    EVP_CIPHER_CTX_free(clientDecrypt);
    closeSocket(client);
    gateway.stop();
    authenticator.stop();
}

} // namespace

int main() {
    try {
        testWorkerBasedHasJoinedAuthentication();
        std::cout << "Native Java login authenticator tests: all tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "Native Java login authenticator tests failed: " << error.what() << '\n';
        return 1;
    }
}
