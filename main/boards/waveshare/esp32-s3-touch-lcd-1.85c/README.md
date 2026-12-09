# esp32-s3-touch-lcd-1.85c

Base-only adapter pinned to Xiaozhi `a78ca19d5bc9a12ee0853b9f509530276d36aa03`.

- 360×360 round ST77916, native orientation; shared round-screen safe layout.
- GPIO0: click next, double-click confirm, hold back; all store/settings/recovery pages use the common navigation.
- Upstream does not initialize a touch controller: touch is not advertised.
- Flash 16MB, octal PSRAM; recovery layout follows physical Flash capacity.
- Configuration/build checks are separate from physical verification; no physical verification claimed.
