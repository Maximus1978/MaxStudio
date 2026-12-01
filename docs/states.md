# Состояния ошибок и возврата

Каталог исходных состояний v0.2. В работающем продукте ошибка возникает по событию, а не по служебной кнопке прототипа. Выбор модального/inline представления должен учитывать открытый UX-аудит.

## STATES / Состояния ошибок и безопасного возврата

MAX / STUDIO · v0.2 DRAFT · 30.11.2026

Состояния ошибок и безопасного возврата

Ссылки открывают реальные макеты диалогов. Эти состояния не оформляются как отдельные кнопки в рабочем интерфейсе.

Audio access blocked

Разрешение недоступно → инструкция → retry; проект сохраняется.

No input signal

Устройство есть, сигнала нет → проверить кабель / канал → новый input check.

Input clipping

Показать перегрузку и источник gain; не обещать восстановление clipped audio.

Device disconnected

Остановить capture → partial take → reconnect / другой вход.

No MIDI input

Не блокировать рисование нот. Подключить / обновить список.

Import failed

Новый клип не создаётся; выбрать другой файл.

Save failed

Сессия остаётся открытой; другой location и retry.

Recovery available

Различать сохранённый файл и более новый snapshot.

Mia failed

Source/scope/instruction retained; retry / вернуться к заданию.

Cancel Mia request

Отмена не заменяет клип. Можно продолжить ждать.

Export failed

Нет сообщения success; settings / retry.

Состояния процесса

Count-in → capture; import progress → clip; upload → processing → result; render → ready → saved. У каждого процесса показана отмена или возврат с сохранением source.

На старт сценариев

