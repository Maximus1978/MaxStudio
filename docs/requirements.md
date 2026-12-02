# Требования R01–R09

Пользовательская цель: гитара → отдельные партии → drums и bass → MIDI-клавиши → эффекты/панорама → работа с Мией → экспорт. Быстрый старт, сохранение исполнения и понятный интерфейс.

Требования извлечены из контракта в Figma. Ссылки обновлены на оставляемые экраны v0.2. Наличие кадра не означает реализованную или принятую функцию. Открытые UX-замечания не считаются устранёнными миграцией.

## R01 — Захват идеи

Spark, другая аудиокарта или микрофон: выбор устройства/канала/мониторинга, проверка уровня. Record пишет на подготовленную дорожку. После Stop записанный участок становится отдельным клипом, а неперекрытые части прежнего аудио остаются на своих местах. Исходные файлы сохраняются. См. [контракт C04](interaction-contract.md).

Экраны: [D_ADD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6068) · [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086) · [D_DEVICES](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6153) · [S_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4533) · [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795) · [S_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5028) · [D_SECOND_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29933) · [S_SECOND_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29825).

Связанный аудит: UX01, UX02, UX09–UX12, UX13, UX20 — [критический обзор](ux/critical-review.md).

## R02 — Монтаж и синхронизация

Move; trim слева и справа; split; fade; zoom; snap и свободное смещение. Undo/Redo возвращает состояние. Record latency/offset — отдельное свойство engine/захвата.

Экраны: [S_EDIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-5831) · [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) · [S_SPLIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-7237) · [S_FADE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-8043) · [S_IMPORTED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18988).

Связанный аудит: UX04, UX07, UX19, UX24 — [критический обзор](ux/critical-review.md).

## R03 — Барабаны

Выбор kit и pattern; шаг on/off; velocity; изменение рисунка при loop preview. Выбор kit не должен переписывать MIDI-рисунок.

Экраны: [D_DRUM_SETUP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17065) · [D_KITS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17123) · [S_DRUM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-8746) · [S_DRUM_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-9431) · [S_DRUM_PLAY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-10116).

Связанный аудит: UX08, UX12, UX17 — [критический обзор](ux/critical-review.md).

## R04 — Бас и MIDI

Рисование/перемещение нот, длина, velocity, quantize, выбор инструмента, импорт MIDI и запись с клавиатуры. MIDI-контроллер необязателен для рисования. Для Drums и Keys повторный проход добавляет ноты по умолчанию. Режим замены диапазона выбирается перед записью. См. [C05](interaction-contract.md).

Экраны: [D_BASS_SETUP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17136) · [D_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17181) · [S_BASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-10801) · [S_BASS_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-11421) · [S_MIDI_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-12041) · [S_KEYS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-12627) · [D_IMPORT_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17242).

Связанный аудит: UX02–UX04, UX08, UX12 — [критический обзор](ux/critical-review.md).

## R05 — Эффекты

Цепочка на выбранной дорожке: bypass, порядок, A/B и параметры. Эффекты не перезаписывают source. Аппаратно записанный эффект нельзя обещать удалить для получения чистого сигнала.

Экраны: [D_FX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17263) · [S_FX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-14587) · [S_FX_BYPASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-15202) · [S_EQ](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-21580) · [S_COMP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-22181) · [S_DELAY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-22782) · [S_FX_REMOVED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-23383).

Связанный аудит: UX04, UX06, UX12, UX15 — [критический обзор](ux/critical-review.md).

## R06 — Сведение

Volume, pan, mute/solo и master peak. Заголовки дорожек, inspector и Mixer используют одинаковые значения.

Экраны: [S_MIX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13247) · [S_MIX_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13917).

Связанный аудит: UX04, UX19 — [критический обзор](ux/critical-review.md).

## R07 — Работа с Мией

В v1 входит локальная основа проекта и версий. Пользовательский сценарий ниже относится к следующему выпуску. [План разработки](development-plan.md)

Выбранное аудио, точный range/start, tempo и задание; возврат отдельной версии в тот же диапазон, сравнение/применение/сохранение исходника. Реальный канал обмена требует самостоятельной реализации.

Экраны: [S_MIA](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-15450) · [S_MIA_UPLOAD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-16042) · [S_MIA_PROCESS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-16629) · [S_MIA_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-17216) · [S_MIA_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18400) · [S_MIA_LOOP_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25644) · [S_MIA_VOICE_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-26025) · [S_MIA_SYNTH_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-26406).

Связанный аудит: UX04, UX12, UX16–UX17, UX19 — [критический обзор](ux/critical-review.md).

## R08 — Проект и экспорт

Editable project сохраняет исходники, монтаж/MIDI/FX/mix, autosave и recovery. Mix или отдельные дорожки, выбранный диапазон/формат, процесс/отмена/успех/ошибка. Никакой автоматической публикации.

Экраны: [D_PROJECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26040) · [D_SAVE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26106) · [D_RECOVER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26151) · [D_IMPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26186) · [S_IMPORTED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18988) · [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240) · [D_STEMS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26269) · [D_EXPORT_ERROR](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26475).

Связанный аудит: UX05, UX07, UX14, UX18 — [критический обзор](ux/critical-review.md).

## R09 — Качество взаимодействия

Сохранить авторское исполнение; предсказуемые команды, обратимость и честная обратная связь. Предотвращение потери данных, focus/keyboard и работа на реальных размерах Windows-окна.

Экраны: [S_EMPTY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4463) · [D_DISCONNECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6985) · [D_PERMISSION](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6934) · [D_NO_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17230) · [D_SAVE_ERROR](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26487) · [LAPTOP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181).

Связанный аудит: Все UX01–UX24; особенно UX10, UX20–UX24 — [критический обзор](ux/critical-review.md).
