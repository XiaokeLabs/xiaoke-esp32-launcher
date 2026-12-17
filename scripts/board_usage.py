"""Operating guide for each board configuration."""
import json,re
from pathlib import Path
from board_ui_tree import guide_tree, COLUMNS, IDS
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
        1: 'If a Wi-Fi QR code appears, scan it with your phone. You can also join the displayed hotspot manually without a password. If setup does not open, go to http://192.168.4.1/. Choose your home Wi-Fi, enter its password and connect.',
        2: 'Insert a working SIM card. Wait for the mobile network to connect.',
        12: 'Restart the device to return to the launcher.'},
 'zh-CN': {0: '接通电源，等待启动。',
           1: '屏幕上有配网二维码时，可用手机扫码加入热点。也可手动加入屏幕显示的免密热点。若配网页未弹出，打开 http://192.168.4.1/。选择家里的 Wi-Fi，输入密码并连接。',
           2: '插入可用SIM卡，等待移动网络连接。',
           12: '重启设备即可返回启动器。'},
 'zh-TW': {0: '接通電源，等待啟動。',
           1: '若畫面顯示配網 QR 碼，可用手機掃碼加入熱點。也可手動加入畫面顯示的免密碼熱點。若未自動開啟設定頁，請開啟 http://192.168.4.1/。選擇家中的 Wi-Fi，輸入密碼並連線。',
           2: '插入可用SIM卡，等待行動網路連線。',
           12: '重新啟動裝置即可返回啟動器。'},
 'ja': {0: '電源を接続し、起動を待ちます。',
        1: 'Wi-Fi 設定用の QR コードが表示されたら、スマートフォンで読み取ります。画面のアクセスポイントにパスワードなしで手動接続することもできます。設定画面が開かない場合は http://192.168.4.1/ を開きます。自宅の Wi-Fi を選び、パスワードを入力して接続します。',
        2: '有効なSIMカードを挿入し、モバイル回線の接続を待ちます。',
        12: 'デバイスを再起動するとランチャーに戻ります。'},
 'ko': {0: '전원을 연결하고 시작을 기다리세요.',
        1: 'Wi-Fi 설정 QR 코드가 보이면 휴대폰으로 스캔하세요. 화면에 표시된 핫스팟에 비밀번호 없이 직접 연결해도 됩니다. 설정 페이지가 열리지 않으면 http://192.168.4.1/ 을 여세요. 집의 Wi-Fi를 선택하고 비밀번호를 입력해 연결하세요.',
        2: '사용 가능한 SIM을 넣고 이동통신 연결을 기다리세요.',
        12: '기기를 다시 시작하면 런처로 돌아갑니다.'},
 'de': {0: 'Strom anschließen und den Start abwarten.',
        1: 'Falls ein WLAN-QR-Code erscheint, scanne ihn mit dem Handy. Du kannst dich auch ohne Passwort mit dem angezeigten Hotspot verbinden. Falls sich die Einrichtung nicht öffnet, rufe http://192.168.4.1/ auf. Wähle dein WLAN, gib das Passwort ein und verbinde dich.',
        2: 'Eine aktive SIM einsetzen und die Mobilfunkverbindung abwarten.',
        12: 'Starte das Gerät neu, um zum Launcher zurückzukehren.'},
 'fr': {0: 'Branchez l’alimentation et attendez le démarrage.',
        1: 'Si un QR code Wi-Fi apparaît, scannez-le avec votre téléphone. Vous pouvez aussi rejoindre le point d’accès affiché sans mot de passe. Si la page ne s’ouvre pas, ouvrez http://192.168.4.1/. Choisissez votre Wi-Fi, saisissez son mot de passe et connectez-vous.',
        2: 'Insérez une carte SIM active et attendez la connexion mobile.',
        12: 'Redémarrez l’appareil pour revenir au lanceur.'},
 'es': {0: 'Conecta la alimentación y espera al inicio.',
        1: 'Si aparece un código QR de Wi-Fi, escanéalo con el móvil. También puedes conectarte al punto de acceso indicado sin contraseña. Si la página no se abre, entra en http://192.168.4.1/. Elige tu red Wi-Fi, introduce su contraseña y conéctate.',
        2: 'Inserta una SIM activa y espera la conexión móvil.',
        12: 'Reinicia el dispositivo para volver al lanzador.'},
 'pt-BR': {0: 'Ligue a alimentação e aguarde a inicialização.',
           1: 'Se aparecer um QR code de Wi-Fi, escaneie-o com o celular. Você também pode se conectar ao ponto de acesso exibido sem senha. Se a página não abrir, acesse http://192.168.4.1/. Escolha o Wi-Fi de casa, digite a senha e conecte-se.',
           2: 'Insira um SIM ativo e aguarde a conexão móvel.',
           12: 'Reinicie o dispositivo para voltar ao launcher.'},
 'ru': {0: 'Подключите питание и дождитесь запуска.',
        1: 'Если на экране есть QR-код Wi-Fi, отсканируйте его телефоном. Можно также подключиться к указанной точке доступа без пароля. Если страница настройки не открылась, перейдите на http://192.168.4.1/. Выберите домашнюю сеть Wi-Fi, введите пароль и подключитесь.',
        2: 'Вставьте активную SIM-карту и дождитесь мобильного подключения.',
        12: 'Перезагрузите устройство, чтобы вернуться в лаунчер.'}}

