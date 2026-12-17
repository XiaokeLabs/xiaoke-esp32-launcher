# Launcher updates and factory partition capacity

[简体中文](core-update.zh-CN.md)

For 8/16/32 MiB boards, a new recovery layout uses the smallest 1.5, 1.75 or 2.0 MiB tier that fits the measured Core plus 128 KiB. Each tier is 64 KiB aligned. Frozen per-board budgets are in `catalog/factory-budgets.json`; oversized builds fail. The ten 4 MiB boards retain reviewed compact layouts.

Online updates may consume existing headroom but must fit the actual factory boundary. They never move system partitions or other Apps. A larger factory requires a new full recovery image, which clears Apps and configuration. `--provision-factory-tiers` is a build-time review option, not automatic repartitioning.

## Startup checks and automatic updates while idle

The launcher checks registration and available updates together at startup. If an update is available, choose **Update Launcher** or **Back**. Choosing **Back** skips automatic installation of that version until the next restart.

To check manually, select **System information → Launcher update**. In one-page mode, look at the end of the installed firmware list. The launcher continues checking for updates while idle. Automatic installation waits for the countdown, user activity, voice sessions and other installations to finish.

## Installation and verification

1. When you confirm an update, the launcher checks the manifest again. If the version or digest has changed, review and confirm the new package.
2. Check actual factory capacity and contiguous staging space before download. Never delete Apps automatically.
3. Download through HTTPS/Range and verify board/chip, lengths and package/native-image digests.
4. Validate the image identity, version and source geometry. Commit the prepared update record and boot staging.
5. Staging handles the update before display/audio/network initialization, validates the source, persists staging as the boot target and copies into inactive factory.
6. Verify the entire factory image, identity, version and SHA before selecting it.
7. The new factory verifies itself, erases the download cache and staging partition, then removes the staging entry and clears the update records. If cleanup is interrupted, it resumes from factory on the next boot.

Staging is temporary, never a permanent second Core slot. Running staging cannot be reclaimed. Download-container source offsets describe package geometry, not a request to move the device boundary.

## Initial flash and subsequent updates

Unregister an existing device under My Devices. On the flashing page, select the matching board model, launcher, language and theme. The launcher flash package covers the configured flash capacity from address 0. This removes installed firmware, saves, network settings and device credentials. Set up Wi-Fi, register the device again and reinstall the firmware you need.

Online updates require `ota_identity=2` in the device request, package metadata and image descriptor. Hub selects the highest accessible version compatible with the launcher code, board, language, theme, reported chip and flash capacity. The device checks the embedded launcher code, version and digest. The ESP-IDF project name is a build detail.

## Persistence and failures

`xiaoke_core/update_v1` stores the identity mode, staging label/address/capacity, image length, version and SHA. A valid update record is required to promote a staging image into factory.

Only the current compact `xiaoke_apps/registry_v2` is read or written. Old formats are not imported; corrupt data does not fall back to another key. A failed commit preserves the previously committed record and other settings.

Invalid source or failed record commit prevents copying. Copy interruption retains staging and its boot selection for retry. Failed factory verification never selects it. Cleanup remains idempotent after partial reclamation; a slot owned by any registered App cannot be reclaimed.

Host tests execute production functions with bounded failure injection. Verify the update on a device, read back the image and check that installed firmware is preserved. Dynamic partition allocation/reclamation is not power-loss atomic. Table corruption can require exact-board full Web Serial recovery. SDK image validation is not a proof of business correctness or an App boot-confirmation/rollback system. Signing, Flash encryption and real power interruption need separate hardware acceptance.
