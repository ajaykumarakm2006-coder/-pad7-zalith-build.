cmake_minimum_required(VERSION 3.20)

project(Native VERSION 0.1.0 LANGUAGES CXX)

find_package(OpenSSL REQUIRED COMPONENTS Crypto)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(native_protocol STATIC
    src/auth/bedrock_login_packet.cpp
    src/auth/java_server_hash.cpp
    src/auth/java_encryption_session.cpp
    src/auth/java_has_joined_verifier.cpp
    src/auth/java_login_authenticator.cpp
    src/auth/viaproxy_bedrock_account_store.cpp
    src/auth/bedrock_skin_jwt.cpp
    src/json/value.cpp
    src/net/bounded_packet_queue.cpp
    src/protocol/java_var_int.cpp
    src/protocol/java_frame_decoder.cpp
    src/protocol/java_session_manager.cpp
    src/protocol/java_protocol_session.cpp
    src/net/tcp_server.cpp
    src/net/java_tcp_gateway.cpp
)

target_include_directories(native_protocol
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(native_protocol PUBLIC cxx_std_20)

find_package(Threads REQUIRED)
target_link_libraries(native_protocol PUBLIC Threads::Threads OpenSSL::Crypto)

add_executable(native_status_server
    apps/native_status_server.cpp
)
target_link_libraries(native_status_server PRIVATE native_protocol)
target_compile_features(native_status_server PRIVATE cxx_std_20)

if(WIN32)
    target_link_libraries(native_protocol PUBLIC ws2_32)


endif()

if(MSVC)
    target_compile_options(native_protocol PRIVATE /W4 /permissive-)
else()
    target_compile_options(native_protocol PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wsign-conversion
    )
endif()

include(CTest)

if(BUILD_TESTING)
    add_executable(native_protocol_tests
        tests/native_protocol_tests.cpp
    )
    target_link_libraries(native_protocol_tests PRIVATE native_protocol)
    target_compile_features(native_protocol_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_protocol_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_protocol_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_protocol_tests COMMAND native_protocol_tests)

    add_executable(native_tcp_server_tests
        tests/native_tcp_server_tests.cpp
    )
    target_link_libraries(native_tcp_server_tests PRIVATE native_protocol)
    target_compile_features(native_tcp_server_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_tcp_server_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_tcp_server_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_tcp_server_tests COMMAND native_tcp_server_tests)

    add_executable(native_session_manager_tests
        tests/native_session_manager_tests.cpp
    )
    target_link_libraries(native_session_manager_tests PRIVATE native_protocol)
    target_compile_features(native_session_manager_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_session_manager_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_session_manager_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_session_manager_tests COMMAND native_session_manager_tests)

    add_executable(native_java_tcp_gateway_tests
        tests/native_java_tcp_gateway_tests.cpp
    )
    target_link_libraries(native_java_tcp_gateway_tests PRIVATE native_protocol)
    target_compile_features(native_java_tcp_gateway_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_java_tcp_gateway_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_java_tcp_gateway_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_java_tcp_gateway_tests COMMAND native_java_tcp_gateway_tests)

    add_executable(native_protocol_session_tests
        tests/native_protocol_session_tests.cpp
    )
    target_link_libraries(native_protocol_session_tests PRIVATE native_protocol)
    target_compile_features(native_protocol_session_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_protocol_session_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_protocol_session_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_protocol_session_tests COMMAND native_protocol_session_tests)

    add_executable(native_bounded_packet_queue_tests
        tests/native_bounded_packet_queue_tests.cpp
    )
    target_link_libraries(native_bounded_packet_queue_tests PRIVATE native_protocol)
    target_compile_features(native_bounded_packet_queue_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_bounded_packet_queue_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_bounded_packet_queue_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_bounded_packet_queue_tests COMMAND native_bounded_packet_queue_tests)

    add_executable(native_bedrock_login_packet_tests
        tests/native_bedrock_login_packet_tests.cpp
    )
    target_link_libraries(native_bedrock_login_packet_tests PRIVATE native_protocol)
    target_compile_features(native_bedrock_login_packet_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_bedrock_login_packet_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_bedrock_login_packet_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_bedrock_login_packet_tests COMMAND native_bedrock_login_packet_tests)


    add_executable(native_java_server_hash_tests
        tests/native_java_server_hash_tests.cpp
    )
    target_link_libraries(native_java_server_hash_tests PRIVATE native_protocol)
    target_compile_features(native_java_server_hash_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_java_server_hash_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_java_server_hash_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_java_server_hash_tests COMMAND native_java_server_hash_tests)


    add_executable(native_java_encryption_tests
        tests/native_java_encryption_tests.cpp
    )
    target_link_libraries(native_java_encryption_tests PRIVATE native_protocol OpenSSL::Crypto)
    target_compile_features(native_java_encryption_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_java_encryption_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_java_encryption_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_java_encryption_tests COMMAND native_java_encryption_tests)


    add_executable(native_java_has_joined_tests
        tests/native_java_has_joined_tests.cpp
    )
    target_link_libraries(native_java_has_joined_tests PRIVATE native_protocol)
    target_compile_features(native_java_has_joined_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_java_has_joined_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_java_has_joined_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_java_has_joined_tests COMMAND native_java_has_joined_tests)


    add_executable(native_java_login_authenticator_tests
        tests/native_java_login_authenticator_tests.cpp
    )
    target_link_libraries(native_java_login_authenticator_tests PRIVATE native_protocol OpenSSL::Crypto)
    target_compile_features(native_java_login_authenticator_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_java_login_authenticator_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_java_login_authenticator_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_java_login_authenticator_tests COMMAND native_java_login_authenticator_tests)


    add_executable(native_viaproxy_bedrock_account_store_tests
        tests/native_viaproxy_bedrock_account_store_tests.cpp
    )
    target_link_libraries(native_viaproxy_bedrock_account_store_tests PRIVATE native_protocol OpenSSL::Crypto)
    target_compile_features(native_viaproxy_bedrock_account_store_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_viaproxy_bedrock_account_store_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_viaproxy_bedrock_account_store_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_viaproxy_bedrock_account_store_tests COMMAND native_viaproxy_bedrock_account_store_tests)


    add_executable(native_bedrock_skin_jwt_tests
        tests/native_bedrock_skin_jwt_tests.cpp
    )
    target_link_libraries(native_bedrock_skin_jwt_tests PRIVATE native_protocol OpenSSL::Crypto)
    target_compile_features(native_bedrock_skin_jwt_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(native_bedrock_skin_jwt_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(native_bedrock_skin_jwt_tests PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wconversion
            -Wsign-conversion
        )
    endif()
    add_test(NAME native_bedrock_skin_jwt_tests COMMAND native_bedrock_skin_jwt_tests)

endif()
