# CyberVoCat 2.0 Base

360×360 ST77916 QSPI + CST816S; Wi-Fi baseline matches pinned upstream.
GPIO7 high holds power, GPIO15 low disables the unused modem; audio PA and speaking LED stay off.
LCD and touch share GPIO21 reset: reset it only in panel initialization, never again in the touch driver.
GPIO0 is the physical BOOT navigation/exit key. Hardware 2.1 has different pins/polarity and is not aliased.
16MB Flash, octal PSRAM. No physical verification claimed.
