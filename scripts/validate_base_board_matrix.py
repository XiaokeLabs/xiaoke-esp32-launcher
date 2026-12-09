#!/usr/bin/env python3
"""Validate that every published Base variant has a complete board contract.

The board catalog is the source of build identities.  This check deliberately
does not turn upstream candidates into supported boards: a variant must already
have a Core adapter, an exact screen profile, an input path, and a documented
network hand-off before it can be built or exported to the App repository.
"""
from __future__ import annotations

import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def valid_native_exit(controls: dict) -> bool:
    # 按输入能力校验，而不是在平台或构建工具里维护型号白名单。
    capability = {"touch-hold-3s": "touch", "adc-ok-hold-3s": "adc-keys", "adc-set-hold-3s": "adc-keys",
                  "expander-key-hold-3s": "expander-keys",
                  "head-touch-hold-3s": "head-touch"}.get(controls.get("exit_method"))
    return capability is not None and capability in controls.get("navigation", [])


def _display_size(display: str) -> tuple[int, int]:
    match = re.search(r"-(\d+)x(\d+)$", display)
    if not match:
        raise ValueError(f"display must end with WIDTHxHEIGHT: {display!r}")
    return int(match.group(1)), int(match.group(2))


def validate() -> list[str]:
    catalog = json.loads((ROOT / "catalog/base-boards.json").read_text())
    adapters = json.loads((ROOT / "main/boards/adapters.json").read_text())
    errors: list[str] = []
    names = {entry["name"] for entry in catalog["variants"]}
    if names != set(adapters):
        errors.append("catalog/base-boards.json and adapters.json have different variants")

    required_flow = {
        "store", "installed_apps", "browse_filter_sort", "app_detail",
        "download_install", "remove_app", "network_setup", "base_update",
        "factory_recovery", "app_exit", "account_pairing",
    }
    for entry in catalog["variants"]:
        name = entry["name"]
        adapter = adapters.get(name)
        if not adapter:
            continue
        board_dir = ROOT / "main/boards" / adapter["directory"]
        if not board_dir.is_dir():
            errors.append(f"{name}: adapter directory is missing")
            continue
        if not any(board_dir.glob("*.cc")) and not any(board_dir.glob("*.cpp")):
            errors.append(f"{name}: no board implementation source")
        for filename in ("board_config.h", "board.cmake", "sdkconfig.defaults"):
            if not (board_dir / filename).is_file():
                errors.append(f"{name}: missing {filename}")

        port_path = board_dir / "port.json"
        if not port_path.is_file():
            errors.append(f"{name}: missing port.json")
            continue
        port = json.loads(port_path.read_text())
        if "touch" in port and "touch_config" in port and port["touch"] != port["touch_config"]:
            errors.append(f"{name}: conflicting duplicate touch configuration")
        if port.get("target") != entry["target"]:
            errors.append(f"{name}: port target does not match catalog")
        if name not in port.get("variants", []):
            errors.append(f"{name}: port does not declare this exact variant")
        memory = {**port.get("memory", {}), **port.get("memory_variants", {}).get(name, {})}
        if (entry.get("flash_mb") not in {4, 8, 16, 32} or
                memory.get("flash_mb") != entry.get("flash_mb") or
                memory.get("psram") not in {"none", "quad", "oct", "hex"} or
                memory.get("psram") != entry.get("psram") or
                memory.get("flash_mode") != entry.get("flash_mode") or
                memory.get("psram_mb") != entry.get("psram_mb")):
            errors.append(f"{name}: Flash/PSRAM contract does not match catalog")
        screen = port.get("screen")
        if not isinstance(screen, dict):
            errors.append(f"{name}: missing screen contract")
        else:
            try:
                expected_size = _display_size(entry["display"])
                variant_size = port.get("screen_variants", {}).get(name)
                actual_size = (variant_size["width"], variant_size["height"]) if variant_size else (screen["width"], screen["height"])
                if actual_size != expected_size:
                    errors.append(f"{name}: screen size does not match catalog")
                inset = screen.get("safe_inset_px", 0)
                if type(inset) is not int or not 0 <= inset < min(actual_size) / 2:
                    errors.append(f"{name}: invalid display safe inset")
                if screen.get("orientation") not in {"native", "transposed", "board-defined"}:
                    errors.append(f"{name}: invalid screen orientation")
            except (KeyError, TypeError, ValueError):
                errors.append(f"{name}: incomplete screen contract")
        controls = port.get("controls")
        if not isinstance(controls, dict) or not controls.get("kind"):
            errors.append(f"{name}: missing controls contract")
        elif not isinstance(controls.get("exit_gpio"), int) or not -1 <= controls["exit_gpio"] <= 63:
            errors.append(f"{name}: invalid App exit GPIO")
        elif controls["exit_gpio"] != entry.get("exit_gpio"):
            errors.append(f"{name}: App exit GPIO does not match catalog")
        elif controls["exit_gpio"] == -1 and not valid_native_exit(controls):
            errors.append(f"{name}: non-GPIO App exit requires a matching native input contract")
        network = port.get("network")
        if not isinstance(network, dict) or network.get("handoff") != "xiaoke_net/nvs":
            errors.append(f"{name}: network handoff must be xiaoke_net/nvs")
        flow = port.get("base_ui_flow")
        if not isinstance(flow, list) or set(flow) != required_flow:
            errors.append(f"{name}: Base UI flow is incomplete")
    return errors


if __name__ == "__main__":
    errors = validate()
    if errors:
        raise SystemExit("\n".join(errors))
    print("Base board contracts valid")
