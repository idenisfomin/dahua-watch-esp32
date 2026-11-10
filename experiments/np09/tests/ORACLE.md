# NP-09 — независимый preimplementation oracle

Все P01–P22 ниже задаются до реализации. Источник положительного
транскрипта — СИНТЕТИЧЕСКАЯ host-фикстура; он не подтверждает
запуск на реальной ESP32. Парсер не может устанавливать hardware
provenance и возвращает только результат проверки структуры.

| ID | Сценарий | Критерий |
| --- | --- | --- |
| P01 | Полный synthetic BEGIN→METRIC→EVENT→END | SCHEMA_OK, NOT_HIL |
| P02 | Нет BEGIN | Reject |
| P03 | Два BEGIN | Reject |
| P04 | Неверная version/mode | Reject |
| P05 | Нет обязательного поля | Reject |
| P06 | Повтор поля/неизвестное поле | Reject |
| P07 | Неизвестный вид сообщения | Reject |
| P08 | Нарушен порядок событий | Reject |
| P09 | Нет обязательного EVENT | Reject |
| P10 | Дублирован EVENT | Reject |
| P11 | END отсутствует или дублируется | Reject |
| P12 | END result=fail | Reject |
| P13 | SDK stage != ok/retired | Reject |
| P14 | Callback count 0 или >1 | Reject |
| P15 | Callback после STOP | Reject |
| P16 | METRIC before/after отсутствует или повторена | Reject |
| P17 | Отрицательные/нулевые heap/stack показатели | Reject |
| P18 | Heap low watermark > heap before/current | Reject |
| P19 | Сторонняя строка без NP09 префикса | Ignore (serial boot noise) |
| P20 | Неправильный run id / испорченная строка | Reject |
| P21 | Несколько запусков в одном логе | Reject |
| P22 | Проверка ошибки file read и non-UTF8 | Reject без фиктивного PASS |
| P23 | Реальные SDK HIL-модули скомпилированы | Compile/link only |
| P24 | `CONFIG_NP09_HIL_AUTORUN=n` | No auto hardware tests |
| P25 | Host regressions NP-01..08 и TGCM | PASS либо exact failure |
| P26 | S3 Autopilot, diagnostic S3 build | PASS либо exact failure |
| P27 | Ни `idf.py flash`, ни `espefuse` не запускались | Verified commands/scope |

Любые дополнительные тесты R28+ после security review
добавляются отдельно, не изменяя критерии P01–P27.
