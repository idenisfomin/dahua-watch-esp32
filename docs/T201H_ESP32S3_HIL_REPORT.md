# T201-H — аппаратные испытания ESP32-S3 и восстановление

Дата: 2026-11-02. Ветка: lab/t201g11-late-wifi-event-guards;
diagnostic commit: 22aa2e8d62a2ec0ef5cf75debfacce47adc78af2.
ESP-IDF 5.5.6, esptool 5.6.0; ESP32-S3 rev v0.2; Flash 16 МиБ,
embedded PSRAM 8 МиБ. Плата установлена рядом с Dahua DVR.

## Исходная идентификация и backup

До эксперимента заводское приложение: dahua_guard_s3_lab, app version
e352dea. По get-security-info: Secure Boot Disabled, Flash Encryption
Disabled, SPI_BOOT_CRYPT_CNT 0x0. Это НЕ защищённая от физического
копирования production-конфигурация.

Таблица разделов: NVS 0x9000/24 КиБ, PHY 0xf000/4 КиБ,
factory 0x10000/1 МиБ. Сохранено 16777216 байт приватного Flash backup.
SHA-256 полной копии:
bc0567f3def8fd51896b55a100a1a5ed5e0e2c2ae6408e22dfa1db32e5d223d1
Bootloader и factory прошли esptool image-info: checksum и validation
hash valid. Независимое чтение с физической платы 0x0..0x10ffff
побайтно совпало с исходным backup (0 отличий в bootloader,
partition table, NVS, PHY и полном factory). Область после 0x110000
второй раз не считывалась.
SHA-256 оригинального factory-раздела:
900b4254cb5947cad7727648f4fd8e63d1c73f062ad1fea214e053e72f19fc2f
Копии и журналы сохранены локально вне Git, права доступа владельца.
Flash может содержать секреты; его не публиковать.

## Diagnostic HIL

Диагностический app dahua_wifi_diagnostic, версия 22aa2e8,
739152 байта записан по 0x10000 без изменения bootloader/table/NVS.
Запись и отдельная esptool verify-flash — PASS.
ROM/bootloader загрузили factory-приложение; UART:
MODE A passive; TRANSPORT_DISABLED; source_time=UNKNOWN producer=UNKNOWN.
ARM TEST — обработан. JOIN с изолированной тестовой AP:
netif_new, attach, default_handlers, wifi_init, storage_RAM,
mode_STA, config, start все rc=0; STA_START получен.

Ранний пробный CONNECT: connect rc=0, через ~2.41 с STA_DISCONNECTED,
через ~120 с LOST_IP. Disconnect reason не журналируется;
корректность настроек AP для этого прогона не подтверждена.

В отдельном успешном прогоне после JOIN с тестовой Wi-Fi сетью:
CONNECT rc=0; STA_CONNECTED через ~0.723 с;
GOT_IP через ~5.05 с; get_ip_snapshot rc=0;
ip_snapshot_valid=1. MARK после IP: marker_post_NOT_quiescence rc=0,
ACK event=6/base=3, link=1/ip=1/validated=1.
DISCONNECT: disconnect rc=0, seq=5 WIFI_EVENT_STA_DISCONNECTED,
link/ip/validated=0; приблизительно через 119.998 с seq=6
IP_EVENT_STA_LOST_IP, link/ip/validated остались 0.
На этих событиях gate=CLOSED, dropped=0, FAULTED не наблюдался.

source=UNKNOWN и producer=UNKNOWN: эти результаты НЕ доказывают
корреляцию события с конкретной DHCP producer epoch.
MARK ACK НЕ является доказательством quiescence.

## USB/UART отказ

В ходе следующего теста idf_monitor сообщил:
ERROR: read failed: [Errno 6] Device not configured;
Waiting for the device to reconnect.
Вкладка Terminal продолжала существовать, но MARK после DISCONNECT
не был доставлен до контроллера; новой записи ACK нет.
Зависший монитор остановлен. Через новый UART ESP32
вывела MODE A; ARM TEST обработан. Состояние тестового Wi-Fi,
находившееся в RAM, после сброса более не подтверждается.

## Аппаратный rollback

Перед восстановлением перепроверены backup size/hash,
файл factory, независимое чтение и security state:
Secure Boot и Flash Encryption остались Disabled.
Восстановлен только original factory app по 0x10000;
esptool write-flash завершился с Hash of data verified.
Повторная независимая verify-flash по 0x10000 для всех
1048576 байт — PASS. Bootloader/table/NVS не были целями
записи; после rollback они не перечитывались.
UART после контролируемого reset: ESP-ROM, ESP-IDF bootloader,
Loaded app from partition at offset 0x10000, исходный
project name dahua_guard_s3_lab. В наблюдаемом интервале
нет Guru Meditation или Brownout, MODE A не появился.
Это подтверждает boot, но НЕ подтверждает работоспособность
Wi-Fi-соединения, мониторинга Dahua или доставки Telegram.

## Статус и ограничения

PASS: backup hash/cross-read, image formats, диагностическая
запись/проверка/загрузка, JOIN+CONNECT+DHCP в одном прогоне,
MARK+ACK при соединении, DISCONNECT, поздний LOST_IP
без восстановления флагов, original factory restore,
verify-flash и загрузка исходного приложения.

NOT TESTED на оборудовании: MARK после DISCONNECT, STOP,
late CONNECTED/GOT_IP после STOP, DHCP_STOP, AP loss/reconnect
в разных состояниях, runtime heap/stack/WDT, Dahua/Telegram
после отката, TLS, FR-01 safe automatic reconnect.
Нет доказательства полной защиты прошивки или обнаружения
всех атак. Проверки требуют дополнительной HIL-программы
на отдельной тестовой ESP32-S3, чтобы не отключать DVR monitoring.

Сырые production UART-логи, пароли, SSID, IP, MAC и токены
в отчёт не включены.
