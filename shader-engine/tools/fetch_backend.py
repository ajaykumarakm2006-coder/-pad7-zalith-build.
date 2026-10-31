#!/usr/bin/env python3
"""Fetch the exact compile/test renderer. Does not install it in Minecraft."""
import hashlib
import json
from pathlib import Path
import urllib.request

root = Path(__file__).resolve().parents[1]
lock = json.loads((root / "gradle/vulkanmod.lock.json").read_text())
destination = root / "libs/vulkanmod-pinned.jar"
destination.parent.mkdir(exist_ok=True)
if not destination.exists() or hashlib.sha256(destination.read_bytes()).hexdigest() != lock["sha256"]:
    with urllib.request.urlopen(lock["url"], timeout=120) as response:
        data = response.read(128 * 1024 * 1024 + 1)
    if hashlib.sha256(data).hexdigest() != lock["sha256"]:
        raise SystemExit("VulkanMod SHA-256 mismatch")
    temporary = destination.with_suffix(".tmp")
    temporary.write_bytes(data)
    temporary.replace(destination)
print(f"Verified {destination.name}: {lock['sha256']}")
