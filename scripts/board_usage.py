"""Current exact-board operating guide; no retired settings/PTT/pairing flow."""
import json,re
from pathlib import Path
from board_ui_tree import guide_tree
from ui_screen_class import page_mode
ROOT=Path(__file__).resolve().parents[1]
LANGS = ('en', 'zh-CN', 'zh-TW', 'ja', 'ko', 'de', 'fr', 'es', 'pt-BR', 'ru')

KNOWN_CONTROLS = frozenset({'adc-keypad-and-button',
           'adc-six-key',
           'adc-three-key',
           'button-gesture',
           'buttons',
           'expander-and-gpio-buttons',
           'expander-two-key',
           'four-button',
           'keyboard-and-button',
           'ok-and-back-buttons',
           'rotary-and-expander-button',
           'rotary-touch-and-button',
           'single-button-gesture',
           'three-button',
           'touch',
           'touch-and-button',
           'touch-and-buttons',
           'touch-and-head-sensor',
           'touch-only',
           'two-button'})

TEXT = {'en': {0: 'Connect power. Wait for the device to start.',
        1: 'On your phone, connect to the hotspot shown on the screen. No hotspot password is needed. Open '
           '192.168.4.1, choose your Wi-Fi and enter its password.',
        2: 'Insert a working SIM card. Wait for the mobile network to connect.',
        12: 'While running firmware, hold {exit} for three seconds to return to the launcher.',
        13: 'While running firmware, touch and hold the screen for three seconds to return to the launcher.',
        14: 'While running firmware, touch and hold the head sensor for three seconds to return to the launcher.',
        22: '{reset}: press once to restart the current program. To return to the launcher from firmware, hold '
            '{exit} for three seconds instead.'},
 'zh-CN': {0: '接通电源，等待启动。',
           1: '用手机连接屏幕显示的热点，无需热点密码。打开192.168.4.1，选择家中Wi-Fi并输入它的密码。',
           2: '插入可用SIM卡，等待移动网络连接。',
           12: '使用固件时，按住{exit}3秒返回启动器。',
           13: '使用固件时，持续按住屏幕3秒返回启动器。',
           14: '使用固件时，持续触摸头部传感器3秒返回启动器。',
           22: '{reset}：按一下重启当前程序。从固件返回启动器，请按住{exit}3秒。'},
 'zh-TW': {0: '接通電源，等待啟動。',
           1: '用手機連接螢幕顯示的熱點，無需熱點密碼。開啟192.168.4.1，選擇家中Wi-Fi並輸入它的密碼。',
           2: '插入可用SIM卡，等待行動網路連線。',
           12: '使用韌體時，按住{exit}3秒返回啟動器。',
           13: '使用韌體時，持續按住螢幕3秒返回啟動器。',
           14: '使用韌體時，持續觸摸頭部感測器3秒返回啟動器。',
           22: '{reset}：按一下重新啟動目前程式。從韌體返回啟動器，請按住{exit}3秒。'},
 'ja': {0: '電源を接続し、起動を待ちます。',
        1: 'スマートフォンを画面のアクセスポイントに接続します。接続パスワードは不要です。192.168.4.1を開き、自宅のWi-Fiとそのパスワードを設定します。',
        2: '有効なSIMカードを挿入し、モバイル回線の接続を待ちます。',
        12: 'ファームウェア内で{exit}を3秒押すとランチャーに戻ります。',
        13: 'ファームウェア内で画面を3秒押し続けるとランチャーに戻ります。',
        14: 'ファームウェア内で頭部センサーに3秒触れるとランチャーに戻ります。',
        22: '{reset}は現在のプログラムを再起動します。ファームウェアからランチャーに戻るには{exit}を3秒押します。'},
 'ko': {0: '전원을 연결하고 시작을 기다리세요.',
        1: '휴대폰을 화면에 표시된 핫스팟에 연결하세요. 핫스팟 비밀번호는 없습니다. 192.168.4.1에서 집의 Wi-Fi를 선택하고 해당 비밀번호를 입력하세요.',
        2: '사용 가능한 SIM을 넣고 이동통신 연결을 기다리세요.',
        12: '펌웨어에서 {exit}을 3초 누르면 런처로 돌아갑니다.',
        13: '펌웨어에서 화면을 3초 누르면 런처로 돌아갑니다.',
        14: '펌웨어에서 머리 센서를 3초 만지면 런처로 돌아갑니다.',
        22: '{reset}: 한 번 누르면 현재 프로그램 재시작. 펌웨어에서 런처로 돌아가려면 {exit}을 3초 누르세요.'},
 'de': {0: 'Strom anschließen und den Start abwarten.',
        1: 'Das Handy mit dem angezeigten Hotspot verbinden. Dafür ist kein Passwort nötig. Unter '
           '192.168.4.1 das eigene WLAN wählen und dessen Passwort eingeben.',
        2: 'Eine aktive SIM einsetzen und die Mobilfunkverbindung abwarten.',
        12: 'In einer Firmware {exit} drei Sekunden halten, um zum Launcher zurückzukehren.',
        13: 'In einer Firmware den Bildschirm drei Sekunden halten, um zum Launcher zurückzukehren.',
        14: 'In einer Firmware den Kopfsensor drei Sekunden berühren, um zum Launcher zurückzukehren.',
        22: '{reset}: aktuelles Programm neu starten. Für die Rückkehr von einer Firmware zum Launcher {exit} drei '
            'Sekunden halten.'},
 'fr': {0: 'Branchez l’alimentation et attendez le démarrage.',
        1: 'Connectez le téléphone au point d’accès affiché, sans mot de passe. Ouvrez 192.168.4.1, '
           'choisissez votre Wi-Fi et saisissez son mot de passe.',
        2: 'Insérez une carte SIM active et attendez la connexion mobile.',
        12: 'Dans un micrologiciel, maintenez {exit} trois secondes pour revenir au lanceur.',
        13: 'Dans un micrologiciel, maintenez l’écran trois secondes pour revenir au lanceur.',
        14: 'Dans un micrologiciel, touchez le capteur de tête trois secondes pour revenir au lanceur.',
        22: '{reset} : redémarrer le programme actuel. Pour revenir d’un micrologiciel au lanceur, maintenez plutôt '
            '{exit} trois secondes.'},
 'es': {0: 'Conecta la alimentación y espera al inicio.',
        1: 'Conecta el móvil al punto de acceso indicado, sin contraseña. Abre 192.168.4.1, elige tu Wi-Fi e '
           'introduce su contraseña.',
        2: 'Inserta una SIM activa y espera la conexión móvil.',
        12: 'En un firmware, mantén {exit} tres segundos para volver al lanzador.',
        13: 'En un firmware, mantén la pantalla tres segundos para volver al lanzador.',
        14: 'En un firmware, toca el sensor de la cabeza tres segundos para volver al lanzador.',
        22: '{reset}: reinicia el programa actual. Para volver de un firmware al lanzador, mantén {exit} tres '
            'segundos.'},
 'pt-BR': {0: 'Ligue a alimentação e aguarde a inicialização.',
           1: 'Conecte o celular ao ponto de acesso mostrado, sem senha. Abra 192.168.4.1, escolha seu Wi-Fi '
              'e informe a senha dele.',
           2: 'Insira um SIM ativo e aguarde a conexão móvel.',
           12: 'No firmware, segure {exit} por três segundos para voltar ao launcher.',
           13: 'No firmware, segure a tela por três segundos para voltar ao launcher.',
           14: 'No firmware, toque o sensor da cabeça por três segundos para voltar ao launcher.',
           22: '{reset}: reinicia o programa atual. Para voltar de um firmware ao launcher, segure {exit} três '
               'segundos.'},
 'ru': {0: 'Подключите питание и дождитесь запуска.',
        1: 'Подключите телефон к точке доступа с экрана. Пароль точки не нужен. Откройте 192.168.4.1, '
           'выберите домашнюю сеть Wi-Fi и введите её пароль.',
        2: 'Вставьте активную SIM-карту и дождитесь мобильного подключения.',
        12: 'В прошивке удерживайте {exit} три секунды для возврата в лаунчер.',
        13: 'В прошивке удерживайте экран три секунды для возврата в лаунчер.',
        14: 'В прошивке касайтесь датчика головы три секунды для возврата в лаунчер.',
        22: '{reset}: перезапуск текущей программы. Для возврата из прошивки в лаунчер удерживайте {exit} три '
            'секунды.'}}

