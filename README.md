# PulseHUD — мод для Geode 6.1.0 (GD 2.2091, Android)

Компактный мобильный HUD со статистикой сессии:
- **CPS / Peak CPS** — живой счётчик нажатий в секунду (окно 1.0 сек.) и рекорд за сессию.
- **Attempt Timer** — таймер текущей попытки (`00:00.0`).
- **Session Stats** — количество попыток за сессию и лучший процент (подсвечивается зелёным, когда бьёшь рекорд сессии).
- **Pulse on Tap** — мягкая пульсация карточки HUD при каждом нажатии.
- **Pause Menu Summary** — строка со сводкой сессии в меню паузы (`PauseLayer`).

## Настройки (в меню Geode)
| Настройка | Описание | По умолчанию |
|---|---|---|
| `Enable HUD` | Показать/скрыть оверлей | `true` |
| `Show CPS` | Показывать CPS и Peak CPS | `true` |
| `Show Attempt Timer` | Показывать таймер попытки | `true` |
| `Show Session Stats` | Показывать попытки и лучший % сессии | `true` |
| `Pulse on Tap` | Анимация пульсации при тапе | `true` |
| `Screen Corner` | Угол экрана (`top-left`, `top-right`, `bottom-left`, `bottom-right`) | `top-left` |
| `Opacity (%)` | Прозрачность (30–100) | `85` |
| `Scale` | Масштаб (0.5–1.5) | `0.9` |

## Как собрать `.geode` для Android

### Способ 1: через GitHub Actions (проще всего, без установки NDK)
1. Создай репозиторий на GitHub и загрузи в него все файлы из папки `pulse-hud`.
2. Перейди во вкладку **Actions** — сборка `Build Geode Mod (Android)` запустится автоматически.
3. После завершения скачай артефакт **PulseHUD-Android** (внутри готовый файл `user.pulse-hud.geode` сразу для `android64` и `android32`).

### Способ 2: локально (Geode CLI + Android NDK)
```bash
export ANDROID_NDK_ROOT=/path/to/android-ndk
export GEODE_SDK=/path/to/geode-sdk
geode sdk install-binaries -p android64
geode build -p android64
```
(Для 32-битных устройств замени `android64` на `android32`.)

## Как установить на Android
1. Открой **Geode Launcher** → **Installed** → **Install from File** и выбери `user.pulse-hud.geode`
   *(или скопируй файл в `Android/media/com.geode.launcher/game/geode/mods/`)*.
2. Перезапусти Geometry Dash.
