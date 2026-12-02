# Критический аудит v0.2

Дата исходного аудита: 30 ноября 2026. Перенесён 1 декабря 2026. **24 замечания: 8 P0, 12 P1, 4 P2**. Ничего из перечисленного не закрыто переносом документации.

P0 — разрыв сценария/спецификации; P1 — смысл, доверие и лишние шаги; P2 — эффективность/доступность. Это эвристическая оценка макета, не тест готового приложения. Отсутствие звука в Figma допустимо; подмена объекта после команды — дефект прототипа и слабое место спецификации.

## UX01 — Пустой проект допускает действия над несуществующим аудио

**UX01 · P0 · модель данных**

[S_EMPTY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4463)

Факт: Record ведёт в [S_COUNT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4670); Trim, Split, Undo, Mia и Export доступны без дорожки или клипа. Переходы показывают готовый чужой проект.

Обновление 02.12.2026. В пустом проекте v0.2 основное действие — Add track. Record, Export, Undo и Redo выключены, монтаж и Mia скрыты. После подготовки дорожки доступна запись. Условия доступности для рабочего приложения заданы в [C02 и C11](../interaction-contract.md).

## UX02 — Один Record / Stop даёт разные результаты

**UX02 · P0 · контекст записи**

[S_BASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-10801) · [S_MIDI_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-12041) · [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795)

Факт: Верхний Record на басе → гитарный count-in. В MIDI-записи верхний Stop → аудиодубль, нижний Stop → MIDI-ноты. Recording… в аудиозаписи возвращает к count-in.

Решение: Один контрол транспорта, одна команда на все входы. Idle → counting → recording → stop; тип результата определяется armed track.

Проверка 02.12.2026. На кадре S_MIDI_REC оба Stop теперь ведут к одному результату с MIDI-нотами. Метка Recording… в транспорте пяти кадров активной записи больше не запускает повторный отсчёт. UX02 остаётся открытым до проверки маршрутов Record и Stop для всех типов дорожек.

## UX03 — Изменение нот Keys превращает их в Bass

**UX03 · P0 · объект редактирования**

[S_KEYS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-12627) → [S_BASS_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-11421)

Факт: Quantize, Draw note, изменение нот, импорт и запись MIDI ведут к басовым кадрам. Выбор Electric piano не сохраняется по этому маршруту.

Решение: Редактор piano roll параметризуется trackId/clipId/instrumentId. Команды меняют ноты выбранного клипа и не выбирают другой инструмент.

## UX04 — Trim/Mixer/FX/версии переключают источник

**UX04 · P0 · выбранный объект**

[S_MIC_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5733) · [S_SECOND_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29825) · [S_FX_DRUMS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-15817)

Факт: Trim clip у Voice ведёт к Acoustic; общие Mixer/FX/Take dialogs показывают данные другого примера. Bypass на Drums открывает Acoustic guitar.

Решение: Сохранить проект, дорожку, клип, курсор и диапазон во всех панелях. В компонентах показывать данные текущего объекта; разные демонстрационные песни не подменяют друг друга.

## UX05 — Настройки экспорта теряют независимые параметры

**UX05 · P0 · сохранение выбора**

[D_EXPORT_16](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26315) → [D_RANGE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26337) → [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240)

Факт: После WAV 16 bit выбор Entire song возвращает WAV 24 bit. После переключения range/type отдельные макеты восстанавливают значения по умолчанию.

Решение: Один ExportSettings: type, trackIds, range, format, bitDepth, sampleRate, destination. Смена одного поля сохраняет остальные, кроме явно несовместимых сочетаний.

## UX06 — Bypass, A/B и reorder слиты в одно изменение

**UX06 · P0 · предсказуемость**

[S_FX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-14587) · [S_FX_DRUMS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-15817) → [S_FX_BYPASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-15202)

Факт: Bypass и A/B ведут к кадру, где одновременно выключен Reverb и переставлена цепочка. Это разные операции с разным слышимым результатом.

Решение: Bypass меняет enabled. A/B сравнивает два набора параметров. Drag меняет порядок. У каждой операции собственный шаг Undo.

## UX07 — Импорт в такт 5 нарисован у начала аранжировки

**UX07 · P0 · временная модель**

[D_IMPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26186) → [S_IMPORTED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18988)

Факт: Форма и подтверждение говорят start 005:01; пятый клип визуально начинается там же, где первая гитара — у такта 1.

Решение: Единое преобразование time ↔ pixels для всех дорожек и ruler. После импорта выделить клип и прокрутить к нему; показать фактический диапазон.

