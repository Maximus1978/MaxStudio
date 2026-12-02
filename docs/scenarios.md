# Сценарии v0.2

Все коды экранов ниже ведут на сохранённые узлы Figma. Это контрольные сценарии со статическими данными, не доказательство правильной динамической модели. См. аудит для известных разрывов.

## FLOW_MAP / Маршруты и точки возврата

MAX / STUDIO · v0.2 DRAFT · 30.11.2026

Маршруты и точки возврата

F01 · Запись

1. [S_EMPTY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4463)

2. [D_ADD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6068)

3. [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086)

4. [S_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4533)

5. [S_COUNT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4670)

6. [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795)

7. [S_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5028)

Ветки: USB microphone / stereo interface; нет доступа, тишина, перегрузка, отключение.

F02 · Drums

1. [D_INSTRUMENT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17047)

2. [D_DRUM_SETUP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17065)

3. [S_DRUM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-8746)

4. [S_DRUM_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-9431)

5. [S_DRUM_PLAY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-10116)

Выбор набора → шаги on/off → velocity / variation → loop preview; паттерн остаётся MIDI.

F03 · MIDI

1. [D_BASS_SETUP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17136)

2. [D_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17181)

3. [S_BASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-10801)

4. [S_MIDI_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-12041)

5. [S_BASS_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-11421)

Нет клавиатуры → рисовать ноты; импорт .mid; Keys; перемещение, длина, quantize.

F04 · Монтаж / Mixer

1. [S_EDIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-5831)

2. [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534)

3. [S_SPLIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-7237)

4. [S_FADE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-8043)

5. [S_MIX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13247)

6. [S_MIX_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13917)

7. [S_FX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-14587)

Undo / Redo; панорама и уровни; bypass / A–B / reorder / remove; отдельные EQ, Compressor, Delay.

F05 · Проект

1. [D_PROJECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26040)

2. [D_OPEN](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26061)

3. [D_UNSAVED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26092)

4. [D_SAVE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26106)

5. [D_RECOVER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26151)

6. [S_RECOVERED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-20396)

7. [S_SAVED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-20987)

Импорт аудио → прогресс → новая дорожка. Ошибка не изменяет аранжировку.

F06 · Мия

1. [S_MIA](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-15450)

2. [S_MIA_UPLOAD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-16042)

3. [S_MIA_PROCESS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-16629)

4. [S_MIA_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-17216)

5. [S_MIA_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18400)

Диапазон и задание → запрос → A/B → выбор активной версии; отказ / отмена / ошибка / повтор. MIDI сначала render.

F07 · Экспорт

1. [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240)

2. [D_RANGE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26337)

3. [D_EXPORTING](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26374)

4. [D_EXPORT_DONE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26415)

5. [D_FILE_SAVED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26451)

Отдельная ветка stems и loop; WAV 16/24; отмена / ошибка / retry. Проект сохраняется отдельно.


## Уточнённые варианты

### Вторая гитара

[S_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5028) → [D_SECOND_ADD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29920) → [D_SECOND_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29933) → [S_SECOND_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29562) → [S_SECOND_COUNT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29653) → [S_SECOND_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29736) → [S_SECOND_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29825)

### Микрофон

[D_AUDIO_MIC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6121) → [S_MIC_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5374) → [S_MIC_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5506) → [S_MIC_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5733)

### Hardware synth audio

[D_AUDIO_INTERFACE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6174) → [S_SYNTH_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6204) → [S_SYNTH_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6333) → [S_SYNTH_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6560)

### Mia loop

[D_MIA_RANGE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-23984) → [S_MIA_RANGE_SELECTED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-24005) → [S_MIA_LOOP_UPLOAD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25390) → [S_MIA_LOOP_PROCESS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25453) → [S_MIA_LOOP_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25516) → [S_MIA_LOOP_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25644)

### Mia voice

[S_MIA_VOICE_PREP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25706) → [S_MIA_VOICE_UPLOAD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25771) → [S_MIA_VOICE_PROCESS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25834) → [S_MIA_VOICE_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-25897) → [S_MIA_VOICE_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-26025)

### Mia synth

[S_MIA_SYNTH_PREP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-26087) → [S_MIA_SYNTH_UPLOAD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-26152) → [S_MIA_SYNTH_PROCESS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-26215) → [S_MIA_SYNTH_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-26278) → [S_MIA_SYNTH_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=35-26406)

## Историческое v0.2 описание навигации

MAX / STUDIO · v0.2 DRAFT · 30.11.2026

Артефакты и карта сценариев

Новые экраны — предложение v0.2. Исходные семь экранов и аудит v0.1 сохранены. Наличие кадра и прототипной связи не означает реализацию аудиодвижка или работы с файлами.

Карта переходов

Покрытие R01–R09

Контракты взаимодействий

Состояния и ошибки

Проект / обмен / экспорт

Клавиатура и компоненты

Ноутбук 1280 × 800

Начать сценарий

Как проверять прототип

Scenarios возвращает на старт. Клик по progress в процессе импорта, передачи Мие или экспорта показывает следующий снимок состояния. Клик по краю клипа, ноте или контролу показывает заранее нарисованный результат жеста; звук не воспроизводится.

Что изменено в модели

Add track выбирает Audio или Instrument. Record начинает захват на подготовленной дорожке. Импорт — отдельное действие. Нижняя панель Editor / Mixer следует за выбранной дорожкой и клипом. Модальные окна закрываются с возвратом в исходный контекст; ошибки сохраняют уже сделанную работу.

Ограничение текущего прототипа

Это набор связанных контрольных сценариев с фиксированными данными. Он показывает требуемые состояния и артефакты; произвольные комбинации дорожек, устройств, диапазонов и форматов должны работать динамически в реализации. Аудиопроцессинг, разрешения ОС/браузера, скачивание и сохранение здесь не выполняются.
