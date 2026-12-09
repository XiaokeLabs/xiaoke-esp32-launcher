# Installation receipts

Base reports `installed` to the fixed HTTPS `/api/v1/device/install-events` endpoint only after image/resource verification, registry persistence, boot-target selection and pending-request cleanup succeed. Network/reporting failures do not change a successful installation. Downloading or pinning is not installation.

The bearer token remains in the Authorization header, with certificate verification and redirects disabled. A receipt contains a random64-hex-digit event ID, public manifest app ID/version/merged SHA and exact board identity. Retries reuse the event ID; Hub checks the current binding and deduplicates device/event pairs.

The NVS queue holds eight receipts and persists before sending. A successful install or subsequent market fetch attempts one receipt, with a1500ms socket timeout and1024-byte response cap. Full queues discard the oldest entry. A token SHA256 scopes the queue; changing tokens cannot attribute old events to a different account. Anonymous installations are not assigned retroactively. The queue does not duplicate tokens or save account passwords. Core emits successful installations only; network retries are not installation failures.

`main/network/InstallReceiptQueue.hpp` provides bounded storage; `install_receipts.cpp` uses the existing HTTP transport capability without a Hub board whitelist. `scripts/tests/test_install_receipts.py` runs production sender code with ASan/UBSan substitutes for persistence-before-send, retry identity, binding change, commit failure, offline limits and corruption.

The2026-11-05 receipt path was compiled/packaged for Freenove S3, Magiclick C3, Korvo S31 and Tab5 P4; see `install-receipts-builds-2026-11-05.json`. Existing32 audio ports,157 pending ports and34-package historical evidence remain separate. Four representative rebuilds are not a complete rebuild of every board. These notes record the build. Audio and cloud behavior depend on the specific board. [简体中文](install-receipts.zh-CN.md).
