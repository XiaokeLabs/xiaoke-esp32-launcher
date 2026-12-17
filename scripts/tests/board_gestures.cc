#include "primary_input_boundary.hpp"

int main(int argc, char **argv) {
  assert(argc == 10);
  auto &board = Board::GetInstance();
  board.wifi_setup_capable = std::string(argv[9]) == "wifi" || std::string(argv[9]) == "esp-hosted-sdio";
  board.hint = argv[2];
  board.touch = std::stoi(argv[3]);
  board.display_width = std::stoi(argv[4]);
  board.display_height = std::stoi(argv[5]);
  board.physical_columns = std::stoi(argv[6]);
  const bool voice_wifi_setup = std::stoi(argv[7]);
  auto &voice = VoiceClient::Instance();
  AppManager manager;
  ManagerUI ui(&manager);
  assert(ui.local_only() == (std::string(argv[8]) == "one"));
  ui.worker_mutex_ = (void*)1;
  board.connected = true;
  ui.access_ = terminal::Access::Registered;
  ui.screen_ = ManagerUI::Screen::Installed;
  registry.count = 2;
  strcpy(registry.apps[0].id, "first");
  strcpy(registry.apps[1].id, "second");
  ui.refresh_installed();
  const auto primary = base_ui::swaps_primary_key(board) ? BoardButton::Back : BoardButton::Ok;
  const auto tick = [&](BoardButton key, bool pressed, int64_t elapsed) {
    now_us += elapsed;
    board.levels[int(key)] = pressed;
    ui.poll_buttons();
  };
  const auto tap = [&](BoardButton key) { tick(key, true, 40000); tick(key, false, 40000); };
  const auto hold = [&] {
    tick(primary, true, 40000);
    tick(primary, true, 600000);
    tick(primary, false, 40000);
  };

  if (base_ui::voice_button()) {
    tick(primary, true, 50000);
    if (base_ui::has_independent_back(board) || XIAOKE_SELECTION_BACK || XIAOKE_BACK_DIRECTION) {
      const auto secondary = primary == BoardButton::Ok ? BoardButton::Back : BoardButton::Ok;
      tick(secondary, true, 200000);
      tick(secondary, false, 200000);
      tick(primary, true, 199999);
      assert(ui.screen_ == ManagerUI::Screen::Installed && ui.selected_ == 0);
    } else {
      tick(primary, true, 599999);
    }
    assert(!voice.Conversing());
    tick(primary, true, 1);
    assert(voice.Conversing());
    tick(primary, true, 2500000);
    tick(primary, false, 40000);
    assert(voice.Conversing());
    hold();
    assert(!voice.Conversing());
    assert(ui.screen_ == ManagerUI::Screen::Installed && ui.selected_ == 0);

    tap(primary);
    tick(primary, false, 350000);
    if (ui.single_key()) {
      assert(ui.selected_ == 1);
      tap(primary); tap(primary);
    }
    if (!ui.local_only()) {
      assert(ui.screen_ == ManagerUI::Screen::App);
      if (base_ui::has_independent_back(board))
        tap(primary == BoardButton::Ok ? BoardButton::Back : BoardButton::Ok);
      else if (!ui.single_key()) {
        tap(primary); tap(primary);
      }
      if (!ui.single_key() || base_ui::has_independent_back(board))
        assert(ui.screen_ == ManagerUI::Screen::Installed);
    }
    ui.navigate(ManagerUI::Screen::Installed);
    for (const auto access : {terminal::Access::Checking, terminal::Access::Unregistered,
                              terminal::Access::Offline}) {
      ui.access_ = access;
      board.connected = access != terminal::Access::Offline;
      hold();
      assert(!voice.Conversing() && !ui.network_after_job_);
    }
    ui.access_ = terminal::Access::Registered;
    board.connected = true;
    voice_available = false;
    hold();
    assert(!voice.Conversing());
    voice_available = true;
    // A busy voice key must not act as the "view task" button.
    using Job = ManagerUI::Job;
    const int focus = ui.selected_;
    for (auto job : {Job::Install, Job::LANInstall, Job::Cancel}) {
      for (bool queued : {false, true}) {
        board.http = queued;
        ui.active_ = queued ? Job::Watch : job;
        ui.queued_ = queued ? job : Job::None;
        hold();
        assert(!voice.Conversing() && !ui.voice_start_pending_ && !ui.cancel_install_);
        assert(ui.screen_ == ManagerUI::Screen::Installed && ui.selected_ == focus);
        assert(ui.active_ == (queued ? Job::Watch : job));
        assert(ui.queued_ == (queued ? job : Job::None));
      }
    }
    ui.queued_ = ui.active_ = Job::None;
    ui.install_running_ = true;
    hold();
    assert(!voice.Conversing() && !ui.voice_start_pending_ && ui.selected_ == focus);
    ui.install_running_ = false;
    ui.active_ = Job::Watch;
    board.http = true;
    hold();
    assert(ui.voice_start_pending_ && !voice.Conversing());
    hold();
    assert(!ui.voice_start_pending_ && !voice.Conversing());
    hold();
    ui.navigate(ManagerUI::Screen::App);
    assert(!ui.voice_start_pending_ && !voice.Conversing());
    ui.navigate(ManagerUI::Screen::Installed);
    ui.active_ = Job::None;
    board.http = false;
  }
  if (board.touch) {
    // The footer microphone is a tap target. An unrelated long contact is inert.
    auto &pointer = ui.pointer_;
    auto touch = [&](int x, int y, int64_t duration) {
      ui.handle_pointer(pointer.Update({x,y,true},now_us));
      now_us += duration;
      ui.handle_pointer(pointer.Update({x,y,false},now_us));
    };
    touch(4,4,3000000);
    assert(ui.screen_ == ManagerUI::Screen::Installed && !voice.Conversing());
    // Host layout stub places the microphone at (54,64); use the full-sized
    // detail control for tiny panels whose list footer has different geometry.
    ui.screen_ = ManagerUI::Screen::App;
    base_ui::test_list_footer = false;
    // A drag starting in the list cannot acquire the microphone mid-gesture.
    assert(!ui.voice_pointer(true,{4,4,true}));
    assert(!ui.voice_pointer(true,{60,70,true}));
    now_us += 400000;
    assert(!ui.voice_pointer(true,{60,70,true}));
    assert(!ui.voice_pointer(true,{60,70,false}));
    assert(!voice.Conversing());
    assert(ui.voice_pointer(true,{60,70,true}));
    assert(ui.voice_pointer(false,{}));
    assert(ui.voice_pointer(true,{60,70,true}));
    now_us += 400000;
    assert(ui.voice_pointer(true,{60,70,true}));
    assert(ui.voice_pointer(true,{60,70,false}));
    assert(!voice.Conversing());
    // A contact carried through portal exit cannot arm a new voice hold.
    board.pointer_valid = true;
    board.pointer_sample = {60,70,true};
    ui.show_wifi_setup();
    ui.voice_pointer(true,board.pointer_sample);
    now_us += 400000;
    ui.voice_pointer(true,board.pointer_sample);
    ui.voice_pointer(true,{60,70,false});
    assert(!voice.Conversing());
    board.pointer_sample = {};
    ui.active_ = ManagerUI::Job::Install;
    assert(ui.voice_pointer(true,{60,70,true}));
    now_us += 400000;
    assert(ui.voice_pointer(true,{60,70,true}));
    assert(ui.voice_pointer(true,{60,70,false}));
    assert(!voice.Conversing() && ui.screen_ == ManagerUI::Screen::App);
    ui.active_ = ManagerUI::Job::None;
    for (bool expected : {true,false}) {
      assert(ui.voice_pointer(true,{60,70,true}));
      now_us += 400000;
      assert(ui.voice_pointer(true,{60,70,true}));
      assert(ui.voice_pointer(true,{60,70,false}));
      assert(voice.Conversing() == expected);
    }
  }
  assert(!ui.network_after_job_ && !board.network_configurations);
  assert(board.connected);
  // Delayed voice results must preserve the original task or confirmation.
  for (auto screen : {ManagerUI::Screen::Remove, ManagerUI::Screen::Replace,
                      ManagerUI::Screen::LauncherUpdate, ManagerUI::Screen::Transfer}) {
    ManagerUI task(&manager);
    task.worker_mutex_ = (void*)1;
    task.access_ = terminal::Access::Registered;
    task.navigate(screen);
    task.redraw();
    const int focus = task.selected_;
    voice.ToggleConversation();
    voice.state_ = VoiceSnapshot{};
    voice.state_.generation = task.view_generation_;
    voice.state_.changed = voice.state_.results_changed = 1;
    voice.state_.revision = voice.state_.count = 1;
    next_voice_action = "network";
    task.voice_tick();
    assert(task.screen_ == screen && task.selected_ == focus && !task.voice_view_);
    assert(!task.network_after_job_ && !next_voice_action && voice.Conversing());
    if (!task.local_only() && screen != ManagerUI::Screen::LauncherUpdate) {
      task.voice_view_ = true;
      task.leave_results();
      assert(!task.voice_view_ && task.screen_ == screen && task.selected_ == focus);
    }
    voice.Close();
    voice.state_ = VoiceSnapshot{};
  }
  ui.access_ = terminal::Access::Registered;
  voice.ToggleConversation();
  next_voice_action = "network";
  ui.voice_tick();
  assert(ui.network_after_job_ == voice_wifi_setup);
  ui.network_after_job_ = false;
  voice.Close();
  ui.navigate(ManagerUI::Screen::Installed);
  if (base_ui::voice_button()) {
    // Raw or queued input held across the Wi-Fi screen can only act after release.
    for (bool queued : {false, true}) {
      if (queued && primary != BoardButton::Ok) continue;
      board.use_primary_buffer = queued;
      tick(primary, true, 40000);
      if (queued) {
        board.primary_buffer.count = 1;
        board.primary_buffer.edges[0] = {true, now_us, 1};
        board.primary_buffer.down = true;
      }
      ui.show_wifi_setup();
      tick(primary, true, 800000);
      assert(!voice.Conversing());
      board.primary_buffer.down = false;
      tick(primary, false, 40000);
      tick(primary, false, 400000);
      assert(!voice.Conversing() && ui.screen_ == ManagerUI::Screen::Installed);
    }
    board.use_primary_buffer = false;
  }
  if (base_ui::has_independent_back(board) || XIAOKE_SELECTION_BACK || XIAOKE_BACK_DIRECTION) {
    const auto secondary = primary == BoardButton::Ok ? BoardButton::Back : BoardButton::Ok;
    ui.navigate(ManagerUI::Screen::App);
    const int focus = ui.selected_;
    board.levels[int(secondary)] = true;
    ui.show_wifi_setup();
    tick(secondary, true, 40000);
    tick(secondary, false, 40000);
    assert(ui.screen_ == ManagerUI::Screen::App && ui.selected_ == focus);
    ui.navigate(ManagerUI::Screen::Installed);
  }
  if (!ui.single_key() && !XIAOKE_SELECTION_BACK && board.physical_columns) {
    const auto column = ui.column_;
    board.use_direction_buffer = true;
    board.down_buffer.count = 2;
    board.down_buffer.edges[0] = {true,now_us};
    board.down_buffer.edges[1] = {false,now_us + 60000};
    now_us += 80000;
    ui.show_wifi_setup();
    ui.poll_buttons();
    assert(ui.selected_ == 0 && !board.down_buffer.count);
    board.use_direction_buffer = false;
    board.edges[int(BoardButton::Down)] = true;
    ui.show_wifi_setup();
    ui.poll_buttons();
    assert(ui.selected_ == 0);
    board.levels[int(BoardButton::Down)] = true;
    ui.show_wifi_setup();
    tick(BoardButton::Down, true, 40000);
    tick(BoardButton::Down, true, 600000);
    tick(BoardButton::Down, false, 40000);
    assert(ui.screen_ == ManagerUI::Screen::Installed && ui.column_ == column && ui.selected_ == 0);
    tap(BoardButton::Down);
    assert(ui.selected_ == 1);
    tap(BoardButton::Up);
    assert(ui.selected_ == 0);
  }

  // Every board ignores input until the network and registration work completes.
  for (bool online : {false, true}) {
    board.connected = online;
    ui.starting_ = true;
    const auto screen = ui.screen_;
    const int selection = ui.selected_;
    for (auto key : {BoardButton::Ok, BoardButton::Back, BoardButton::Left,
                     BoardButton::Right, BoardButton::Up, BoardButton::Down}) {
      for (int i = 0; i < 3; ++i) tap(key);
      tick(key, true, 40000);
      tick(key, true, 900000);
      tick(key, false, 40000);
    }
    ui.handle_pointer({base_ui::PointerAction::Tap, 0, 0, 50000});
    assert(ui.starting_ && ui.screen_ == screen && ui.selected_ == selection);
    assert(!ui.network_after_job_ && !board.network_configurations && !voice.Conversing());
    ui.finish_startup();
  }
  board.connected = false;
  ui.navigate(ui.local_only() ? ManagerUI::Screen::Installed : ManagerUI::Screen::Info);
  ui.selected_ = ui.item_count() - 1;
  assert(ui.action(ui.selected_) == (board.SupportsWifiSetup() ?
      ManagerUI::Action::WifiSetup : ManagerUI::Action::LauncherUpdate));
  if (board.SupportsWifiSetup()) {
    ui.choose();
    assert(ui.network_after_job_ && !board.network_configurations);
  }
}
