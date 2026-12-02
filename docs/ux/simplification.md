# Предложение согласованной модели

Статус: **Proposal**, не утверждённый редизайн. Не переносить как принятое решение только потому, что документ находится в GitHub. Проверяемые примеры ниже ссылаются на текущие UI-кадры.

## 03 / Упрощённая модель интерфейса

MAX / STUDIO · CRITICAL REVIEW · 30.11.2026

Одна студия, общие команды, контекстные панели

Предложение для следующей версии. Этот проход фиксирует критику; существующие экраны не исправлялись.

1 / Постоянное рабочее пространство

Транспорт + таймлайн + список дорожек остаются на месте. Внизу — Editor/Mixer; справа — свойства выбранного объекта или Mia. Drums, piano roll, audio trim и FX — виды редактирования, а не отдельные разделы приложения.

2 / Одна команда — одно изменение

Record / Stop общие для Audio и MIDI. Bypass не меняет порядок; A/B не выключает эффект; kit не меняет MIDI-паттерн; выбор порта не создаёт трек. Любая копия кнопки вызывает ту же команду с теми же условиями доступности.

3 / Обязательные инварианты

Один project/session state. selectedTrackId / selectedClipId / cursor / range сохраняются при открытии панелей. AudioEngine settings отделены от Track input. Audio / MIDI / instrument output — разные свойства. Вся история Undo относится к реальным командам, а не к переходам между макетами.

4 / Состояния записи

Idle → Count-in → Recording → Stopped. Уточнение от 02.12.2026. В пустом проекте основное действие — Add track. Record становится доступной после подготовки дорожки. Stop завершает захват на armed track. Во время записи сохраняются безопасные monitoring/mix/view действия; смена проекта, engine/format/input или записываемого source контролируется отдельно.

5 / Формы без цепочек диалогов

Один Add track с Audio / Instrument и условными полями. Переиспользуемые selectors устройств/портов/звуков. Одна Export form: mix/stems, range, format, destination; изменение поля не сбрасывает другие поля. Native Windows Open/Save As для файлов.

6 / Обратная связь по важности

Clipping и отсутствие необязательной MIDI-клавиатуры — inline состояния. Импорт / сохранение / экспорт завершаются выделением объекта или уведомлением, без отдельной страницы успеха. Неопределённая длительность → stage/elapsed, а не выдуманный процент.

7 / Версии и работа с Мией

Track содержит clips; повторная аудиозапись сохраняет новый источник и замещает записанный интервал новым клипом на той же дорожке; обработка создаёт version выбранного take/диапазона. Использовать версию ≠ удалить source. Один «Обработать с Мией» с явным scope. MIDI временно рендерится автоматически; постоянный bounce-track — дополнительная команда.

8 / Асинхронность без потери контекста

Запрос Мии закреплён за source version и range. Во время обработки проект можно редактировать; поздний ответ сверяется с исходной ревизией. Закрытие панели не отменяет job. Отмена/ошибка сохраняют исходник и введённое задание.

9 / Консистентность контролов

Матрица команда × состояние × тип трека × focus. Явные Select / Field / Readonly / disabled / busy. Один vocabulary: Record, Stop, Take, Version, Clip, Track, Save, Export. Основные действия 13–14+ px как отправная точка проверки, комфортные hit areas; панели изменяемого размера.

10 / Что сохранить и что отложить

Сохранить: запись, независимые дорожки, монтаж, MIDI/drums, обратимые эффекты, mix/stems, локальный проект и исходники. В первой версии убрать только лишние шаги и дублирующие страницы. Полный облачный обмен Мией, тяжёлое AI-шумоподавление, VST-hosting и несколько аудиокарт одновременно — отдельные этапы с явным scope.


## Экраны для согласования

Экраны: [S_EDIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-5831) · [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) · [S_MIX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13247) · [S_MIA](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-15450) · [D_ADD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6068) · [D_AUDIOSET](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6890) · [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240) · [LAPTOP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181).
