#include "primary_input_boundary.hpp"

int main(int argc, char **argv) {
  assert(argc == 10);
  auto &board = Board::GetInstance();
  board.hint = argv[2];
  board.touch = std::stoi(argv[3]);
  board.display_width = std::stoi(argv[4]);
  board.display_height = std::stoi(argv[5]);
  board.physical_columns = std::stoi(argv[6]);
  const bool voice_wifi_setup = std::stoi(argv[7]);
  const std::string startup = argv[8];
  auto &voice = VoiceClient::Instance();
  AppManager manager;
  ManagerUI ui(&manager);
  assert(ui.local_only() == (std::string(argv[9]) == "one"));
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
      wifi_connecting = !board.connected;
      hold();
      assert(!voice.Conversing() && !ui.network_after_job_ && !startup_wifi_requests);
    }
    ui.access_ = terminal::Access::Registered;
    board.connected = true;
    wifi_connecting = false;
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
  assert(!ui.network_after_job_ && !startup_wifi_requests && !board.network_configurations);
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
  // Replay the physical shortcuts while online. Each key keeps its normal
  // navigation role, including during the registration check.
  for (const auto access : {terminal::Access::Registered, terminal::Access::Checking}) {
    ui.access_ = access;
#ifdef XIAOKE_WIFI_STARTUP_TRIPLE
    for (int i = 0; i < 3; ++i) tap(primary);
    tick(primary, false, 350000);
#endif
#ifdef XIAOKE_WIFI_STARTUP_AUX_TRIPLE
    for (int i = 0; i < 3; ++i) tap(BoardButton::Left);
#endif
#ifdef XIAOKE_WIFI_STARTUP_BACK
    tap(primary == BoardButton::Ok ? BoardButton::Back : BoardButton::Ok);
#endif
    assert(board.connected && !startup_wifi_requests && !ui.network_after_job_);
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

  // Only a startup shortcut can interrupt the saved-network attempt. A held
  // confirm button was already exercised in all four registration/link states.
  board.connected = false;
  wifi_connecting = true;
  const auto before = startup_wifi_requests;
  if (startup == "single") {
    tap(primary); tick(primary, false, 350000);
  } else if (startup == "double") {
    tap(primary); tap(primary);
  } else if (startup == "triple") {
    tap(primary); tap(primary); tap(primary);
  }
  assert(startup_wifi_requests == before + int(!startup.empty()));
#ifdef XIAOKE_WIFI_STARTUP_AUX_TRIPLE
  const auto aux_before = startup_wifi_requests;
  for (int i = 0; i < 3; ++i) tap(BoardButton::Left);
  assert(startup_wifi_requests == aux_before + 1);
#endif
#ifdef XIAOKE_WIFI_STARTUP_BACK
  const auto back_before = startup_wifi_requests;
  tap(primary == BoardButton::Ok ? BoardButton::Back : BoardButton::Ok);
  assert(startup_wifi_requests == back_before + 1);
#endif
#ifdef XIAOKE_WIFI_STARTUP_TOUCH
  const auto touch_before = startup_wifi_requests;
  ui.handle_pointer({base_ui::PointerAction::Tap,0,0,500000});
  assert(startup_wifi_requests == touch_before);
  ui.handle_pointer({base_ui::PointerAction::Tap,0,0,499999});
  assert(startup_wifi_requests == touch_before + 1);
#endif
#ifdef XIAOKE_WIFI_STARTUP_PREVIOUS
  const auto previous_before = startup_wifi_requests;
  tap(BoardButton::Up);
  assert(startup_wifi_requests == previous_before + 1);
#endif
#ifdef XIAOKE_WIFI_STARTUP_NEXT
  const auto next_before = startup_wifi_requests;
  tap(BoardButton::Down);
  assert(startup_wifi_requests == next_before + 1);
#endif
  assert(!ui.network_after_job_ && !board.network_configurations);
}