OFFLINE_STEP = {'en': 'Installed firmware remains usable offline.',
                'zh-CN': '离线仍可使用已安装固件。',
                'zh-TW': '離線仍可使用已安裝的韌體。',
                'ja': 'インストール済みのファームウェアはオフラインでも使用できます。',
                'ko': '설치된 펌웨어는 오프라인에서도 사용할 수 있습니다.',
                'de': 'Installierte Firmware bleibt offline verfügbar.',
                'fr': 'Les micrologiciels installés restent utilisables hors ligne.',
                'es': 'Los firmwares instalados se pueden usar sin conexión.',
                'pt-BR': 'Os firmwares instalados continuam disponíveis offline.',
                'ru': 'Установленные прошивки доступны без сети.'}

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
    params = {'key': key, 'previous': '@previous', 'next': '@next', 'back': back_label}
    if 'keyboard' in kind:
        params['back'] = '@delete'
    elif 'rotary' in kind:
        params['back'] = '@knob' if not touch else back_label
        if not controls.get('physical_column_gesture', True):
            params['back'] = '@knob'
    elif not touch and kind in ('adc-six-key', 'adc-three-key'):
        params['back'] = key
    elif not touch and kind == 'adc-keypad-and-button':
        params['back'] = '@back'
    dedicated_back = back >= 0 and back != action or 'keyboard' in kind
    binding = json.loads((ROOT / 'catalog/button-names.json').read_text())['boards'][variant]
    physical = binding['labels']
    params.update(fallback=physical.get('fallback', ''), reset=physical.get('reset', ''))
    for role, param in [('confirm', 'key'), ('back', 'back'), ('previous', 'previous'), ('next', 'next')]:
        if physical.get(role) and (not (param == 'back' and params[param] == '@knob')):
            params[param] = {'Delete': '@delete', 'Enter': '@enter', 'knob': '@knob'}.get(physical[role], physical[role])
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
            param = 'key' if role == 'confirm' else role
            if param in labels:
                labels[param] = label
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
            labels['key'] += f' / {BOOT_ALIAS[code]}'
        wifi_setup = port['network']['transport'] in ('wifi', 'esp-hosted-sdio')
        lines = [TEXT[code][i].format(**labels) for i in (0, 1 if wifi_setup else 2)]
        if wifi_setup:
            location = locale['System information' if mode == 'six' else 'XIAOKE']
            lines[1] = f"{location} → {locale['Change Wi-Fi']} · {lines[1]}"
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
        registration = COLUMNS[code][IDS.index('registration')][1]
        separator = '' if code in ('zh-CN', 'zh-TW', 'ja') else ' '
        lines.append(registration + separator + OFFLINE_STEP[code])
        lines.append(TEXT[code][12])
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
