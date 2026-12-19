# CYD-OS

Mini OS dla **Cheap Yellow Display (ESP32-2432S028)** w PlatformIO. GitHub Actions buduje gotowy,
scalony `firmware.bin` (bootloader + partycje + aplikacja, offset 0) oraz `manifest.json` dla
**ESP Web Tools**, a GitHub Pages serwuje stronę z przyciskiem flashowania.

## Szybki start (web flasher)

1. Utwórz repozytorium na GitHubie i wypchnij do niego ten projekt (gałąź `main`).
2. **Settings → Pages → Build and deployment → Source: GitHub Actions**.
3. Poczekaj na zakończenie workflow *Build CYD-OS firmware* (zakładka Actions).
4. Otwórz `https://<twoj-login>.github.io/<repo>/`, wybierz wariant ekranu i kliknij przycisk.
   Wymagana przeglądarka z Web Serial (Chrome / Edge / Opera na komputerze).

Pliki wynikowe (strona Pages, artefakt builda i – dla tagów `v*` – GitHub Release):

| Plik | Zawartość |
|---|---|
| `firmware.bin` + `manifest.json` | wariant ILI9341 (klasyczne CYD, 1× micro-USB) |
| `firmware-st7789.bin` + `manifest-st7789.json` | wariant ST7789 (USB-C / 2× USB) |

Obraz jest scalony i flashowany od offsetu `0`, więc nie trzeba nic dokładać.

## Budowanie lokalnie

```
pip install platformio
pio run -e cyd_ili9341          # lub cyd_st7789
pio run -e cyd_ili9341 -t upload
pio device monitor
```

## Sprzęt – `include/board_config.h`

| Układ | Magistrala | Piny |
|---|---|---|
| TFT (ILI9341 / ST7789) | HSPI (SPI2) | SCLK 14, MOSI 13, CS 15, DC 2, BL 21 |
| Karta SD | VSPI (SPI3) | SCLK 18, MISO 19, MOSI 23, CS 5 |
| Dotyk XPT2046 | programowy SPI (bit-bang) | CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36 |

Na standardowej płytce CYD te trzy układy mają osobne piny, więc nie dzielą linii. Dotyk jest
obsługiwany programowo, dzięki czemu nie zajmuje drugiego sprzętowego kontrolera SPI i nie
koliduje z kartą SD. Kalibracja dotyku (`TOUCH_X_MIN` itd.) i kolejność kolorów są w tym samym pliku.

## Komendy (UART 115200, BLE, WWW, przyciski w aplikacji Terminal)

```
help, info, ram, uptime, ver
log [n], clear, echo <txt>, msg <txt>      (msg pokazuje komunikat na ekranie)
led <r g b | on | off | toggle>
bl <1-100>, invert <0|1>
ls [dir], cat <plik>, sd [mount]
wifi [ap|sta|off|scan|connect <ssid> [haslo]]
ble [on|off], web, webpass <haslo>
app <home|term|logs|sd|sys|set>
reboot
```

### Bluetooth LE
Usługa Nordic UART (NUS), nazwa `CYD-OS`:
Service `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`, RX (zapis) `...0002...`, TX (notyfikacje) `...0003...`.
Działa z aplikacjami „Serial Bluetooth Terminal” (tryb BLE), nRF Connect, nRF Toolbox oraz z Web Bluetooth
na komputerze. Każdy zapis zakończony nową linią (lub bez niej) jest traktowany jako jedna komenda.

### Panel WWW
Domyślnie po starcie urządzenie tworzy sieć `CYD-OS` (hasło `cyd12345`). Panel: `http://192.168.4.1/`,
login `admin`, hasło `cyd` (zmiana: `webpass <nowe>`). Podłączenie do domowego Wi-Fi:
`wifi connect "nazwa sieci" haslo` – dane zapisują się w NVS; przy błędzie urządzenie wraca do trybu AP.

## Interfejs

Pasek statusu (BT, Wi-Fi, SD, wolny RAM, uptime) oraz menu: Terminal, Logs, Files (SD), System,
Settings (jasność, Wi-Fi, Bluetooth, inwersja kolorów), Restart.

## Typowe problemy

- **Kolory jak negatyw** – Settings → *Invert colors* (ustawienie jest zapamiętywane).
- **Biały / zakłócony ekran** – wgraj drugi wariant (ST7789 zamiast ILI9341 albo odwrotnie).
- **Czerwony i niebieski zamienione** – ustaw `TFT_RGB_ORDER 1` w `board_config.h`.
- **Dotyk przesunięty lub odwrócony** – dopasuj `TOUCH_X_MIN/MAX`, `TOUCH_Y_MIN/MAX`, `TOUCH_INVERT_X/Y`.
- **Brak wejścia w tryb flashowania** – przytrzymaj `BOOT`, naciśnij `RESET`.
