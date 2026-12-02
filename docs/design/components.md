# Компоненты актуальных экранов

Общие компоненты сохранены в Figma с прежними ID и перенесены с v0.1-страницы на отдельную [Components-страницу](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=59-4414). Их удаление вместе со старыми экранами сломало бы редактируемые инстансы v0.2.

| Компонент | Node / источник | Контейнер |
|---|---|---|
| Control / Primary | [2:54](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-54) | `2:51` |
| Control / Button | [2:52](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-52) | `2:51` |
| Transport / Play | [2:60](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-60) | `2:51` |
| play_arrow_filled | [2:44](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-44) | `2:44` |
| Track / Header | [2:71](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-71) | `2:51` |
| Control / Small button | [2:56](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-56) | `2:51` |
| Control / Field | [2:58](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-58) | `2:51` |
| FX / Chain item | [2:68](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-68) | `2:51` |
| Audio / Clip | [2:82](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-82) | `2:51` |
| Studio / Timeline | [3:40](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=3-40) | `3:19` |
| MIDI / Pattern clip | [3:20](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=3-20) | `3:19` |
| Sequencer / Step on | [2:66](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-66) | `2:51` |
| Sequencer / Step off | [2:65](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-65) | `2:51` |
| MIDI / Note | [2:67](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-67) | `2:51` |
| Mixer / Compact channel | [3:568](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=3-568) | `3:19` |

Исходные контейнеры: [Controls](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=2-51) и [Timeline & editor](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=3-19). Компонент с внешним/не локальным parent (`2:44`) не удаляется и не переносится как локальный page frame.

Наличие старых вспомогательных определений в контейнере не делает их поведение актуальным. Для реализации выбирать компоненты, реально используемые экраном v0.2, и учитывать открытые задачи консистентности. Шрифты/цветовые переменные сохраняются; данная миграция не пересобирает design system.


Для команд Studio используются [Stop](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=82-27798), [Record](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=82-27801), [Undo](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=82-27804), [Redo](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=82-27808), [Tooltip](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=82-27812). Play сохраняет компонент Transport / Play. Новые глифы основаны на [Lucide](https://github.com/lucide-icons/lucide/tree/main/icons), [лицензия](https://github.com/lucide-icons/lucide/blob/main/LICENSE).
