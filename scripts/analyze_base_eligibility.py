#!/usr/bin/env python3
"""Audit which pinned upstream board variants can host the XiaoKe Launcher UI.

This is deliberately an audit tool, not a release switch.  A positive result
means that the upstream board appears to have a display, an input path and a
network board class.  It still requires a real Core adapter and hardware
verification before it can enter catalog/base-boards.json.  Keeping this
distinction prevents a generic diagnostic build from becoming a falsely
supported Base image.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DISPLAY = re.compile(
    r"(?:GetDisplay\s*\(|\b(?:LcdDisplay|OledDisplay|EpaperDisplay|Display)\s*[*&]|"
    r"esp_lcd_new_panel|lv_display|custom_lcd_display|EpdDisplay|ePaper|EPAPER)", re.I
)
INPUT = re.compile(
    r"(?:\bButton\b|button_|OnClick|OnLongPress|OnPressDown|\bTouch\b|touch_|"
    r"\bEncoder\b|encoder_|\bKey\b|key_|\bKnob\b|knob_)", re.I
)
NETWORK = re.compile(
    r"(?:WifiBoard|Ml307Board|Nt26Board|EthernetBoard|RndisBoard|DualNetworkBoard|"
    r"wifi_board|ml307_board|nt26_board|dual_network_board|ethernet_board|rndis_board)", re.I
)


def source_text(board_root: Path) -> str:
    if not board_root.is_dir():
        return ""
    files = sorted(set(board_root.rglob("*.cc")) | set(board_root.rglob("*.cpp")) |
                   set(board_root.rglob("*.h")) | set(board_root.rglob("*.hpp")))
    return "\n".join(path.read_text(encoding="utf-8", errors="ignore") for path in files)


def classify(variant: dict, board_root: Path, adapter_names: set[str]) -> dict:
    text = source_text(board_root)
    has_display = bool(DISPLAY.search(text))
    # A board that only mentions the no-op display is not a Base display.
    if has_display and not re.search(
        r"(?:LcdDisplay|OledDisplay|EpaperDisplay|EpdDisplay|esp_lcd_new_panel|lv_display|custom_lcd_display|ePaper|EPAPER)",
        text,
        re.I,
    ):
        has_display = False
    has_input = bool(INPUT.search(text))
    has_network = bool(NETWORK.search(text))
    # Hardware suitability is evaluated independently of the SDK gate.  A
    # board with a usable display/input/network path remains a migration
    # candidate even when the pinned upstream code currently needs IDF 6.1.
    # It still requires a real adapter and a build against the locked SDK.
    if not has_display:
        status = "review_display_signal_missing"
    elif not has_input:
        status = "review_input_signal_missing"
    elif not has_network:
        status = "review_network_signal_missing"
    elif not variant.get("sdk_compatible", False):
        status = "candidate_blocked_idf"
    elif variant["name"] in adapter_names:
        status = "adapter_available"
    else:
        status = "candidate_needs_base_port"
    return {
        "name": variant["name"],
        "board": variant["board"],
        "target": variant["target"],
        "upstream_sdk_compatible": bool(variant.get("sdk_compatible", False)),
        "base_build_verified": False,
        "hardware_candidate": has_display and has_input and has_network,
        "excluded": False,
        "display": has_display,
        "input": has_input,
        "network": has_network,
        "status": status,
        "review_required": True,
    }


def verified_exclusions(reviews, commit, upstream, adapters, read_evidence):
    if reviews.get('schema_version') != 1 or reviews.get('upstream_commit') != commit:
        raise ValueError('Hardware reviews belong to another upstream commit or schema')
    excluded = {}
    for review in reviews['reviews']:
        name, directory = review['name'], review['board']
        if name in excluded or name in adapters or upstream.get(name, {}).get('board') != directory:
            raise ValueError(f'{name}: hardware review conflicts with the board inventory or a Base adapter')
        if (review['decision'] != 'excluded_no_display' or not review['evidence'] or
                not review['reason'].strip()):
            raise ValueError(f'{name}: unsupported or unsubstantiated hardware review')
        paths = set()
        for evidence in review['evidence']:
            path = Path(evidence['path'])
            if path.is_absolute() or '..' in path.parts or path in paths or not path.is_relative_to(directory):
                raise ValueError(f'{name}: invalid hardware review evidence path {path}')
            paths.add(path)
            data = read_evidence(path.as_posix(), directory)
            if data is None or hashlib.sha256(data).hexdigest() != evidence['sha256']:
                raise ValueError(f'{name}: hardware review evidence changed or missing: {path}')
        excluded[name] = review
    return excluded


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--upstream-root", type=Path, required=True,
                        help="XiaoZhi firmware checkout containing main/boards")
    parser.add_argument("--output", type=Path,
                        default=ROOT / "catalog" / "base-board-candidates.json")
    args = parser.parse_args()
    catalog = json.loads((ROOT / "catalog" / "xiaozhi-boards.json").read_text())
    adapters = json.loads((ROOT / "main" / "boards" / "adapters.json").read_text())
    rows = [classify(v, args.upstream_root / "main" / "boards" / v["board"], set(adapters))
            for v in catalog["variants"]]
    # 人工排除必须绑定锁定提交和逐文件证据，不能靠扫描不到关键字就删板。
    review_path = ROOT / "catalog" / "base-board-reviews.json"
    if review_path.is_file():
        reviews = json.loads(review_path.read_text())
        indexed = {row["name"]: row for row in rows}
        boards = (args.upstream_root / 'main/boards').resolve()

        def read_evidence(name, directory):
            path = (boards / name).resolve()
            board = (boards / directory).resolve()
            if board.is_relative_to(boards) and path.is_relative_to(board) and path.is_file():
                return path.read_bytes()
            return None

        for name, review in verified_exclusions(reviews, catalog['upstream_commit'], indexed,
                                                adapters, read_evidence).items():
            row = indexed[name]
            row.update(status=review["decision"], excluded=True, review_required=False,
                       hardware_candidate=False, review_reason=review["reason"],
                       review_evidence=review["evidence"])
    # 源码候选、配置验证、固件构建和实机验证分别记录，不能在审计表中
    # 把已经校验恢复包的构建统一写成 false，也不能用编译成功代替实机验收。
    implemented = json.loads((ROOT / "catalog" / "base-boards.json").read_text())
    evidence = {v['name']: v for v in implemented['variants']}
    for row in rows:
        port = evidence.get(row['name'], {})
        if row['name'] in adapters and row['status'].startswith('review_'):
            profile_path = ROOT / 'main/boards' / adapters[row['name']]['directory'] / 'port.json'
            profile = json.loads(profile_path.read_text())
            physical = profile.get('hardware_evidence', {})
            if physical.get('schematic_sha256') and profile.get('controls', {}).get('navigation'):
                # 上游省略的按键实现不能否决有原理图证据的真实 Base 端口。
                row.update(input=True, hardware_candidate=True, status='adapter_available',
                           review_required=False, hardware_evidence=physical)
        row['base_configure_verified'] = bool(port.get('configure_verified', False))
        row['base_build_verified'] = bool(port.get('firmware_build_verified', False))
        row['hardware_verified'] = bool(port.get('hardware_verified', False))
    counts: dict[str, int] = {}
    for row in rows:
        counts[row["status"]] = counts.get(row["status"], 0) + 1
    result = {
        "schema_version": 1,
        "source": catalog["source"],
        "upstream_commit": catalog["upstream_commit"],
        "criteria": {
            "idf": "locked release/v6.1 SDK; hardware candidates remain visible independently",
            "display": "upstream display driver is present",
            "input": "button, touch, encoder or key input is present",
            "network": "upstream Wi-Fi, 4G or Ethernet board class is present",
            "release_gate": "Core adapter plus complete Base UI flow plus hardware verification plus ESP-IDF 6.1.x build",
        },
        "limitations": [
            "Source signals identify candidates, not completed adapters or physical hardware verification.",
            "A missing source signal requires manual board/schematic review before exclusion.",
            "Upstream SDK requirements do not prove the Base subset needs the same SDK.",
        ],
        "counts": counts,
        "variants": rows,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n")
    print(json.dumps(counts, ensure_ascii=False, sort_keys=True))


if __name__ == "__main__":
    main()