REGISTER_STEP = {'en': 'After connecting, enter the server-issued registration code in Community → My devices → Add device. '
       'Installed firmware remains usable offline.',
 'zh-CN': '联网后，在社区“我的设备 → 添加设备”输入服务器下发的登记码。离线仍可使用已安装固件。',
 'zh-TW': '連線後，在社群「我的裝置 → 新增裝置」輸入伺服器下發的登記碼。離線仍可用已安裝韌體。',
 'ja': '接続後、コミュニティのマイデバイス→追加でサーバー発行の登録コードを入力。既存ファームウェアはオフラインでも使用可能。',
 'ko': '연결 후 커뮤니티 → 내 기기 → 기기 추가에서 서버의 등록 코드를 입력합니다. 설치된 펌웨어는 오프라인에서도 사용 가능합니다.',
 'de': 'Nach dem Verbinden den Servercode unter Community → Meine Geräte → Hinzufügen eingeben. Installierte '
       'Die Firmware bleibt offline verfügbar.',
 'fr': 'Une fois connecté, saisir le code du serveur dans Communauté → Mes appareils → Ajouter. micrologiciels '
       'installées utilisables hors ligne.',
 'es': 'Tras conectar, introducir el código del servidor en Comunidad → Mis dispositivos → Añadir. Las '
       'firmwares instalados funcionan sin conexión según sus requisitos.',
 'pt-BR': 'Após conectar, informe o código do servidor em Comunidade → Meus dispositivos → Adicionar. '
          'firmwares instalados continuam disponíveis offline.',
 'ru': 'После подключения введите код сервера: Сообщество → Мои устройства → Добавить. Установленные '
       'прошивки доступны без сети.'}

