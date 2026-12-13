"""Device interaction tree for firmware upload metadata."""
import json
from pathlib import Path

COLUMNS = json.loads((Path(__file__).resolve().parents[1]/'catalog/device-columns.json').read_text())
IDS=['startup','network','registration','offline','columns','installed','mine','latest','curated','downloads','system','browse','details','install','progress','space','voice','conversation','scope','results','favorite','update','exit']
DEPTHS=(0,1,1,1,0,1,1,1,1,1,1,0,1,1,2,2,0,1,1,1,1,0,0)
SIX_PAGE_ONLY = {'columns', 'mine', 'latest', 'curated', 'downloads', 'system', 'browse', 'details', 'results'}

FAMILIES = ('oled32', 'oled64', 'matrix', 'compact', 'rect', 'touch', 'round', 'epaper', 'rlcd')
DISPLAY = {
 'en': 'Small monochrome screen: one focused line|Monochrome screen: title and summary|LED matrix: focused item|Small color screen: one item with title and summary|Color screen: scrollable list|Touchscreen: tap items, swipe to browse|Round screen: content stays within the visible area|E-paper: static text, complete wrapped instructions|Reflective screen: scrollable text'.split('|'),
 'zh-CN': '小单色屏：单行显示当前项|单色屏：标题和摘要|点阵屏：聚焦当前项|小彩屏：逐项显示标题和摘要|彩屏：列表浏览|触屏：点击打开，滑动浏览|圆屏：内容避开不可见边缘|电子纸：静态文字，完整换行说明|反射屏：支持文字滚动'.split('|'),
 'zh-TW': '小單色屏：單行顯示目前項目|單色屏：標題和摘要|點陣屏：聚焦目前項目|小彩屏：逐項顯示標題和摘要|彩屏：清單瀏覽|觸屏：點選開啟，滑動瀏覽|圓屏：內容避開不可見邊緣|電子紙：靜態文字，完整換行說明|反射屏：支援文字捲動'.split('|'),
 'ja': '小型単色画面：選択項目を1行表示|単色画面：名前と概要|LEDマトリクス：選択項目を表示|小型カラー画面：名前と概要を1項目ずつ表示|カラー画面：一覧をスクロール|タッチ画面：タップで開き、スワイプで選択|丸い画面：見える領域内に表示|電子ペーパー：静止表示、操作説明は折り返し|反射型画面：文字スクロール対応'.split('|'),
 'ko': '작은 단색 화면: 현재 항목 한 줄|단색 화면: 제목과 요약|LED 매트릭스: 현재 항목 표시|작은 컬러 화면: 제목과 요약을 항목별 표시|컬러 화면: 목록 탐색|터치 화면: 눌러 열고 밀어서 탐색|원형 화면: 보이는 영역 안에 표시|전자종이: 정적 텍스트와 전체 줄바꿈 안내|반사형 화면: 텍스트 스크롤 지원'.split('|'),
 'de': 'Kleiner Monochrombildschirm: eine Fokuszeile|Monochrom: Titel und Kurztext|LED-Matrix: gewählter Eintrag|Kleiner Farbbildschirm: ein Eintrag mit Titel und Kurztext|Farbbildschirm: blätterbare Liste|Touchscreen: antippen und wischen|Runder Bildschirm: Inhalt im sichtbaren Bereich|E-Paper: statischer Text, vollständige umbrochene Hinweise|Reflektiver Bildschirm: Text kann scrollen'.split('|'),
 'fr': 'Petit écran monochrome : une ligne sélectionnée|Écran monochrome : titre et résumé|Matrice LED : élément sélectionné|Petit écran couleur : titre et résumé par élément|Écran couleur : liste déroulante|Écran tactile : toucher et balayer|Écran rond : contenu dans la zone visible|Papier électronique : texte fixe, consignes complètes sur plusieurs lignes|Écran réflectif : texte défilant'.split('|'),
 'es': 'Pantalla monocroma pequeña: una línea seleccionada|Pantalla monocroma: título y resumen|Matriz LED: elemento seleccionado|Pantalla de color pequeña: título y resumen por elemento|Pantalla de color: lista desplazable|Pantalla táctil: tocar y deslizar|Pantalla redonda: contenido en la zona visible|Papel electrónico: texto fijo, instrucciones completas en varias líneas|Pantalla reflectante: texto desplazable'.split('|'),
 'pt-BR': 'Tela monocromática pequena: uma linha selecionada|Tela monocromática: título e resumo|Matriz LED: item selecionado|Tela colorida pequena: título e resumo por item|Tela colorida: lista rolável|Tela sensível ao toque: tocar e deslizar|Tela redonda: conteúdo na área visível|Papel eletrônico: texto estático, instruções completas em várias linhas|Tela refletiva: texto com rolagem'.split('|'),
 'ru': 'Малый монохромный экран: одна выбранная строка|Монохромный экран: название и краткое описание|LED-матрица: выбранный пункт|Малый цветной экран: название и описание одного пункта|Цветной экран: прокручиваемый список|Сенсорный экран: касание и свайп|Круглый экран: текст в видимой области|Электронная бумага: неподвижный текст, полная инструкция с переносами|Отражающий экран: прокрутка текста'.split('|')
}


def family(screen, touch):
    if screen['driver'] in {'ssd1681', 'epaper', 'uc-like-native-2683'}:
        return 'epaper'
    if screen['driver'] == 'rlcd':
        return 'rlcd'
    if screen['driver'] == 'hub75':
        return 'matrix'
    if screen['driver'] == 'ssd1306':
        return 'oled32' if screen['height'] <= 32 else 'oled64'
    if screen.get('round'):
        return 'round'
    if touch:
        return 'touch'
    return 'compact' if screen['height'] <= 80 else 'rect'



def guide_tree(screen,touch,steps,mode):
 group=family(screen,touch);trees={};displays={}
 for code,labels in COLUMNS.items():
  nodes=[dict(depth=d,text=t) for d,t in labels]
  nodes[1]['text']=steps[code][1]
  nodes[-1]['text']=steps[code][-1]
  ui=json.loads((Path(__file__).resolve().parents[1]/'i18n/locales'/f'{code}.json').read_text())['ui']
  location=ui['System information' if mode=='six' else 'XIAOKE']
  for key,action in (('progress','View installation'),('update','Launcher update')):
   node=nodes[IDS.index(key)]
   node['text']=f"{location} → {ui[action]} · {node['text']}"
  if mode == 'one':
   nodes = [node for key, node in zip(IDS, nodes) if key not in SIX_PAGE_ONLY]
  trees[code]=nodes
  displays[code]=f"{screen['width']}×{screen['height']} · "+DISPLAY[code][FAMILIES.index(group)]
 return displays,trees
