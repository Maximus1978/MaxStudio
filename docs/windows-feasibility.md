# Выполнимость Windows-приложения

Статус: **technical assessment / proposal**, а не выбор стека или подтверждённая сборка. Технологии, лицензии, поддерживаемые ОС/архитектуры и производительность нужно подтвердить техническим проходом. Сведения перенесены из оценки 30.11.2026 и не объявляются заново проверенными на дату миграции.

## 04 / Windows feasibility и план доказательства

MAX / STUDIO · CRITICAL REVIEW · 30.11.2026

Проект выполним. «Любой Windows ПК» требует границ.

Это оценка архитектуры, а не подтверждение работоспособной сборки. Установка, совместимость драйвера и малая задержка — три разных критерия.

Целевая поддержка

Макс утвердил четыре целевые конфигурации. Поддержка подтверждается отдельной проверкой на каждой платформе.

| Платформа | Сборка | Установка | Запись и воспроизведение |
|---|---|---|---|
| Windows 11 x64 | Нативный MSI готов | Установлен, запущен и удалён без повышения прав, 23H2 | Plantronics, 1,500 с, WASAPI; прослушивание и Spark ожидаются |
| Windows 10 x64 | Нативный x64 MSI готов | Ожидается | Ожидается |
| Windows 11 ARM64 | Нативный ARM64 MSI готов | Установка, запуск и удаление прошли на 26200 ARM64 в CI | Аппаратная проверка ожидается |
| Windows 10 ARM64 | Нативный ARM64 MSI готов | Ожидается | Ожидается |

[Отчёт этапа 01, контрольные суммы и шаги для каждой конфигурации](reports/01.md). [Стек и условия распространения установочной пробы](architecture-01.md).

Установка

Обычный setup.exe / MSI с приложением, runtime-зависимостями, шрифтами и звуками; пользователю не нужны инструменты разработки. По возможности per-user install. Если выбран Tauri, проверить и поставить WebView2, включая offline-сценарий. Драйвер интерфейса и ограничения управляемого ПК находятся вне контроля установщика приложения.

Аудио

Нативный engine + Windows Audio/WASAPI как общий путь, ASIO как доступный вариант для конкретных интерфейсов. Возможность малых буферов зависит от драйвера. Direct monitoring помогает гитаре; отзывчивость виртуальных инструментов требует отдельного измерения. Разные физические устройства могут иметь разные часы и задержки.

Практический стек

Первым кандидатом для технической проверки считаю C++ + JUCE + Tracktion Engine. JUCE имеет Windows audio/MIDI backends; Tracktion предоставляет готовые части DAW, включая edit playback/rendering/undo. Это уменьшает объём собственного engine-кода, но не заменяет продуктовую разработку и проверку лицензий.

Альтернативы

Tauri + React + native Rust/C++ engine удобен для реализации текущего визуального языка, но требует больше собственного аудиокода и связующего слоя. Упаковка Web Audio приложения сама по себе не решает нативный driver access, callback timing, долгую запись, recovery и стабильную работу на разном оборудовании.

Граница real-time

Аудио-callback не ждёт сеть, дисковые операции, UI или блокировки. Захват/воспроизведение используют общий clock и известную latency compensation. Файлы пишутся потоком; UI получает облегчённые waveform/level данные; render/export и AI выполняются вне real-time.

Мия и расходы

Первый выпуск проверяет локальную модель исходников, клипов, диапазонов и версий. Пользовательский и сетевой обмен относятся к следующему выпуску.

Что реально сложнее всего

Стабильный overdub и offsets; hot-plug/sleep/device busy; сохранение частичной записи при сбое; изменение sample rate; одинаковый playback/export; управление MIDI notes/voices; лицензии engine, ASIO-компонентов и samples. Локальные EQ/gain/pan/fade/простые инструменты реализуемы без облака.

Первый технический gate — до нового дизайн-прохода

На чистой Windows-машине установить сборку без dev tools → записать 20 минут без разрывов → записать вторую гитару под первую → измерить offset → сохранить/закрыть/открыть → экспортировать и сравнить. Повторить со Spark, встроенным аудио и USB-микрофоном; отключить устройство и проверить partial take/recovery.

Дальнейшая матрица проверок

WASAPI shared / поддерживаемый ASIO; 44.1/48 kHz; один интерфейс и разные input/output; стандартный пользователь; отсутствие интернета; пути с кириллицей/пробелами; нехватка места; sleep/wake; DPI 100/125/150/200%; отдельные испытания Windows 10 ARM64 и Windows 11 ARM64.

Рекомендованная последовательность

1. Устранить P0 в модели команд и контекста. 2. Доказать двухдорожечную запись и сохранность данных на Windows. 3. Реализовать единую Studio и основные MIDI/drum/FX/export сценарии. 4. Добавить автоматизированный обмен Мией. Срок и стоимость надёжно оценивать после первого gate.

Microsoft · low latency audio

JUCE · Windows devices

Tracktion · engine features

Tauri · Windows installer

Microsoft · WebView2

Microsoft · ARM drivers

OpenAI · billing

JUCE · licence choices

Tracktion · licence

### Ссылки источника

- [Microsoft · low latency audio](https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/low-latency-audio)
- [JUCE · Windows devices](https://docs.juce.com/master/juce__audio__devices_8h.html)
- [Tracktion · engine features](https://github.com/Tracktion/tracktion_engine/blob/develop/FEATURES.md)
- [Tauri · Windows installer](https://tauri.app/distribute/windows-installer/)
- [Microsoft · WebView2](https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution)
- [Microsoft · ARM drivers](https://learn.microsoft.com/en-us/windows/arm/faq)
- [OpenAI · billing](https://help.openai.com/en/articles/9039756-managing-billing-for-chatgpt-and-the-api-platform)
- [JUCE · licence choices](https://juce.com/get-juce/)
- [Tracktion · licence](https://github.com/Tracktion/tracktion_engine)


## Связанные UI-сценарии

Экраны: [D_AUDIOSET](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6890) · [D_DEVICES](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6153) · [D_AUDIO_INTERFACE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6174) · [D_PERMISSION](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6934) · [D_DISCONNECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6985) · [S_SECOND_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=36-29825) · [D_SAVE_ERROR](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26487) · [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240) · [LAPTOP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181).