VOICE_STEPS = {'en': 'Hold {key} to start a conversation. Release and speak after Listening. '
       'Keep talking after each reply. Hold again to end; 30 seconds of '
       'silence also ends it.',
 'zh-CN': '长按{key}开启对话，松手后看到“聆听中”即可说话；每次答复后可继续说。再次长按结束，静默30秒也会结束。',
 'zh-TW': '長按{key}開啟對話；放手後看到「聆聽中」即可說話，答覆後可繼續說。再次長按或靜默30秒結束。',
 'ja': '{key}を長押しして会話を開始。離して「聴いています」の後に話します。返答後も続けて話せます。再度長押し、または30秒の無言で終了。',
 'ko': '{key}를 길게 눌러 대화 시작. 손을 떼고 듣는 중 안내 후 말하세요. 답변 후 계속 말할 수 있습니다. 다시 길게 '
       '누르거나 30초 침묵하면 종료.',
 'de': '{key} halten, um ein Gespräch zu starten. Loslassen und nach der '
       'Höranzeige sprechen; nach jeder Antwort weitersprechen. Erneut halten '
       'oder 30 Sekunden schweigen beendet es.',
 'fr': 'Maintenir {key} pour démarrer une conversation. Relâcher puis parler '
       'après le signal d’écoute ; continuer après chaque réponse. Maintenir à '
       'nouveau ou garder le silence 30 secondes pour terminer.',
 'es': 'Mantener {key} inicia una conversación. Soltar y hablar tras el aviso '
       'de escucha; continuar después de cada respuesta. Mantener otra vez o '
       'guardar silencio 30 segundos la termina.',
 'pt-BR': 'Segure {key} para iniciar uma conversa. Solte e fale após o aviso '
          'de escuta; continue após cada resposta. Segure novamente ou fique '
          'em silêncio por 30 segundos para encerrar.',
 'ru': 'Удерживайте {key} для начала разговора. Отпустите и говорите после '
       'сигнала; продолжайте после каждого ответа. Повторное удержание или 30 '
       'секунд тишины завершает разговор.'}

