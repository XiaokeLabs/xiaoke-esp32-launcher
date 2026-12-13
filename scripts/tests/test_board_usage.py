import importlib.util,json,sys,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'scripts'))
from board_usage import usage,LANGS
class BoardUsageTest(unittest.TestCase):
 def test_240_short_edge_uses_medium_and_respects_input_capabilities(self):
  self.assertEqual(usage('bread-compact-esp32-lcd')['page_mode'],'six')
  self.assertEqual(usage('sp-esp32-s3-1.28-box')['page_mode'],'six')
  self.assertEqual(usage('chd-esp32s3-eye')['page_mode'],'one')
  self.assertEqual(usage('esp32-c6-touch-lcd-1.83')['page_mode'],'six')
  self.assertEqual(usage('esp32s3-korvo2-v3')['page_mode'],'six')
  self.assertEqual(usage('kevin-sp-v4-dev')['page_mode'],'one')
  self.assertEqual(usage('bread-compact-wifi-lcd-st7735-80x160-3key')['page_mode'],'one')

 def test_reviewed_narrow_panels_have_six_page_guides(self):
  for name in ('esp32-s3-touch-lcd-3.49', 'esp32-s3-touch-lcd-3.49-v2',
               'lilygo-t-display-s3-pro-mvsrlora', 'maza-ai-esp32-s3', 'maza-ai-esp32-s31'):
   with self.subTest(board=name):
    self.assertEqual(usage(name)['page_mode'],'six')

 def test_all_exact_boards_have_complete_localized_steps(self):
  bindings=json.loads((ROOT/'catalog/button-names.json').read_text())['boards']
  restart_by_locale={}
  guides={row['board']:row['usage'] for row in json.loads((ROOT/'docs/device-ui/boards.json').read_text())['boards']}
  for board in json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']:
   with self.subTest(board=board['name']):
    d=usage(board['name']);self.assertEqual(d['board'],board['name']);self.assertEqual(set(d['steps']),set(LANGS));self.assertLess(len(json.dumps(d,ensure_ascii=False,indent=2).encode()),65536)
    self.assertTrue(all(isinstance(value,str) and value for value in d['controls'].values()))
    reset=bindings[board['name']]['labels'].get('reset')
    self.assertNotIn('exit',d['controls'])
    self.assertEqual(d['controls'].get('reset'),reset)
    self.assertEqual(d['steps']['zh-CN'][-1],'重启设备即可返回启动器。')
    self.assertEqual(d['steps']['en'][-1],'Restart the device to return to the launcher.')
    self.assertTrue(guides[board['name']]==d,'regenerate the published board guide')
    for code,steps in d['steps'].items():
     self.assertEqual(d['tree'][code][1]['text'], steps[1])
     self.assertTrue(steps[-2].startswith(d['tree'][code][2]['text']))
     self.assertEqual(d['tree'][code][-1]['text'],steps[-1])
     self.assertNotIn('BOOT',steps[-1])
     self.assertNotIn('RST',steps[-1])
     self.assertEqual(steps[-1],restart_by_locale.setdefault(code,steps[-1]))
     self.assertNotRegex(' '.join(steps),r'(?i)3\s*[秒초]|three seconds|drei Sekunden|trois secondes|tres segundos|três segundos|три секунды')
     self.assertTrue(5<=len(steps)<=12)
     for step in steps:
      self.assertLessEqual(len(step.encode()),800);self.assertNotIn('{',step);self.assertNotIn('@',step);self.assertNotRegex(step,r'(?i)GPIO\s*\d+|\bNVS\b|\bADC\b|\bI2[CS]\b')
 def test_local_boards_do_not_share_incorrect_button_instructions(self):
  single=usage('bread-compact-wifi-lcd-st7735-80x160')['steps']['zh-CN'];three=usage('bread-compact-wifi-lcd-st7735-80x160-3key')['steps']['zh-CN']
  self.assertTrue(any('双击'in s for s in single));self.assertTrue(any('上键'in s and '下键'in s and 'BOOT'in s for s in three));self.assertTrue(any('双击返回'in s for s in three))
  self.assertFalse(any('长按换页'in s or '下一页'in s for s in three))
 def test_dual_and_rotary_navigation(self):
  dual=usage('df-k10')
  self.assertEqual(dual['page_mode'],'six')
  self.assertIn('A选择',dual['steps']['zh-CN'][2])
  self.assertIn('B执行',dual['steps']['zh-CN'][2])
  self.assertIn('长按A切页',dual['steps']['zh-CN'])
  self.assertTrue(any('双击'in s for s in usage('lilygo-t-circle-s3')['steps']['zh-CN']))

 def test_one_direction_board_does_not_invent_previous_key(self):
  for name in ['esp32-c6-lcd-0.85']:
   d=usage(name);step=d['steps']['zh-CN'][2]
   self.assertIn(d['controls']['next'] if d['controls']['next'] in ['BOOT','RST'] else '下键',step);self.assertNotIn('上键',step)
  d=usage('bread-compact-esp32');self.assertRegex(d['steps']['zh-CN'][2],r'上键[/／]下键');self.assertIn('双击返回',d['steps']['zh-CN'][2])
  d=usage('ai-passport');self.assertNotIn('BOOT',' '.join(d['steps']['zh-CN']))

 def test_button_roles_are_translated_and_touch_remains_gestures(self):
  for code in LANGS:
   d=usage('bread-compact-wifi-lcd-st7735-80x160-3key')
   self.assertNotRegex(' '.join(d['steps'][code]),r'GPIO|SET|K1|K2')
   self.assertNotEqual(d['steps'][code][2],d['steps']['en'][2]) if code!='en' else None
  touch=' '.join(usage('taiji-pi-s3')['steps']['zh-CN'])
  self.assertIn('滑动浏览或返回',touch)
  self.assertNotIn('确认键',touch);self.assertNotIn('返回键',touch)

 def test_rendered_device_button_hints_use_generic_roles(self):
  root=ROOT/'i18n/locales'
  for code in ['en','zh-CN','ja']:
   ui=json.loads((root/(code+'.json')).read_text())['ui']
   for key in ['%s: next; double: execute; hold: conversation',
       '%s/%s: choose; %s: execute; double: back; hold: conversation',
       'Turn: choose; %s: execute; double: back; hold: conversation']:
    self.assertNotRegex(ui[key],r'GPIO|BOOT|K1|K2|\bA:|\bB:')

 def test_all_board_trees_cover_all_menu_states_and_screen_policies(self):
  from board_ui_tree import DEPTHS,IDS,SIX_PAGE_ONLY
  localized = {code: json.loads((ROOT/'i18n/locales'/f'{code}.json').read_text())['ui'] for code in LANGS}
  curated_titles = {
   locale: json.loads((ROOT / 'i18n/locales' / f'{locale}.json').read_text())['ui']['Community picks']
   for locale in LANGS
  }
  for board in json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']:
   d=usage(board['name']);self.assertEqual(set(d['tree']),set(LANGS));self.assertEqual(set(d['display']),set(LANGS))
   self.assertLess(len(json.dumps(d,ensure_ascii=False,indent=2).encode()),60000)
   for locale,nodes in d['tree'].items():
    expected=[depth for key,depth in zip(IDS,DEPTHS) if d['page_mode']=='six' or key not in SIX_PAGE_ONLY]
    self.assertEqual([n['depth']for n in nodes],expected)
    for node in nodes:self.assertNotRegex(node['text'],r'GPIO\s*\d+|\bNVS\b|\bADC\b');self.assertNotIn('{',node['text'])
    with self.subTest(board=board['name'], locale=locale):
     ui=localized[locale]
     location=ui['System information' if d['page_mode']=='six' else 'XIAOKE']
     for action in ('View installation','Launcher update'):
      self.assertEqual(sum(n['text'].startswith(f"{location} → {ui[action]} · ") for n in nodes),1)
     curated_nodes = [index for index, node in enumerate(nodes) if node['text'].startswith(curated_titles[locale])]
     self.assertEqual(curated_nodes, [IDS.index('curated')] if d['page_mode'] == 'six' else [])
  self.assertIn('静态',usage('esp32-s3-epaper-1.54-v1')['display']['zh-CN'])
  self.assertIn('滚动',usage('esp32-s3-rlcd-4.2')['display']['zh-CN'])
  d=usage('esp32s3-korvo2-v3-rndis');text=' '.join(n['text']for n in d['tree']['zh-CN'])
  self.assertIn('SIM卡',text);self.assertNotIn('手机重试',text)
 def test_keyboard_uses_its_real_return_key_and_keeps_app_exit_separate(self):
  d=usage('m5stack-cardputer')['steps']['zh-CN'];self.assertTrue(any('删除键'in x and '返回'in x for x in d));self.assertNotIn('BOOT',d[-1])

 def test_touch_with_physical_key_documents_both_input_paths(self):
  d=usage('esp32-s3-touch-lcd-3.5')['steps']['zh-CN']
  self.assertTrue(any('点击固件打开'in x for x in d));self.assertTrue(any('BOOT'in x and '双击'in x for x in d))
  self.assertEqual(d[-1],'重启设备即可返回启动器。')
  self.assertTrue(any('左滑到下一页' in x and '右滑到上一页' in x for x in d));self.assertTrue(any('长按BOOT'in x for x in d))
  self.assertFalse(any('屏幕 BOOT'in x for x in d))
  small=usage('sp-esp32-s3-1.28-box')['steps']['zh-CN']
  self.assertTrue(any('点按开始，再点按结束' in x for x in small))
  square=usage('bread-compact-wifi-s3cam-st7789-240x240-4key')['steps']['zh-CN']
  self.assertTrue(any('BOOT / 副键'in x for x in square))
  d=usage('bread-compact-wifi')['steps']['zh-CN'];self.assertTrue(any('返回'in x for x in d))

 def test_named_hardware_controls_and_localized_navigation(self):
  guide=usage('bread-compact-wifi-lcd-st7735-80x160-3key')
  self.assertEqual(guide['controls']['reset'],'RST')
  for steps in guide['steps'].values():
   text=' '.join(steps);self.assertIn('BOOT',text)
   self.assertNotIn('确认键',text);self.assertNotIn('confirm button',text)
  self.assertEqual(guide['controls']['key'],'BOOT');self.assertEqual(guide['controls']['back'],'BOOT')
