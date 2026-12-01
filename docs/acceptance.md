# Покрытие требований и критерии приёмки

Статус: **визуальное покрытие**, все проверки реализации ещё предстоят. Обозначения старых документационных досок STATES/UI_STATES теперь означают разделы репозитория: [состояния](states.md), [доступность](accessibility.md).

## COVERAGE / Требование → новые экраны → проверка

MAX / STUDIO · v0.2 DRAFT · 30.11.2026

Требование → новые экраны → проверка

Визуальное покрытие расширено. Статус всех решений — Draft; реализация и приёмка не подтверждены.

R01 · Захват

[S_EMPTY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4463) → [S_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5028) → [S_SECOND_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29825)

Устройства, active record, stop, новый дубль; вторая гитара поверх первой; mic / stereo варианты.

Проверить реальный захват, поддерживаемые форматы, задержку и сохранность partial take.

Draft

R02 · Монтаж

[S_EDIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-5831) / [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) / [S_SPLIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-7237) / [S_FADE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-8043)

Выбор клипа, два края trim, split, move, fade; до/после и Undo/Redo.

Проверить точность границ, snap/free move и сохранение edit history в коде.

Draft

R03 · Барабаны

[D_DRUM_SETUP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17065) / [S_DRUM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-8746) / [S_DRUM_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-9431)

Создание, kit, шаги, velocity / variation / preview, видимое изменение паттерна.

Проверить проигрывание сетки и синхронизацию MIDI с таймлайном.

Draft

R04 · MIDI

[D_BASS_SETUP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17136) / [D_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17181) / [S_BASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-10801) / [S_MIDI_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-12041)

Выбор звука/порта, отсутствие устройства, рисование/редактирование нот, запись, импорт MIDI, Keys.

Проверить MIDI permission, hot-plug, фактический синтез, quantize и note-off.

Draft

R05 · Эффекты

[D_FX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17263) / [S_FX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-14587) / [S_EQ](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-21580) / [S_COMP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-22181) / [S_DELAY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-22782)

Выбор, параметры, bypass, A/B, порядок, remove и Undo; контекст Drums/Bass.

Проверить DSP, восстановление цепочки и неизменность исходного файла.

Draft

R06 · Сведение

[S_MIX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13247) / [S_MIX_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13917)

Отдельная панель Mixer; уровни, pan, M/S, selected channel и master peak.

Проверить общий источник значений, headroom и синхронизацию со всеми контролами.

Draft

R07 · Мия

S_MIA_* / LOOP_* / VOICE_* / SYNTH_*

Scope, инструкция, статусы, A/B, новый дубль/оригинал, отмена/error/retry, MIDI render.

Интеграция и канал обмена не реализованы. Проверить сохранение позиции/диапазона/версии.

Draft

R08 · Проект / экспорт

[D_PROJECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26040) / [D_SAVE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26106) / [D_RECOVER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26151) / [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240)

New/Open/Save as/unsaved/recovery; import; mix/stems/range/format/progress/success/error.

Проверить реальные файлы, atomic save, recovery, export render и download.

Draft

R09 · UX-состояния

STATES / UI_STATES / [LAPTOP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181)

Пусто, готовность, loading, disabled, focus, ошибки/повтор; компактный экран и правила клавиатуры.

Нужны пользовательский проход, tab order, screen reader и проверка реального 1280×800.

Draft

Критерий рабочего среза

Две гитары под метроном → совместить клипы → drums + bass → сведение / обратимые FX → сохранить → открыть → экспортировать. Отдельно: одна дорожка Мие и новый дубль на той же позиции.


## Первый технический gate

- Чистая Windows-машина: установить приложение без dev tools.
- Записать 20 минут без разрывов; записать вторую гитару поверх первой.
- Измерить и корректно обработать record offset; сохранить, закрыть и открыть проект.
- Экспортировать микс и проверить согласованность воспроизведения/экспорта.
- Повторить со Spark, встроенным аудио и USB-микрофоном; отключить устройство и проверить partial take/recovery.
- Проверить стандартного пользователя, 44.1/48 kHz, разные DPI, пути с пробелами/кириллицей, отсутствие сети и нехватку места.

Экраны: [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795) · [S_SECOND_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29825) · [D_DISCONNECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6985) · [D_RECOVER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26151) · [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240) · [LAPTOP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181).