READ_STEPS = {'en': 'Open About to read all text. Long descriptions scroll up slowly; '
       'direction keys adjust the position. E-paper stays static and uses the '
       'keys.',
 'zh-CN': '打开固件介绍阅读全文；长文缓慢向上滚动，方向键可调整位置。电子纸静态显示，用按键阅读。',
 'zh-TW': '開啟韌體介紹閱讀全文；長文緩慢向上捲動，方向鍵可調整位置。電子紙靜態顯示，用按鍵閱讀。',
 'ja': '説明を開いて全文を読みます。長文はゆっくり上へスクロールし、方向キーで位置を調整できます。電子ペーパーは静止表示でキー操作。',
 'ko': '설명에서 전체 내용을 읽습니다. 긴 글은 천천히 위로 흐르며 방향 버튼으로 조절합니다. 전자종이는 정적으로 표시하고 버튼으로 '
       '읽습니다.',
 'de': 'Beschreibung vollständig öffnen. Lange Texte scrollen langsam nach '
       'oben; Richtungstasten ändern die Position. E-Paper bleibt statisch und '
       'wird per Taste bedient.',
 'fr': 'Ouvrir la description complète. Le texte long défile lentement vers le '
       'haut ; les touches règlent la position. Le papier électronique reste '
       'fixe, avec lecture par touches.',
 'es': 'Abrir la descripción completa. El texto largo sube despacio; las '
       'teclas ajustan la posición. El papel electrónico queda fijo y se lee '
       'con teclas.',
 'pt-BR': 'Abra a descrição completa. Textos longos sobem devagar; as teclas '
          'ajustam a posição. Papel eletrônico fica estático, com leitura '
          'pelas teclas.',
 'ru': 'Откройте полное описание. Длинный текст медленно движется вверх, '
       'положение меняется кнопками. Электронная бумага остаётся неподвижной, '
       'чтение кнопками.'}

TOUCH_STEPS = {
    'en': 'Tap a firmware entry to open it. Swipe to browse or go back. On a section page, swipe left for the next page or right for the previous page. On a list, tap the voice button once to start and again to end the conversation.',
    'zh-CN': '点击固件打开，滑动浏览或返回。在常驻页左滑到下一页，右滑到上一页。列表显示语音按钮时，点按开始，再点按结束。',
    'zh-TW': '點選韌體開啟，滑動瀏覽或返回。在常駐頁左滑到下一頁，右滑到上一頁。清單顯示語音按鈕時，點按開始，再點按結束。',
    'ja': 'ファームウェアをタップして開き、スワイプで閲覧・戻る。カテゴリ画面では左スワイプで次へ、右スワイプで前へ。一覧に音声ボタンが表示されたら、タップで開始し、もう一度タップで終了。',
    'ko': '펌웨어를 눌러 열고 밀어서 탐색하거나 돌아갑니다. 섹션 화면에서 왼쪽으로 밀면 다음, 오른쪽으로 밀면 이전 페이지로 이동합니다. 목록의 음성 버튼을 눌러 대화를 시작하고 다시 눌러 끝냅니다.',
    'de': 'Firmware antippen, zum Blättern oder Zurückgehen wischen. Auf einer Rubrikseite nach links zur nächsten oder nach rechts zur vorherigen Seite wischen. In der Liste die Sprachtaste zum Starten antippen und zum Beenden erneut antippen.',
    'fr': 'Touchez un micrologiciel pour l’ouvrir, balayez pour naviguer ou revenir. Sur une page de rubrique, balayez à gauche pour avancer ou à droite pour revenir à la rubrique précédente. Dans la liste, touchez le bouton vocal pour commencer, puis touchez-le de nouveau pour terminer.',
    'es': 'Toca un firmware para abrirla y desliza para explorar o volver. En una sección, desliza a la izquierda para ir a la siguiente página o a la derecha para ir a la anterior. En la lista, toca el botón de voz para iniciar la conversación y vuelve a tocarlo para terminarla.',
    'pt-BR': 'Toque em um firmware para abrir e deslize para navegar ou voltar. Em uma seção, deslize para a esquerda para avançar ou para a direita para voltar à seção anterior. Na lista, toque no botão de voz para iniciar a conversa e toque de novo para encerrar.',
    'ru': 'Коснитесь прошивки, чтобы открыть его. Листайте или возвращайтесь свайпом. На странице раздела смахните влево для перехода вперёд или вправо для перехода к предыдущему разделу. В списке нажмите кнопку голоса для начала и нажмите ещё раз для завершения разговора.',
}
BOOT_ALIAS = dict(zip(LANGS, ('auxiliary button', '副键', '副鍵', '補助キー', '보조 버튼',
                            'Zusatztaste', 'bouton auxiliaire', 'botón auxiliar',
                            'botão auxiliar', 'дополнительная кнопка')))


