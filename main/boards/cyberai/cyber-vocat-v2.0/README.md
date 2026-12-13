# CyberVoCat 2.0 Base

360×360 ST77916 QSPI + CST816S; Wi-Fi baseline matches pinned upstream.
GPIO7 high holds power, GPIO15 low disables the unused modem; audio PA and speaking LED stay off.
LCD and touch share GPIO21 reset: reset it only in panel initialization, never again in the touch driver.
In the Launcher, click BOOT (GPIO0) to select the next item, double-click to open it, and hold to start or stop voice. Hardware 2.1 has different pins/polarity and is not aliased.
16MB Flash, octal PSRAM. No physical verification claimed.
