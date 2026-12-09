#pragma once
struct PreviewAppDescription { const char *version; };
inline const PreviewAppDescription *esp_app_get_description() {
  #ifdef XIAOKE_PREVIEW_DEVICE_FIXTURES
  static const PreviewAppDescription description{"1.3.3+ui.20261115.7"};
#else
  static const PreviewAppDescription description{"2.5.3"};
#endif
  return &description;
}
