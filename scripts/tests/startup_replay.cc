// Advance the actual UI loop and worker separately. Only the SDK events and
// the server response are scripted. Inspect the first page, not the eventual one.
{
  using Screen = ManagerUI::Screen;
  using Job = ManagerUI::Job;
  using Access = terminal::Access;
  bool replay_station(const std::vector<int>&, void(*)());
  static std::function<void()> on_attempt;
  auto &board = Board::GetInstance();
  for (int outcome : {0, 201, 202}) for (int expired : {0, 2, 4, 6})
  for (int reply : {1, 2, 0, -1}) for (int input : {-1, 0, 1, 2, 3, 4, 5, 6})
  for (bool race : {false, true}) for (bool paused : {false, true}) {
    board = {};
    board.touch = board.pointer_valid = input == 6;
    board.display_height = board.display_width = 240;
    registry = {};
    registry.count = 1;
    strcpy(registry.apps[0].id, "local");
    strcpy(registry.apps[0].label, "app");
    last_app_id = "local";
    AppManager manager;
    if (paused) {
      manager.pending = true;
      strcpy(manager.saved_app.id, "paused");
    }
    ManagerUI ui(&manager);
    const bool online = outcome == 0 && expired < 6;
    const bool offer = online && reply == 2 && !paused;
    const bool unbound = online && reply == 0;
    const auto first = offer ? Screen::LauncherUpdate : unbound ? Screen::Registration : Screen::Installed;
    const auto access = !online ? Access::Offline : unbound ? Access::Unregistered :
                        reply < 0 ? Access::Unavailable : Access::Registered;
    std::vector<int> events(expired, 2); // WIFI_REASON_AUTH_EXPIRE before GOT_IP
    events.push_back(outcome);
    int attempts = 0, pages = 0, frames = 0;
    bool completed = false;
    const int pairs = pair_calls;
    pair_result = reply == 2 ? 1 : reply;
    pair_update = {pair_result == 1, "", ""};
    if (reply == 2) pair_update = {true, "1.10.0", "digest"};
    base_ui::on_page = [&] {
      if (pages++ == 0) {
        assert(completed && !ui.starting_);
        assert(ui.screen_ == first && ui.access_ == access);
        assert(ui.auto_checked_ == (online && reply > 0));
      }
    };
    on_attempt = [&] {
      ++attempts;
      if (!race) {
        now_us += 1000000;
        ui.background_tick();
        ui.poll_buttons();
        assert(ui.starting_ && pages == 0 && !manager.opened);
      }
    };
    board.start = [&] {
      board.connected = replay_station(events, [] { on_attempt(); });
      return board.connected;
    };
    before_pair = [&] {
      if (race) return;
      now_us += 180000000;
      ui.background_tick();
      ui.auto_open_tick(now_us);
      assert(ui.starting_ && !pages && !manager.opened);
      assert(base_ui::selected_status == "Checking registration");
    };
    auto worker = [&] {
      try { ui.work(); } catch (const Stop&) {}
      completed = true;
    };
    ui_frame = [&] {
      if (++frames > 1) return false;
      assert(ui.starting_ && !pages && ui.queued_ == Job::Network);
      if (input >= 0 && input < 6) board.edges[input] = true;
      if (board.touch) board.pointer_sample = {24, 24, true};
      if (race) before_lock = worker; // worker finishes just as UI collects its reply
      else worker();
      return true;
    };
    create_ui_worker = true;
    try { ui.run(); } catch (const Stop&) {}
    create_ui_worker = false;
    assert(frames == 2 && pages && !ui.starting_ && !manager.opened);
    assert(attempts == std::min(expired + 1, 6) && pair_calls == pairs + int(online));
    assert(ui.screen_ == first && !board.network_configurations);
    if (offer) assert(ui.ota_prompt_ && ui.selected_ == 1);
    if (unbound) assert(!strcmp(ui.pair_code_, "123456"));
    if (first == Screen::Installed && !paused) assert(ui.auto_open_seconds_ == 15);
    if (!online) {
      ui.switch_page(1);
      assert(base_ui::selected_row == "Market offline");
      ui.switch_page(-1);
      assert(ui.action(ui.selected_) == ManagerUI::Action::App);
    } else if (reply == 1) {
      ui.switch_page(-1);
      assert(ui.screen_ == Screen::Info);
      char name[40], value[40];
      ui.system_text(1, name, sizeof(name), value, sizeof(value));
      assert(!strcmp(value, "Connected"));
      ui.system_text(3, name, sizeof(name), value, sizeof(value));
      assert(!strcmp(value, "Registered"));
      ui.switch_page(1);
      ui.switch_page(1);
      assert(ui.column_ == terminal::Column::Mine && ui.market_ready());
      assert(base_ui::list_title == "Mine" && base_ui::selected_row == "Loading apps");
    }
    before_lock = before_pair = on_attempt = base_ui::on_page = nullptr;
    ui_frame = nullptr;
  }
  // A phone finishes setup with the instructions still visible. Even a paused
  // install must not let the UI return to the list before the registration reply.
  for (bool paused : {false, true}) {
    board = {};
    AppManager manager;
    manager.pending = paused;
    strcpy(manager.saved_app.id, "paused");
    ManagerUI ui(&manager);
    create_ui_worker = true;
    try { ui.run(); } catch (const Stop&) {}
    create_ui_worker = false;
    portal_active = complete_during_setup = true;
    try { ui.work(); } catch (const Stop&) {}
    ui.background_tick();
    complete_during_setup = false;
    assert(board.connected && ui.starting_ && ui.queued_ == Job::Register);
    pair_result = 0;
    try { ui.work(); } catch (const Stop&) {}
    ui.background_tick();
    assert(!ui.starting_ && ui.screen_ == Screen::Registration && ui.pair_code_[0]);
  }
  // A disconnect just before collecting a reply still has to close the store
  // and arm reconnect, even if no frame ever saw the short-lived connection.
  for (bool first_link : {false, true}) {
    board = {};
    board.connected = board.http = true;
    AppManager manager;
    ManagerUI ui(&manager);
    ui.worker_mutex_ = (void*)1;
    ui.starting_ = first_link;
    ui.network_was_up_ = !first_link;
    if (!first_link) {
      ui.screen_ = Screen::Store;
      ui.column_ = terminal::Column::Mine;
      ui.access_ = Access::Registered;
    }
    ui.finished_ = first_link ? Job::Register : Job::Watch;
    ui.reply_auth_ = 1;
    ui.reply_update_ = {true, "1.10.0", "digest"};
    before_lock = [&] { board.connected = false; };
    ui.background_tick();
    assert(!ui.starting_ && ui.screen_ == Screen::Installed && !ui.ota_prompt_);
    assert(ui.access_ == Access::Offline && ui.retry_network_at_ > now_us);
    now_us = ui.retry_network_at_;
    ui.background_tick();
    assert(ui.queued_ == Job::Network);
  }
  last_app_id.clear();
  registry = {};
  board = {};
  pair_update = {};
  pair_result = 0;
}