## UX08 — Разные варианты выбора показывают один результат

**UX08 · P0 · выбор порта**

[D_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17181) · [D_OUTPUT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6918) · [D_KITS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17123)

Факт: USB keyboard и None возвращают одну форму с USB keyboard. Два output выбора возвращают одинаковое значение. Kit selection также меняет рисунок паттерна.

Решение: Порт, аудиовыход, kit и pattern — независимые значения. Дать selected marker и обновлять только выбранный параметр.

## UX09 — Стереосинтезатор подписан Mono

**UX09 · P1 · типы источников**

[D_AUDIO_INTERFACE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6174) → [S_SYNTH_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6204)

Факт: Вход Inputs 1–2 stereo одновременно сопровождается кнопкой Mono. В MIDI-панелях Mono выглядит как настройка того же типа, хотя MIDI-канал и аудиоканалы различаются.

Решение: Развести capture channels, MIDI channel и instrument output. Показывать только применимые свойства и реальные возможности устройства.

## UX10 — 38% у записи без известной длительности

**UX10 · P1 · ложный статус**

[S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795) · [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086)

Факт: Запись не имеет заданного конца, но показан progress 38%. Уровень −12 dB дополнен 62% без понятной шкалы.

Решение: Для записи: elapsed time, REC, растущая waveform и input meter dBFS с peak hold. Процент — только у измеримой конечной задачи; неопределённая обработка показывает стадию.

## UX11 — Проверка существующего входа создаёт новую дорожку

**UX11 · P1 · вход vs создание**

[S_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4533) → Check input / Input / Monitor off → [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086)

Факт: Изменение входа или мониторинга открывает New audio track с Create & arm. Общие Audio settings тоже используют selector, возвращающий к созданию.

Решение: Один переиспользуемый selector с явным назначением. Audio settings меняет engine; Track input меняет текущую дорожку; Add track только создаёт новую.

## UX12 — До записи уже существуют Original recording и обработка

**UX12 · P1 · неизвестное состояние**

[S_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4533) · [S_SYNTH_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6204) · [S_BASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-10801)

Факт: При пустом аудиоклипе доступны Original recording, Takes и Send to Mia. В MIDI-инспектор скопированы обещания об аудиоисточнике и шумоподавление.

Решение: Показывать takes/versions только при наличии данных. Разные схемы инспектора Audio/MIDI. Новая дорожка по умолчанию без скрытой обработки.

## UX13 — Создание второго трека оформлено другим мастером

**UX13 · P1 · лишний уровень**

[D_ADD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6068) / [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086) ↔ [D_SECOND_ADD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29920) / [D_SECOND_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29933)

Факт: Первый и второй аудиотрек создаются разными формами с разными полями и объяснениями, хотя операция одна.

Решение: Один Add track. Имя, вход и мониторинг предлагаются из контекста; число существующих дорожек не меняет процедуру.

## UX14 — Экспорт требует отдельного сохранения после готовности

**UX14 · P1 · трение**

[D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240) → [D_EXPORTING](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26374) → [D_EXPORT_DONE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26415) → [D_FILE_SAVED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26451)

Факт: Для настольного приложения смешаны Export, Save WAV и download. После рендера пользователь проходит ещё два подтверждения.

Решение: Выбрать путь через Windows Save As до рендера. Один фоновый job. После успеха — неблокирующее уведомление «Показать в папке»; только ошибка требует решения.

## UX15 — Remove FX и Cancel Mia требуют подтверждений без ясной необходимости

**UX15 · P1 · лишние подтверждения**

[D_REMOVE_FX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17282) · [D_MIA_CANCEL](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-24608)

Факт: Удаление обратимого эффекта подтверждается отдельным диалогом. Отмена запроса тоже подтверждается, хотя исходник сохраняется.

Решение: Удалять FX сразу с Undo. Отменять запрос явной кнопкой; предупреждать только о реальном необратимом последствии или подтверждённой стоимости.

## UX16 — Принять или отвергнуть drums показывает один исход

**UX16 · P1 · фоновые задачи**

[S_MIA_DRUMS_DONE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-25340) → [S_RENDERED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-19696)

Факт: Use new drum take и Keep rendered original ведут к одному состоянию. Текст обещает сравнение без отдельных применённых и отклонённых результатов.

Решение: Различать returnedVersion, activeVersion и sourceVersion. Acceptance меняет только activeVersion; reject сохраняет исходную. Закрытие панели не равно отмене job.

## UX17 — MIDI нужно вручную рендерить и создавать ещё одну дорожку ради Мии

**UX17 · P1 · лишняя ручная работа**

