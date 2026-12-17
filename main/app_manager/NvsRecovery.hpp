#pragma once

// Run after the default NVS partition is mounted, serialized with the NVS lock.
bool finish_interrupted_nvs_purge();
