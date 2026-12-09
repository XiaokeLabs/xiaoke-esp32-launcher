#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

namespace cardputer_setup {
constexpr char Escape = 27;
constexpr char Delete = 127;

inline int LogicalKey(unsigned code) {
  if (!code) return -1;
  const auto row = (code - 1) / 10, col = (code - 1) % 10;
  return row < 7 && col < 8 ? static_cast<int>((col % 4) * 14 + row * 2 + (col > 3)) : -1;
}

inline char Character(int key, uint64_t held, bool &caps) {
  constexpr char normal[] = "`1234567890-=\x7f"
                            "\tqwertyuiop[]\\"
                            "\0\0asdfghjkl;'\n"
                            "\0\0\0zxcvbnm,./ ";
  constexpr char shifted[] = "~!@#$%^&*()_+\x7f"
                             "\tQWERTYUIOP{}|"
                             "\0\0ASDFGHJKL:\"\n"
                             "\0\0\0ZXCVBNM<>? ";
  if (key < 0 || key >= 56) return 0;
  if (key == 29) caps = !caps;
  if (key == 0 && (held & ((1ULL << 42) | (1ULL << 43)))) return Escape;
  const bool shift = held & (1ULL << 28);
  const char lower = normal[key];
  return (shift != (caps && lower >= 'a' && lower <= 'z')) ? shifted[key] : lower;
}

enum class Page { Phone, Scan, Saved, Manual, Password, Connecting, Success, Failed };
enum class Command { None, Connect, ConnectSaved, Forget, Finish, Back };

struct Setup {
  Page page = Page::Phone;
  size_t selected = 0, scanned_index = 0;
  bool password_field = false;
  std::string ssid, password;
  bool secured = true;

  bool Editing() const { return page == Page::Manual || page == Page::Password; }

  void ConnectResult(bool success) {
    page = success ? Page::Success : Page::Failed;
    if (success) password.clear();
  }

  Command Handle(char key, size_t count, const std::string &network, bool needs_password) {
    if (key == Escape || (key == '`' && !Editing())) {
      if (page == Page::Phone || page == Page::Scan) return Command::Back;
      if (page != Page::Success && page != Page::Connecting) {
        page = Page::Scan;
        selected = scanned_index;
        password.clear();
      }
      return Command::None;
    }
    if (page == Page::Phone) {
      if (key == 'w' || key == 'W') page = Page::Scan;
      if (key == 's' || key == 'S') page = Page::Saved;
      return Command::None;
    }
    if (page == Page::Success) return key == '\n' ? Command::Finish : Command::None;
    if (page == Page::Failed) {
      if (key == '\n') page = Page::Password;
      return Command::None;
    }
    if (Editing()) {
      if (page == Page::Manual && key == '\t') password_field = !password_field;
      else if (key == '\n' && !ssid.empty() && (!secured || !password.empty())) {
        page = Page::Connecting;
        return Command::Connect;
      } else if (key == Delete || (key >= ' ' && key <= '~')) {
        const bool editing_password = page == Page::Password || password_field;
        auto &value = editing_password ? password : ssid;
        if (key == Delete) {
          if (!value.empty()) value.pop_back();
        } else if (value.size() < (editing_password ? 64 : 32)) {
          value += key;
        }
      }
      return Command::None;
    }
    if (page == Page::Connecting) return Command::None;
    if ((key == ';' || key == ':') && selected > 0) --selected;
    if ((key == '.' || key == '>') && selected + 1 < count) ++selected;
    if (key == Delete && page == Page::Saved && selected < count) return Command::Forget;
    if (key == '\n' && selected < count && !network.empty()) {
      ssid = network;
      password.clear();
      secured = needs_password;
      if (page == Page::Saved) {
        page = Page::Connecting;
        return Command::ConnectSaved;
      }
      scanned_index = selected;
      page = Page::Password;
      if (!secured) {
        page = Page::Connecting;
        return Command::Connect;
      }
    } else if (page == Page::Scan) {
      if (key == 'w' || key == 'W') {
        scanned_index = selected;
        ssid.clear();
        password.clear();
        password_field = false;
        secured = false;
        page = Page::Manual;
      } else if (key == 's' || key == 'S') {
        scanned_index = selected;
        selected = 0;
        page = Page::Saved;
      }
    }
    return Command::None;
  }
};

void CaptureKeys(bool enable);
char TakeKey();
} // namespace cardputer_setup
