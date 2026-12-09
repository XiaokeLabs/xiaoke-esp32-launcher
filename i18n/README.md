# Device i18n

[English](README.md) | [简体中文](README.zh-CN.md)

ESP firmware contains exactly one screen locale. The ten complete screen
locales are `en`, `zh-CN`, `ja`, `zh-TW`, `ko`, `de`, `fr`, `es`, `pt-BR`, and `ru`:

```bash
python scripts/build_board.py <exact-board> --language zh-CN
python scripts/build_board.py <exact-board> --language zh-CN --theme dark
```

Color displays default to light. Dark artifacts are under `themes/dark` in
the board and language output directory. Monochrome e-paper, OLED and
reflective LCD panels use a single `mono` profile at the default output path.
For direct CMake builds, `XIAOKE_UI_THEME` accepts `auto`, `light`, `dark` or
`mono` and defaults to `auto`. Run `python scripts/build_board.py --list-combinations`
to list the exact board, language and theme combinations.

Kconfig selects the same single compiled locale. CMake generates only that
locale into the build directory; it does not rewrite checked-in preview files.
English source keys remain lookup/fallback text. Selecting another locale at
runtime retains the compiled locale. Matching fonts are selected separately by
the same build locale. Marketplace text must remain covered beyond static UI
strings; a successful translation-table build alone does not prove font coverage.

Each locale has all `device` and `ui` translations. Optional `ui_compact` entries
provide natural, complete short alternatives for constrained pixel widths; their
keys are the same English lookup keys. Renderers should prefer the full text when
it fits and select a short alternative by measured width, without truncating words
or splitting a set of action buttons across pages.

Device text shares the reference Noto Sans SC basic Latin and numeral shapes.
Extended Latin and Cyrillic use Noto Sans, with regional Noto Sans CJK for
Chinese, Japanese and Korean. The font
keeps the selected script repertoire for dynamic app titles and descriptions.
Body text uses a 12 px line cell. Heading and control sizes follow the screen
and the role of the text. Builds with space for native atlases at the layout’s 12–32 px sizes use
the same source as the losslessly compressed body atlas used by 4 MB builds.
The released `font-profile.json` records coverage, sources, hashes and native
sizes. The provisioning portal has its own language choices.

The checked-in `main/i18n/i18n_strings.{h,c}` serve host tests and design previews:

```bash
./i18n/sync.sh
```

This host set defaults to all ten locales in the order listed above
(`I18N_DEVICE_LANGS` can select a supported subset, with English backup).
It does not select firmware language or add extra translated tables to a bin.
For an explicit single-locale generator invocation, use `--single-lang`:

```bash
python i18n/scripts/gen_device_i18n.py --locales i18n/locales \
  --out-dir /tmp/xiaoke-i18n-zh-CN --single-lang zh-CN
```
