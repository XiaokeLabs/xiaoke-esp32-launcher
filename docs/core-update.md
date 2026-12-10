# Factory capacity and persistent Core updates

[简体中文](core-update.zh-CN.md)

For 8/16/32 MiB boards, a new recovery layout uses the smallest 1.5, 1.75 or 2.0 MiB tier that fits the measured Core plus 128 KiB. Each tier is 64 KiB aligned. Frozen per-board budgets are in `catalog/factory-budgets.json`; oversized builds fail. The ten 4 MiB boards retain reviewed compact layouts.

Online updates may consume existing headroom but must fit the actual factory boundary. They never move system partitions or other Apps. A larger factory requires a new full recovery image, which clears Apps and configuration. `--provision-factory-tiers` is a build-time review option, not automatic repartitioning.

## Automatic update

1. An authenticated catalogue request discovers a newer exact-board Core; update only while idle without another installation.
2. Check actual factory capacity and contiguous staging space before download. Never delete Apps automatically.
3. Download through HTTPS/Range and verify board/chip, lengths and package/native-image digests.
4. Validate the image identity, version and source geometry. Commit the prepared update record and boot staging.
5. Staging handles the update before display/audio/network initialization, validates the source, persists staging as the boot target and copies into inactive factory.
6. Verify the entire factory image, identity, version and SHA before selecting it.
7. The new factory verifies itself, erases the download cache and staging partition, then removes the staging entry and clears the update records. If cleanup is interrupted, it resumes from factory on the next boot.

Staging is temporary, never a permanent second Core slot. Running staging cannot be reclaimed. Download-container source offsets describe package geometry, not a request to move the device boundary.

## Upgrade identity migration

Deploy a Hub that recognizes `ota_identity` before uploading migration packages. Older devices omit the parameter and receive packages that use the legacy check. Build the transition package with `--ota-identity transition` using `build_board.py` or `build_ui_matrix.py`. This image retains the ESP-IDF project name required by existing installations and advertises modes `1,2`.

Once the transition package passes device testing, build the next package with `--ota-identity launcher-code`. The updater verifies the launcher code in the image descriptor. This build advertises mode `2`. Keep `ota_identity` from the generated manifest when publishing an update package. Hub filters by the supported modes before comparing versions.

## Persistence and failures

`xiaoke_core/update_v1` stores the identity mode, staging label/address/capacity, image length, version and SHA. A valid update record is required to promote a staging image into factory.

Only the current compact `xiaoke_apps/registry_v2` is read or written. Old formats are not imported; corrupt data does not fall back to another key. A failed commit preserves the previously committed record and other settings.

Invalid source or failed record commit prevents copying. Copy interruption retains staging and its boot selection for retry. Failed factory verification never selects it. Cleanup remains idempotent after partial reclamation; a slot owned by any registered App cannot be reclaimed.

Host tests execute production functions with bounded failure injection. Physical updates, readback and App preservation are recorded separately in the root validation directory. Dynamic partition allocation/reclamation is not power-loss atomic. Table corruption can require exact-board full Web Serial recovery. SDK image validation is not a proof of business correctness or an App boot-confirmation/rollback system. Signing, Flash encryption and real power interruption need separate hardware acceptance.
