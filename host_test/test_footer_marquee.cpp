// Execute the production rasterizer, clipper and marquee with captured pixels.
#include "list_renderer.hpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>
#include <vector>
static int64_t now = 0;
int64_t esp_timer_get_time() { return now; }
class Capture final : public Board {
public:
  std::vector<uint16_t> pixels = std::vector<uint16_t>(160 * 80);
  bool partial = true, animated = true, mono = false;
  int flushes = 0, row_start = -1, row_count = 0, total_rows = 0;
  void Initialize() override {}
  const char *name() const override { return "marquee-host"; }
  const char *type() const override { return "host"; }
  int DisplayWidth() const override { return 160; }
  int DisplayHeight() const override { return 80; }
  bool SupportsPartialFlush() const override { return partial; }
  bool MonochromeDisplay() const override { return mono; }
  bool AllowsTextAnimation() const override { return animated; }
  void FlushDisplay(const uint16_t *data) override {
    ++flushes;
    std::copy_n(data, pixels.size(), pixels.begin());
  }
  void FlushDisplayRows(const uint16_t *data, int y, int rows) override {
    assert(y >= 0 && rows > 0 && y + rows <= 80);
    ++flushes;
    row_start = y;
    row_count = rows;
    total_rows += rows;
    std::copy_n(data, rows * 160, pixels.begin() + y * 160);
  }
};
Board *create_board() {
  static Capture b;
  return &b;
}
bool Board::StartNetwork() { return false; }
bool Board::ConfigureNetwork() { return false; }
bool Board::NetworkConnected() const { return false; }
bool Board::SynchronizeClock() { return false; }
static Capture &board() { return static_cast<Capture &>(Board::GetInstance()); }
static void dump(const std::filesystem::path &path) {
  FILE *f = fopen(path.c_str(), "wb");
  assert(f);
  fprintf(f, "P6\n160 80\n255\n");
  for (auto rgb : board().pixels) {
    unsigned char c[] = {
        static_cast<unsigned char>((rgb >> 11) * 255 / 31),
        static_cast<unsigned char>(((rgb >> 5) & 63) * 255 / 63),
        static_cast<unsigned char>((rgb & 31) * 255 / 31)};
    fwrite(c, 1, 3, f);
  }
  fclose(f);
}
int main(int argc, char **argv) {
  auto &b = board();
  b.DisplayInit();
  for (const char *text :
       {"上下键选择；确认键打开；双击返回，长按对话",
        "Up/down: choose; confirm: open; double: back; hold: conversation",
        "上下で選択、決定で開く、ダブルクリックで戻る",
        "English 中文 日本語 mixed instructions"}) {
    base_ui::FooterMarquee line;
    b.DisplayClear(0x1234);
    b.DisplayFlush();
    line.configure(b, 2, 64, 156, 16, text, 0xffff, 0, 0);
    assert(line.active);
    line.draw(b, 0);
    b.DisplayFlush();
    const auto first = b.pixels;
    const int previous_rows = b.total_rows;
    assert(!line.animate(b, 1000000));
    assert(line.animate(b, 1100000));
    for (int y = 0; y < 80; ++y)
      for (int x = 0; x < 160; ++x) {
        if (y < 64 || x < 2 || x >= 158)
          assert(b.pixels[y * 160 + x] == 0x1234);
        if (y >= 64 && x >= 2 && x < 157)
          assert(first[y * 160 + x + 1] == b.pixels[y * 160 + x]);
      }
    assert(b.row_start >= 64 && b.row_start + b.row_count == 80 &&
           b.total_rows - previous_rows == 16);
    const int period = line.span + line.kGap;
    line.draw(b, 1000000LL + (period - 1) * 100000);
    b.DisplayFlush();
    const auto before_wrap = b.pixels;
    line.draw(b, 1000000LL + period * 100000);
    b.DisplayFlush();
    assert(first == b.pixels);
    for (int y = 64; y < 80; ++y)
      for (int x = 2; x < 157; ++x)
        assert(before_wrap[y * 160 + x + 1] == b.pixels[y * 160 + x]);
    line.configure(b, 2, 64, 156, 16, text, 0xffff, 0, 4000000);
    assert(line.epoch == 0 && line.position(4100000) == 31);
    line.configure(b, 2, 64, 156, 16,
                   "New long instructions: choose, open and return", 0xffff, 0,
                   5000000);
    assert(line.epoch == 5000000 && line.position(5000000) == 0);
    line.configure(b, 2, 64, 156, 16, "Short", 0xffff, 0, 0);
    assert(!line.active && !line.animate(b, 9000000));
    b.animated = false;
    line.configure(b, 2, 64, 156, 16, text, 0xffff, 0, 0);
    assert(!line.active);
    b.animated = true;
  }
  // Partial glyphs never leak; clipping is restored for subsequent drawing.
  b.DisplayClear(0);
  b.DisplayTextClipped(0, 64, "中文", 0xffff, 5, 7);
  b.DisplayRect(0, 0, 160, 1, 0x1234);
  b.DisplayFlush();
  for (int y = 1; y < 80; ++y)
    for (int x = 0; x < 160; ++x)
      if (x < 5 || x >= 7)
        assert(b.pixels[y * 160 + x] == 0);
  for (int x = 0; x < 160; ++x)
    assert(b.pixels[x] == 0x1234);
  // Identical full-flush fallback for OLED/non-partial drivers.
  b.partial = false;
  base_ui::FooterMarquee line;
  line.configure(b, 2, 64, 156, 16, "Long text without partial display support",
                 0xffff, 0, 0);
  assert(line.animate(b, 2000000));
  // Application previews stay still even when selected. Full descriptions
  // are available in the vertical reader rather than animated card fragments.
  b.partial=true;b.animated=true;now=0;
  base_ui::render(b,"小壳","",0,1,0,[](int,base_ui::Row*r){
    snprintf(r->title,sizeof(r->title),"A longer Xiaozhi application title");
    snprintf(r->subtitle,sizeof(r->subtitle),"语音聊天，支持你好小智唤醒和多轮对话。English 日本語");
    r->selected=true;
  });
  assert(base_ui::line_marquees.empty());
  base_ui::footer_marquee.used=false;
  const auto initial_card=b.pixels;
  now=9000000;assert(!base_ui::animate_footer(b) && b.pixels==initial_card);
  // Every other overflowing line uses the same leftward motion, including
  // headings, application titles, unselected rows and message bodies.
  now=0;
  base_ui::message(b, "A heading that is much wider than the whole display",
      "A long network message with mixed 中文 characters",
      "A second long message for registration instructions",
      "A third long message that must not change pages", "Short");
  // On this compact screen the message combines its details into one line.
  assert(base_ui::line_marquees.size()==2);
  const auto message_initial=b.pixels;
  now=1100000;assert(base_ui::animate_footer(b));
  for(const auto &m:base_ui::line_marquees) {
    assert(m.active && m.position(now)==1);
    for(int y=m.y;y<m.y+m.height;++y)for(int x=m.x;x<m.x+m.width-1;++x)
      if(b.pixels[y*160+x]!=message_initial[y*160+x+1]) {
        fprintf(stderr,"motion mismatch x=%d y=%d line=%d,%d %dx%d old=%x new=%x\n",x,y,m.x,m.y,m.width,m.height,message_initial[y*160+x+1],b.pixels[y*160+x]);
        abort();
      }
  }
  now=2000000;
  base_ui::message(b, "A heading that is much wider than the whole display",
      "A long network message with mixed 中文 characters",
      "A second long message for registration instructions",
      "A third long message that must not change pages", "Short");
  for(const auto &m:base_ui::line_marquees)assert(m.epoch==0 && m.position(now)==10);
  b.animated=false;
  base_ui::message(b,"Short","Static electronic paper text","","","");
  assert(base_ui::line_marquees.empty() && !base_ui::animate_footer(b));
  b.animated=true;

  // The paragraph fills whole line slots and scrolls one pixel at a time,
  // without painting outside its viewport in either framebuffer mode.
  for(const char *paragraph:{"一段用于验证平滑向上阅读的中文长说明，包含很多文字，完整内容不会被截断，还可以继续按键阅读。这里是最后一句。", "A long application description that wraps over many lines. Every word stays in the reader, with a centered initial block and smooth upward movement. End marker."}){
    base_ui::VerticalReader reader;b.animated=true;b.DisplayClear(0x1234);b.DisplayFlush();
    reader.configure(b,4,16,152,48,paragraph,0,0,0);assert(reader.active);
    reader.draw(b,0);b.DisplayFlush();const auto first=b.pixels;
    assert(reader.y==16&&reader.visible==3&&reader.height==42);
    for(int row=0;row<reader.visible;++row){
      const int start=(reader.y+row*14)*160;
      assert(std::find(first.begin()+start,first.begin()+start+14*160,0xffff)!=first.begin()+start+14*160);
    }

    assert(reader.position(1500000)==0);assert(reader.position(1700000)==1);
    reader.draw(b,1700000);b.DisplayFlush();
    for(int y=0;y<80;++y)for(int x=0;x<160;++x){
      if(x<4||x>=156||y<reader.y||y>=reader.y+reader.height)assert(b.pixels[y*160+x]==0x1234);
      else if(y<reader.y+reader.height-1)assert(b.pixels[y*160+x]==first[(y+1)*160+x]);
    }
    reader.configure(b,4,16,152,48,paragraph,0,0,1800000);assert(reader.epoch==0);
    const int end=(reader.lines-reader.visible)*14;const int64_t bottom_at=1500000LL+end*200000LL;
    assert(reader.position(bottom_at)==end&&reader.position(bottom_at+2400000)==end);
    const int64_t cycle=(reader.lines*14+14)*200000LL+1500000+2500000;
    assert(reader.position(cycle)==0);
    reader.configure(b,4,16,152,48,paragraph,1,0,50000000);assert(reader.position(50000000)==14);
    b.animated=false;reader.configure(b,4,16,152,48,paragraph,1,0,60000000);assert(!reader.active&&!reader.animate(b,70000000));
    reader.configure(b,4,16,152,48,"Short",0,0,0);assert(!reader.active&&reader.height==14&&reader.y==16);
    b.animated=true;
  }
  namespace sand = base_ui::sand;
  static_assert(sand::count == 200);
  static_assert(std::size(sand::tints) == 7);
  std::set<uint16_t> colors[sand::count][2];
  for (int seed = 1; seed <= sand::seed_count; ++seed) {
    for (int dark : {0, 1})
      colors[sand::picture(seed, 0)][dark].insert(sand::boot_tint(seed, dark).body);
    bool seen[sand::count]{};
    for (int cycle = 0; cycle < sand::count; ++cycle) {
      const int id = sand::picture(seed, cycle);
      assert(id >= 0 && id < sand::count && !seen[id]);
      seen[id] = true;
    }
    assert(sand::picture(seed, sand::count) == sand::picture(seed, 0));
  }
  for (const auto &picture : colors)
    for (const auto &hues : picture) assert(hues.size() == std::size(sand::tints));
  // The same three shades follow the stream into the next drawing.
  for (int dark : {0, 1}) {
    const uint16_t bg = dark ? 0 : 0xffff;
    for (unsigned i = 0; i < std::size(sand::tints); ++i) {
      const auto [ink, body, dust] = sand::tints[i][dark];
      for (int frame : {sand::drawing, sand::frames - 1, sand::frames + sand::drawing}) {
        b.DisplayClear(bg);
        sand::draw(b, 0, 0, 80, 0, bg, i + 1, frame);
        b.DisplayFlush();
        std::set<uint16_t> pixels(b.pixels.begin(), b.pixels.end());
        assert(pixels.count(body) && pixels.count(dust));
        if (frame != sand::frames - 1) assert(pixels == std::set<uint16_t>({bg, ink, body, dust}));
      }
    }
  }
  // At the minimum size, even without scattered coloured grains, every
  // finished drawing must have a distinct, non-empty outline.
  b.mono = true;
  std::set<std::vector<uint16_t>> outlines;
  for (int id = 0; id < sand::count; ++id) {
    b.DisplayClear(0);
    sand::draw(b, 0, 0, 24, 0xffff, 0, id + 1, sand::drawing);
    b.DisplayFlush();
    std::vector<uint16_t> outline;
    for (int y = 0; y < 24; ++y)
      for (int x = 0; x < 24; ++x)
        if (b.pixels[y * 160 + x]) {
          assert(b.pixels[y * 160 + x] == 0xffff);
          outline.push_back(y * 24 + x);
        }
    assert(!outline.empty() && outlines.insert(outline).second);
  }
  b.mono = false;
  for (uint16_t motion = 1; motion <= sand::count; ++motion) {
    base_ui::ActivityIndicator sketch{40, 0, -1, 0xffff, 0, true, 0, 80, motion};
    b.DisplayClear(0x1234);
    int first = 0, stream_x = 0;
    for (int i = 0; i <= sand::frames; ++i) {
      const bool still = i > sand::drawing && i <= sand::drawing + sand::hold;
      assert(sketch.draw(b, i * sand::tick_us) != still);
      assert(!sketch.draw(b, (i+1) * sand::tick_us - 1));
      b.DisplayFlush();
      int grains = 0, sum_x = 0;
      for (int pos = 0; pos < 160 * 80; ++pos) {
        if (pos % 160 < 40 || pos % 160 >= 120) assert(b.pixels[pos] == 0x1234);
        else if (b.pixels[pos]) { ++grains; sum_x += pos % 160; }
      }
      assert(grains > 0);
      if (i == sand::frames - 1) stream_x = sum_x / grains;
      if (i == sand::frames) assert(std::abs(sum_x / grains - stream_x) <= 2);
      if (!i) first = grains;
      if (i == sand::drawing) assert(grains > 3 * first);
    }
  }
  // A new status redraw must continue at the same point on the same curve.
  now = 1234567;
  const auto show = [&] { base_ui::status_ring(b, {40,0,80,80}, 0, 80, base_ui::palette(false), -1, false, 42); };
  show();
  assert(base_ui::activity.phase == 0);
  now += 14 * sand::tick_us;
  assert(base_ui::activity.draw(b, now));
  b.DisplayFlush();
  const auto midway = b.pixels;
  base_ui::begin_text_frame();
  show();
  b.DisplayFlush();
  assert(base_ui::activity.phase == 14 && b.pixels == midway);
  if (argc > 1) {
    std::filesystem::create_directories(argv[1]);
    b.partial = true;
    now = 0;
    base_ui::render(b, "小壳", "", 0, 8, 0, [](int, base_ui::Row *r) {
      snprintf(r->title, sizeof(r->title), "Xiaozhi AI");
      r->selected = true;
    });
    // Use the exact Chinese instruction, not translated preview content.
    base_ui::footer_in(b, 2, 64, 156, 16,
                       "上下键选择；确认键打开；双击返回，长按对话", 0xffff, 0x0863);
    for (int i = 0; i <= base_ui::footer_marquee.span + 24 + 10; ++i) {
      now = 1000000LL + i * 100000;
      base_ui::animate_footer(b);
      b.DisplayFlush();
      char name[32];
      snprintf(name, sizeof(name), "%04d.ppm", i);
      dump(std::filesystem::path(argv[1]) / name);
    }
  }
  puts(
      "Production marquee pixel motion, wrap, clipping and flush tests passed");
}