[D_RENDER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17310) → [S_RENDERED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-19696) → [D_MIA_RENDER_SCOPE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-24618)

Факт: Пользователь выполняет технический промежуточный шаг и получает дополнительную аудиодорожку, даже если нужна лишь обработанная версия.

Решение: Автоматически подготовить временный audio render перед отправкой. MIDI сохранить. Создание постоянного bounce-track оставить отдельной расширенной командой.

## UX18 — Autosave, Saved locally и Save project as не образуют ясную модель

**UX18 · P1 · статус сохранения**

[S_EMPTY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4463) · [D_PROJECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26040) · [D_UNSAVED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26092) · [D_SAVE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26106)

Факт: Пустой проект имеет Autosave on и Not saved yet; New всегда открывает unsaved prompt; Save и Save as смешаны. Project name и File name дублируют ввод.

Решение: Различать сохранённый черновик, именованный проект, изменения и ошибку сохранения. Native Save/Save As; один обязательный ввод имени; prompt только при риске потери работы.

## UX19 — Несколько Record/Stop/Undo/Mia/FX без общей семантики

**UX19 · P1 · перегрузка и дублирование**

Studio toolbar · нижний Editor · Inspector · Mia

Факт: Дублирование иногда полезно, но сейчас действия имеют разные названия, назначение и точки возврата. После выбора клипа инсайды доступны в трёх местах.

Решение: Один command registry и единое условие enabled. Оставлять дубли только как удобные входы в одну команду. Подписывать область действия: клип/выделение/дорожка.

## UX20 — Count-in и Recording сохраняют действия, меняющие контекст

**UX20 · P1 · опасные команды во время записи**

[S_COUNT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4670) · [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795) · [S_MIDI_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-12041)

Факт: Во время захвата доступны Project/New, замена input, montage, Undo и отправка отсутствующего завершённого take.

Решение: Явная матрица доступности по состоянию. Сохранять безопасные monitoring/mix/view команды; менять engine, проект или записываемый source только через контролируемую остановку.

## UX21 — Readonly, dropdown и ввод выглядят одинаково

**UX21 · P2 · affordance**

[D_AUDIOSET](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6890) · [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086) · [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240)

Факт: Формат, имя, выбранный device и range оформлены одинаковыми прямоугольными полями. Не видно, что раскрывается, что редактируется и что только читается.

Решение: Разные состояния Field / Select / Readonly. Chevron у раскрытия, focus/caret у ввода, units и disabled reason; применять одинаково во всех формах.

## UX22 — Объяснения занимают рабочую область вместо предметных контролов

**UX22 · P2 · плотность информации**

[S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) · [S_IMPORTED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18988) · Inspector

Факт: Повторяются source preserved, selected track stays in focus и autosave. Audio editor отводит большой блок под вторую waveform; на импорте остаётся tutorial-подтверждение.

Решение: Одна краткая индикация source/version. Подсказки — по запросу/первому использованию. Прямой trim/fade на таймлайне, детальный Editor по необходимости; выделение импортированного клипа вместо отдельного экрана успеха.

## UX23 — Обычные условия оформлены как отдельные ошибки

**UX23 · P2 · обратимость/ошибки**

[D_NO_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17230) · [D_CLIP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6967) · [S_COUNT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4670)

Факт: Отсутствие MIDI не мешает рисованию, clipping не требует модального прерывания, а count-in занимает целую рабочую панель.

Решение: None MIDI — нормальная настройка. Clipping — inline warning с peak hold и инструкцией про input gain. Count-in — заметная индикация транспорта, без отдельной страницы.

## UX24 — Один 1280×800 кадр не доказывает работу на ноутбуках

**UX24 · P2 · масштабирование и доступность**

[LAPTOP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181) · UI_STATES · все экраны

Факт: Много текста 11–13px и компактных M/S/R. При 150% scaling у 1920×1080 логически остаётся 1280×720 до вычета панели задач/рамки. Numeric trim/focus/live status не продемонстрированы в основном сценарии.

Решение: Проверять реальные client sizes, 100/125/150/200%, keyboard-only и UI Automation. Увеличить основные labels, hit areas и resizable panels. Измеренный muted/panel contrast ≈7.28:1 — оснований объявлять всю тему неконтрастной нет.


## Основание оценки

NN/g: видимость состояния, соответствие предметной области, контроль пользователя, консистентность, предотвращение ошибок, минимализм и восстановление. Нижеописанные оценки — выводы по этому макету, а не результаты usability testing.

[NN/g: 10 usability heuristics](https://www.nngroup.com/articles/ten-usability-heuristics/).
