# Порівняння KioskGuard: суперцикл і FreeRTOS

Новаківська Софія Василівна, ІО-35. Парні продуктні вимірювання 25.11.2026: модель Nucleo-C031C6, 48 МГц, STM32 HAL, Wokwi for Visual Studio Code 4.1.0, USART2 115200 8N1. Обидві версії мають однакові formatter, GPIO-маркери й RXDIAG; спільні App/kiosk, audit, cadence та MPU6050 збережено. Збірки виконано Docker/GCC13.2.1.

| Версія | ELF SHA-256 |
|---|---|
| Суперцикл | `f590fce01599ede617ef5132aa32283ace665a380d6b937c8135ce19d3eff636` |
| FreeRTOS1000Гц | `8dadadbfd5404180b5669ceb791800b136b16ed417cb67d7bd764c81d5a5d50a` |
| FreeRTOS100Гц, лише S3 | `e955c7e2372e5c2ca4b8cb7a023c6167fcd6982ababbe4bb62d93d39481921ee` |

Історичний ELF ЛР3 `093897f8f59176f5ad30b271edb3f85f949fd2e511e66d8acfc195ac1d282cf2` має окремі попередні результати. Порівняльний bare-metal образ додатково отримав обмежений I²C RXNE IRQ після 297/300 перевірок polling-варіанта; новий повний FR виконав300/300. RTOS ELF після цієї зміни лишився побайтово тим самим.

S1:240с без стимулів плюс завершальні snapshot. S3:45export по64слоти,45PIR під час export,191service-команда, навмисний NACK і recovery. FR:30CONTROL+30SERVICE циклів,300перевірок та затиск SDA610–614с. Відгук: фронт PIR→кінець LF повного CRLF; ACK: кінець RX→кінець LF EVENT. GPIO-інтервали включають переривання; HAL runtime має крок1мс й не дає точного поділу коротких задач на чистий корисний CPU.

| Метрика | Суперцикл | FreeRTOS1000 | Різниця RTOS−ЛР3 |
|---|---:|---:|---:|
| S3PIR max, мс | 48.921 | 46.956 | -1.965 (-4.017%) |
| S3ACK max, мс | 31.386 | 23.11 | -8.276 (-26.37%) |
| S3export max, мс | 1301.853 | 1336.299 | 34.446 (2.646%) |
| Flash програми, байт |21692|28504|+6812 (+31.4%)|
| data+bss, байт |3680|8968|+5288 (+143.7%)|
| FRevent→commit p99, мс |30|45|+15 (+50%)|

У S3 усі45PIR та191ACK кожної версії виконали200мс. RTOS100Гц пройшла той самий S3; kernel-tick частка зменшилася4.206761→0.620365%, але p99commit зріс до85мс. Main product лишається1000Гц. Wrapper містить kernel tick, їхні частки не додаються. Після RTOS S3 heap free/min=856/4800байтів, task free sensors/service/journal/IDLE=71/235/25/59слів, MSP640/1536байтів.

Під сильним UART-потоком ЛР3 втратила2з4PIR-відповідей, RTOS зберегла4з4. Обидві втрачали service ACK: FR08 не виконана в цьому навантаженні. На зіставному ступені близько100cmd/s RXdrop=0 в обох, queue_drop287/366. За весь план queue_drop11876/1203, але RXdrop13160/130310: менша вихідна черга не означає кращу наскрізну доставку. Один проміжний HEALTH RTOS відсутній, невідомі прирости лишені null. Обидві версії відновили stats/health/rxdiag/SAMPLE після потоку.

Ротація Flash після64committed далаfailed=1 в обох: FR14 не виконана. Контрольовані32/64-байтові обриви наступного запису з власного export відновилиgen64/65 й цілі шість лічильників. Це restart із підготовленого образу, не live brownout. Bare-metal restart відновивCONTROL/seq/time/committedgen2 та70000мс прогресу. RTOS restart після15500мс не дав другогоBOOT; процес інструмента залишався живим, точна причина невідома. FR10/16 RTOS зберігають невиконаний reset-компонент.

S2 суперциклу перевірено:3611301безперервна MCUмс,13export і37цілихCRCзаписів. RTOS не підтвердила годину: перший запуск втратив прогрес після1861572MCUмс, повтор після1001472MCUмс видав `FATAL assert port.c:803` (нульове ulCriticalNesting при vPortExitCritical). Code залишався живим до штатного Stop; причина порушення невідома. Короткий контроль172tasks дав688TASK/172OS без зупинки; це не усуває довготривалої відмови. Позитивні stack/heap і bounds-перевірки не виключають непоміченого пошкодження. FR15 та RTOS-S2 failed; інтервали не складаються. Порт GDB був пасивним у повторі, з’єднання до MCU не виконувалось.

| FR | ЛР3 | FreeRTOS |
|---|---|---|
|FR-01|verified|verified|
|FR-02|verified|verified|
|FR-03|verified|verified|
|FR-04|failed|verified|
|FR-05|verified|verified|
|FR-06|verified|verified|
|FR-07|verified|verified|
|FR-08|failed|failed|
|FR-09|verified|verified|
|FR-10|verified|failed|
|FR-11|verified|verified|
|FR-12|verified|verified|
|FR-13|verified|verified|
|FR-14|failed|failed|
|FR-15|verified|failed|
|FR-16|verified|failed|

Гіпотези та точні метрики: [JSON](metrics/lab4-20261125/comparison-20261125.json), [гіпотези](metrics/lab4-20261125/hypotheses25.json). Кожне число походить із власних raw/VCD; [manifest](metrics/lab4-20261125/manifest.json) зберігає хеші original і portable JSON. VCD у [captures](captures/lab4-20261125) стиснуті без зміни розпакованих байтів. Прикріплені діагностичні результати ядра17/24листопада відокремлені від продуктових: mutex/binary30+30, queue100надсилань, starvation30busy-вікон, measuredstack/overflowon/off, heapfailure, task/ISRnotify30+30.

Для нинішніх строків термінала суперцикл потребує менше пам’яті; виміряна перевага RTOS у номінальному відгуку невелика відносно200мс. RTOS дає явні власні стеки й витіснення, але резерв Flash168байтів, невдала ротація й reset та UART-перевантаження обмежують поточний продукт. Вибір слід переглянути за появи незалежних тривалих обчислень із жорсткішими строками, з новою перевіркою бюджету та журналу.

## Три версії, 27 листопада

[Таблиця S3 та межі S2](lab5-report.md). [Виміряні прошивки](evidence/lab5/firmware/identity.json) наведено з SHA-256 і розмірами секцій.
