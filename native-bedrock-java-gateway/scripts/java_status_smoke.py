#!/usr/bin/env python3
"""Loopback smoke test for the Java status endpoint exposed by the native mod."""

import json
import socket
import struct
import time

HOST = "127.0.0.1"
PORT = 25578
TIMEOUT = 3.0


def encode_varint(value: int) -> bytes:
    out = bytearray()
    value &= 0xFFFFFFFF
    while True:
        part = value & 0x7F
        value >>= 7
        if value:
            part |= 0x80
        out.append(part)
        if not value:
            return bytes(out)


def decode_varint(stream: socket.socket) -> int:
    value = 0
    for index in range(5):
        byte = read_exact(stream, 1)[0]
        value |= (byte & 0x7F) << (7 * index)
        if not byte & 0x80:
            return value
    raise RuntimeError("VarInt exceeds five bytes")


def read_exact(stream: socket.socket, count: int) -> bytes:
    chunks = bytearray()
    while len(chunks) < count:
        part = stream.recv(count - len(chunks))
        if not part:
            raise RuntimeError("Unexpected EOF from Java status listener")
        chunks.extend(part)
    return bytes(chunks)


def send_frame(stream: socket.socket, packet: bytes) -> None:
    stream.sendall(encode_varint(len(packet)) + packet)


def read_frame(stream: socket.socket) -> bytes:
    length = decode_varint(stream)
    if length <= 0 or length > 8192:
        raise RuntimeError(f"Invalid Java packet frame length: {length}")
    return read_exact(stream, length)


def handshake(next_state: int) -> bytes:
    host = b"localhost"
    body = (
        encode_varint(0)
        + encode_varint(769)
        + encode_varint(len(host))
        + host
        + struct.pack(">H", PORT)
        + encode_varint(next_state)
    )
    return body


def check_status_and_ping() -> None:
    with socket.create_connection((HOST, PORT), timeout=TIMEOUT) as stream:
        stream.settimeout(TIMEOUT)
        send_frame(stream, handshake(1))
        send_frame(stream, encode_varint(0))
        response = read_frame(stream)
        packet_id = decode_varint_from_bytes(response)
        if packet_id != 0:
            raise RuntimeError(f"Expected status packet id 0, got {packet_id}")
        offset = len(encode_varint(packet_id))
        json_length, consumed = decode_varint_from_bytes_with_length(response[offset:])
        offset += consumed
        status = json.loads(response[offset : offset + json_length].decode("utf-8"))
        description = status.get("description", {}).get("text", "")
        if "status stage only" not in description:
            raise RuntimeError(f"Unexpected status description: {description!r}")

        ping = struct.pack(">q", time.time_ns() & 0x7FFFFFFFFFFFFFFF)
        send_frame(stream, encode_varint(1) + ping)
        pong = read_frame(stream)
        if pong != encode_varint(1) + ping:
            raise RuntimeError("Status ping payload was not echoed exactly")


def decode_varint_from_bytes(data: bytes) -> int:
    return decode_varint_from_bytes_with_length(data)[0]


def decode_varint_from_bytes_with_length(data: bytes) -> tuple[int, int]:
    value = 0
    for index in range(5):
        if index >= len(data):
            raise RuntimeError("Truncated VarInt")
        byte = data[index]
        value |= (byte & 0x7F) << (7 * index)
        if not byte & 0x80:
            return value, index + 1
    raise RuntimeError("VarInt exceeds five bytes")


def check_login_is_explicitly_rejected() -> None:
    with socket.create_connection((HOST, PORT), timeout=TIMEOUT) as stream:
        stream.settimeout(TIMEOUT)
        send_frame(stream, handshake(2))
        username = b"JavaSmoke"
        login_start = encode_varint(0) + encode_varint(len(username)) + username
        send_frame(stream, login_start)
        disconnect = read_frame(stream)
        packet_id, offset = decode_varint_from_bytes_with_length(disconnect)
        if packet_id != 0:
            raise RuntimeError(f"Expected login disconnect packet id 0, got {packet_id}")
        text_length, consumed = decode_varint_from_bytes_with_length(disconnect[offset:])
        message = json.loads(disconnect[offset + consumed : offset + consumed + text_length])
        reason = message.get("text", "")
        if "translation is not implemented" not in reason:
            raise RuntimeError(f"Login was not rejected with the expected notice: {reason!r}")


if __name__ == "__main__":
    check_status_and_ping()
    check_login_is_explicitly_rejected()
    print("PASS: Java status, ping/pong, and explicit not-yet-implemented login disconnect")