def _sources(folder):
    files=set(folder.glob('*.cc'))|set(folder.glob('*.cpp'))|set(folder.glob('*.h'))|set(folder.glob('*.hpp'))
    for p in list(files):
        for name in re.findall(r'#include\s+"([^"]+)"',p.read_text()):
            q=(p.parent/name).resolve()
            if q.is_file() and q.is_relative_to(ROOT.resolve()/'main/boards'):files.add(q)
    return '\n'.join(p.read_text()for p in sorted(files))

def usage(variant):
    adapters = json.loads((ROOT / 'main/boards/adapters.json').read_text())
    folder = ROOT / 'main/boards' / adapters[variant]['directory']
    port = json.loads((folder / 'port.json').read_text())
    controls = port['controls']
    source = _sources(folder)
    constants = {k: int(v) for k, v in re.findall('#define\\s+(\\w+)\\s+(-?\\d+)\\b', source)}

    def pin(name, default=-1):
        values = re.findall('\\.' + name + '\\s*=\\s*(-?\\w+)', source)
        resolved = {int(v) if re.fullmatch('-?\\d+', v) else constants.get(v, -1) for v in values}
        if len(resolved) > 1:
            raise ValueError(f'{variant}: ambiguous {name}; add explicit board controls')
        return next(iter(resolved), default)
    action = pin('action', controls['exit_gpio'])
    previous = pin('up', controls.get('up_gpio', -1))
    following = pin('down', controls.get('down_gpio', -1))
    back = pin('back')
    kind = controls['kind']
    if kind not in KNOWN_CONTROLS:
        raise ValueError(f'{variant}: unreviewed control kind {kind}')
    touch = 'touch' in controls.get('navigation', [])
    key = '@confirm'
    back_label = '@back' if back >= 0 and back != action else key
    params = {'key': key, 'previous': '@previous', 'next': '@next', 'back': back_label, 'exit': key if controls['exit_gpio'] == action else '@back'}
    if 'keyboard' in kind:
        params['back'] = '@delete'
    elif 'rotary' in kind:
        params['back'] = '@knob' if not touch else back_label
        if not controls.get('physical_column_gesture', True):
            params['back'] = '@knob'
    elif touch:
        pass
    elif kind == 'expander-two-key':
        params['exit'] = key
    elif previous >= 0 or following >= 0 or kind in ['three-button', 'four-button', 'adc-six-key', 'adc-keypad-and-button', 'adc-three-key', 'buttons', 'expander-and-gpio-buttons']:
        if kind == 'adc-six-key':
            params.update(back=key, exit=key)
        elif kind == 'adc-three-key':
            params['back'] = params['key']
        elif kind == 'adc-keypad-and-button':
            params['back'] = '@back'
    dedicated_back = back >= 0 and back != action or 'keyboard' in kind
    if touch:
        if action >= 0:
            pass
        if action >= 0 or back >= 0:
            pass
        if action >= 0 or back >= 0:
            pass
    if kind in ['keyboard-and-button', 'adc-keypad-and-button', 'rotary-and-expander-button'] and controls['exit_gpio'] == 0:
        params['exit'] = 'BOOT'
    binding = json.loads((ROOT / 'catalog/button-names.json').read_text())['boards'][variant]
    physical = binding['labels']
    params.update(fallback=physical.get('fallback', ''), reset=physical.get('reset', ''))
    for role, param in [('confirm', 'key'), ('back', 'back'), ('previous', 'previous'), ('next', 'next'), ('exit', 'exit')]:
        if physical.get(role) and (not (param == 'back' and params[param] == '@knob')):
            params[param] = {'Delete': '@delete', 'Enter': '@enter', 'knob': '@knob'}.get(physical[role], physical[role])
    if kind in ['keyboard-and-button', 'rotary-and-expander-button'] and params['fallback']:
        pass
    if params['reset']:
        pass
    method = controls.get('exit_method', '')
    if method == 'touch-hold-3s':
        pass
    elif method == 'head-touch-hold-3s':
        pass
    localized_labels = {'en': ('up button', 'down button', 'knob', 'confirm button', 'back button'), 'zh-CN': ('上键', '下键', '旋钮', '确认键', '返回键'), 'zh-TW': ('上鍵', '下鍵', '旋鈕', '確認鍵', '返回鍵'), 'ja': ('上キー', '下キー', 'つまみ', '決定キー', '戻るキー'), 'ko': ('위 버튼', '아래 버튼', '다이얼', '확인 버튼', '뒤로 버튼'), 'de': ('Auf-Taste', 'Ab-Taste', 'Drehknopf', 'Bestätigungstaste', 'Zurück-Taste'), 'fr': ('touche haut', 'touche bas', 'molette', 'touche de validation', 'touche retour'), 'es': ('botón arriba', 'botón abajo', 'mando', 'botón de confirmar', 'botón de volver'), 'pt-BR': ('botão para cima', 'botão para baixo', 'botão giratório', 'botão de confirmar', 'botão de voltar'), 'ru': ('кнопка вверх', 'кнопка вниз', 'ручка', 'кнопка подтверждения', 'кнопка назад')}
    delete_labels = {'en': 'Delete', 'zh-CN': '删除键', 'zh-TW': '刪除鍵', 'ja': 'Deleteキー', 'ko': 'Delete 키', 'de': 'Delete-Taste', 'fr': 'Suppr', 'es': 'Supr', 'pt-BR': 'Delete', 'ru': 'Delete'}
    localized = {code: {k: dict(zip(('@previous', '@next', '@knob', '@confirm', '@back'), localized_labels[code])).get(v, v) for k, v in params.items()} for code in LANGS}
    enter_labels = {'en': 'Enter', 'zh-CN': '回车键', 'zh-TW': 'Enter鍵', 'ja': 'Enterキー', 'ko': 'Enter 키', 'de': 'Enter-Taste', 'fr': 'Entrée', 'es': 'Intro', 'pt-BR': 'Enter', 'ru': 'Enter'}
    for code in LANGS:
        localized[code] = {key: enter_labels[code] if value == '@enter' else value for key, value in localized[code].items()}
        localized[code] = {key: delete_labels[code] if value == '@delete' else value for key, value in localized[code].items()}
    selection_back = kind == 'ok-and-back-buttons'
    dedicated_back = dedicated_back and (not selection_back) or kind in ('keyboard-and-button', 'adc-six-key', 'adc-keypad-and-button')
    if (dedicated_back or selection_back) and physical.get('back') == 'BOOT' and (physical.get('confirm') != 'BOOT'):
        for labels in localized.values():
            labels['key'], labels['back'] = ('BOOT', labels['key'])
    if kind == 'expander-and-gpio-buttons':
        previous = following = 1
    if kind in ('adc-three-key', 'adc-six-key', 'adc-keypad-and-button', 'keyboard-and-button'):
        previous = following = 1
    if kind == 'expander-two-key':
        following = 1
    if selection_back:
        following = 1
        selection_labels = dict(zip(LANGS, ['selection button', '选择键', '選擇鍵', '選択キー', '선택 버튼', 'Auswahltaste', 'touche de sélection', 'botón de selección', 'botão de seleção', 'кнопка выбора']))
        for code, labels in localized.items():
            labels['next'] = physical.get('next') or selection_labels[code]
    back_direction = binding.get('back_direction', 0)
    dedicated_back = controls.get('dedicated_back', dedicated_back)
    for labels in localized.values():
        for role, label in controls.get('control_labels', {}).items():
            labels['key' if role == 'confirm' else role] = label
    if back_direction:
        dedicated_back = False
        previous = following = 1
    profile = 6 if 'rotary' in kind else 3 if dedicated_back else 2 if previous >= 0 and following >= 0 else 1 if previous >= 0 or following >= 0 else 0
    if profile == 1 and previous < 0:
        for labels in localized.values():
            labels['previous'] = labels['next']
    has_physical = action >= 0 or back >= 0 or kind not in ('touch-only', 'touch', 'touch-and-head-sensor')
    screen = {**port['screen'], **port.get('screen_variants', {}).get(variant, {})}
    mode = page_mode(screen['width'], screen['height'], touch, profile == 0, port['screen'].get('class_override'))
    localized_steps = {}
    for code in LANGS:
        labels = {**localized[code]}
        locale = json.loads((ROOT / 'i18n/locales' / (code + '.json')).read_text())['ui']
        if 'primary_alias_gpio' in controls:
            for role in ('key', 'exit'):
                labels[role] += f' / {BOOT_ALIAS[code]}'
        lines = [TEXT[code][i].format(**labels) for i in (0, 2 if port['network']['transport'] in ('ml307', 'rndis') else 1)]
        if has_physical:
            arrows = (labels['previous'], labels['next']) if 'keyboard' not in kind else (';', '.')
            if profile == 0:
                instruction = locale['%s: next; double: execute'] % labels['key']
            elif profile == 6:
                instruction = locale['Turn: choose; %s: execute; double: back'] % labels['key']
            elif profile == 3:
                instruction = locale['%s/%s: choose; %s: open; %s: return'] % (
                    *arrows, labels['key'], labels['back'])
                instruction += f" · {labels['key']} ×2 ↩"
            else:
                keys = (labels['previous'],) if profile == 1 else arrows
                subject = '%s' if profile == 1 else '%s/%s'
                instruction = locale[f'{subject}: choose; %s: execute; double: back'] % (*keys, labels['key'])
            lines.append(instruction)
            if mode == 'six' and profile in (1, 2, 3) and not touch:
                if profile == 1:
                    direction = labels['previous'] if previous >= 0 else labels['next']
                    lines.append(locale['Hold %s to switch pages'] % direction)
                else:
                    lines.append(locale['Hold %s/%s to switch pages'] % arrows)
            lines.append(VOICE_STEPS[code].format(**labels))
        if touch:
            copy = TOUCH_STEPS[code]
            chunks = re.split(r'(?<=[.。])\s*', copy)
            if mode == 'one' and len(chunks) >= 3:
                del chunks[-3 if not chunks[-1] else -2]
            lines.append(' '.join(filter(None, chunks)))
        if mode == 'six':
            lines.append(READ_STEPS[code])
        lines.append(REGISTER_STEP[code])
        if params['reset']:
            lines += [TEXT[code][22].format(**labels)]
        lines += [TEXT[code][13 if method == 'touch-hold-3s' else 14 if method == 'head-touch-hold-3s' else 12].format(**labels)]
        localized_steps[code] = lines
    displays, trees = guide_tree(screen, touch, localized_steps, mode)
    result = {'schema_version': 1, 'board': variant, 'page_mode': mode, 'controls': {'kind': kind, **{key: value for key, value in localized['en'].items() if value}}, 'steps': localized_steps, 'display': displays, 'tree': trees}
    if len(json.dumps(result, ensure_ascii=False, indent=2).encode()) > 60000:
        raise ValueError(f'{variant}: operating guide exceeds upload budget')
    return result

if __name__=='__main__':
    data=json.loads((ROOT/'catalog/base-boards.json').read_text())
    for v in data['variants']:usage(v['name'])
    print('Validated localized usage for',len(data['variants']),'exact boards')
