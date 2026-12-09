# esp32-s3-touch-lcd-3.49-v2

172×640 native AXS15231B QSPI display with raw touch axes 640×172.
Touch transform: `(x,y) = (raw_y, 639-raw_x)` with bounds checked before subtraction.
Separate I2C buses for TCA9554 power/reset and touch. Full-frame refresh only.
GPIO0 physical gestures cover the complete Base UI if touch is unavailable.
16MB Flash, octal PSRAM. Build validation does not imply physical verification.
