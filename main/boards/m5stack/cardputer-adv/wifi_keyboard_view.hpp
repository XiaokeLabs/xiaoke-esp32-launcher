#pragma once

#include "list_renderer.hpp"
#include "wifi_keyboard.hpp"
#include <vector>

namespace cardputer_setup {
struct Network {
  std::string name;
  bool secured;
  bool operator==(const Network &other) const {
    return name == other.name && secured == other.secured;
  }
};

inline void Draw(Board &board, const Setup &setup, const std::vector<Network> &networks,
                 bool scan_complete, bool save_failed, const char *hotspot,
                 const char *phone_note, base_ui::StatusTone phone_tone = base_ui::StatusTone::Notice,
                 bool offer_scan = false) {
  using Tone = base_ui::StatusTone;
  const auto heading = i18n_text("WIFI SETUP");
  const auto layout = base_ui::layout(board);
  const auto header = base_ui::page_header(board);
  const auto colors = base_ui::display_palette(board);
  constexpr int footer = 20, gap = 3;
  const int top = layout.y + layout.items.header + gap;
  const int footer_y = layout.y + layout.height - footer;
  const auto start = [&](const char *title) {
    base_ui::begin_text_frame();
    board.DisplayClear(colors.background);
    base_ui::line_background = colors.background;
    base_ui::draw_page_heading(board, header, title, colors);
  };
  const auto finish = [&](const char *hint) {
    if (setup.page == Page::Saved && save_failed)
      base_ui::draw_inline_status(board, {layout.x + 5, footer_y, layout.width - 10, footer},
                                  hint, layout.type().body, base_ui::status_ink(colors, Tone::Failure));
    else
      base_ui::footer_in(board, layout.x + 5, footer_y, layout.width - 10, footer,
                         hint, colors.muted, colors.background);
    base_ui::finish_text_frame();
    board.DisplayFlush();
  };
  const auto card = [&](int y, int height, const char *text, bool focused) {
    const auto fill = focused ? colors.selected : colors.surface;
    const base_ui::Box row{layout.x + 4, y, layout.width - 8, height};
    base_ui::surface(board, row, fill, colors.background, 5);
    base_ui::line_background = fill;
    base_ui::text_in(board, row.x + 5, row.y, row.width - 10, row.height, text,
                     focused ? colors.accent : colors.text);
  };
  switch (setup.page) {
  case Page::Scan:
  case Page::Saved: {
    const bool saved = setup.page == Page::Saved;
    const auto title = saved ? i18n_text("Saved network") : heading;
    const auto status = save_failed ? i18n_text("Cannot save network. Retry")
                        : saved ? ";/.: Enter · Del · `" : ";/.: Enter · W · S · `";
    start(title);
    if (networks.empty()) {
      const bool scanning = !saved && !scan_complete;
      base_ui::content_status(board, {layout.x + 4, top, layout.width - 8, footer_y - top},
          i18n_text(scanning ? "Scanning Wi-Fi..." : "No Wi-Fi networks"),
          scanning, colors, layout.type(), base_ui::status_header_bottom(header));
      finish(status);
      return;
    }
    constexpr int row_height = 22;
    const int rows = std::min<int>(networks.size(), (footer_y - top) / row_height);
    const int first = std::max(0, static_cast<int>(setup.selected) - rows + 1);
    for (int i = 0; i < rows; ++i) {
      const int index = first + i;
      card(top + i * row_height, row_height - gap, networks[index].name.c_str(),
           index == static_cast<int>(setup.selected));
    }
    finish(status);
    return;
  }
  case Page::Manual:
  case Page::Password: {
    const bool manual = setup.page == Page::Manual;
    const std::string ssid = "SSID " + setup.ssid;
    std::string password = i18n_text("Wi-Fi password");
    password += ' ';
    password.append(std::min<size_t>(setup.password.size(), 16), '*');
    const int row_height = std::min(32, (footer_y - top - gap) / 2);
    start(heading);
    card(top, row_height, ssid.c_str(), manual && !setup.password_field);
    card(top + row_height + gap, row_height, password.c_str(), !manual || setup.password_field);
    finish(manual ? "Tab · Enter · Del · Ctrl+`" : "Enter · Del · Ctrl+`");
    return;
  }
  case Page::Connecting:
    base_ui::message(board, heading, i18n_text("Connecting..."), setup.ssid.c_str(),
                     nullptr, nullptr, false, true, false);
    return;
  case Page::Success:
    base_ui::message(board, heading, i18n_text("Connected"), setup.ssid.c_str(),
                     nullptr, "Enter", false, false, false, Tone::Success);
    return;
  case Page::Failed:
    base_ui::message(board, heading, i18n_text(save_failed ?
                     "Cannot save network. Retry" : "Connection failed. Try again"),
                     setup.ssid.c_str(), nullptr, "Enter · `", false, false, false,
                     save_failed ? Tone::Warning : Tone::Failure);
    return;
  case Page::Phone:
    if (offer_scan) {
      start(heading);
      if (base_ui::setup_qr_guide(board, layout, footer_y,
                                  base_ui::status_header_bottom(header), layout.type(), colors,
                                  hotspot, nullptr, nullptr, phone_tone == Tone::Notice ? nullptr : phone_note,
                                  phone_tone, true)) {
        finish(i18n_text("W scans / S shows saved Wi-Fi"));
        return;
      }
    }
    base_ui::message(board, heading, phone_note, hotspot, base_ui::wifi_setup_address,
                     i18n_text("W scans / S shows saved Wi-Fi"), false, false, false, phone_tone);
    return;
  }
}
} // namespace cardputer_setup
