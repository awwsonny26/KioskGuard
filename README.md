# KioskGuard

KioskGuard стежить за підходом до інформаційного термінала, ударом, стійким нахилом і зміною освітлення всередині корпусу. На Nucleo-C031C6 активний об’єкт Case обробляє входи PIR, MPU6050 та АЦП. Journal веде журнал у двох останніх сторінках внутрішньої Flash. Wire приймає команди і передає події через USART2.

## Збирання й перевірка

Після клонування гілки виконайте `git submodule update --init firmware/Middlewares/qpc`. У корені проєкту виконайте `make build` для ARM-образу та `make test` для компонентних перевірок. Збирання використовує образ Docker `kioskguard-build:lab2`. Звичайна конфігурація в `wokwi.toml` відкриває `firmware/build-lab5/firmware.elf` та `firmware-wokwi.hex` з того самого каталогу. Розмітку Flash задає `firmware/Active/kiosk.ld`.

Ядро FreeRTOS V11.1.0 працює з частотою тіку 1 кГц. QP/C v8.1.6, ревізія `1a078e8ff21e36ab7c3a2b98a09e43712f18ec9e`, міститься у `firmware/Middlewares/qpc`. Вихідні файли QP/C мають ліцензію GPL-3.0-or-later або комерційну ліцензію Quantum Leaps. Для досліду з частотою 200 Гц виконайте `make build TICK_HZ=200 BUILD_DIR=build-qp200`.

## Демонстрація

Відкрийте цей каталог у VS Code і запустіть Wokwi. Через UART 115200 8N1 надішліть `service on`, `probe`, `fault on`, `fault off`, `service off`. Для стану сховища доступні `audit status`, `audit save`, `audit retry` й `export`. Команди `TASKS`, `STACK` та `QSTAT` повертають знімки задач, резервів стеків, черг та пулів. Опис подій та правил містить [PRD](docs/PRD.md).

[Звіт ЛР5, умови порівняння і виміряні обмеження](docs/lab5-report.md).
