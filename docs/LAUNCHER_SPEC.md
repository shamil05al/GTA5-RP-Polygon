# GTA V CUSTOM MULTIPLAYER — LAUNCHER SPECIFICATION v1.0
## Avalonia UI 11 + .NET 8 | Дополнение к GTA5_CUSTOM_MP_FULL_SPEC.md
## Основано на анализе FiveM, alt:V, RAGE MP лаунчеров

================================================================================
1. ВИЗУАЛЬНЫЙ СТИЛЬ
================================================================================

Тема:       Тёмная (#0F1117 фон, #1A1D27 карточки, #F59E0B акцент amber)
Шрифт:      Inter (Latin+Cyrillic), fallback Manrope
Размеры:    Base 14px, H1 28px, H2 22px, H3 18px, Caption 12px
Скругления: Карточки 12px, кнопки 8px, инпуты 8px
Анимации:   Avalonia Fluent transitions (200ms ease-out)
Layout:     Sidebar 240px fixed + Content area fluid
Window:     Min 1100x700, default 1280x800, resizable

Цветовая палитра:
  Background:      #0F1117
  Surface:         #1A1D27
  SurfaceHover:    #252836
  Border:          #2D3142
  Primary:         #F59E0B (amber)
  PrimaryHover:    #D97706
  Success:         #22C55E
  Error:           #EF4444
  TextPrimary:     #F1F5F9
  TextSecondary:   #94A3B8
  TextMuted:       #64748B

================================================================================
2. СТРАНИЦЫ И ФУНКЦИОНАЛ
================================================================================

2.1 ГЛАВНАЯ (Home)
┌─────────────────────────────────────────────────┐
│ ┌─────────────────────────────────────────────┐ │
│ │  HERO BANNER (сменяемый, ссылка на новость) │ │
│ │  [Графика/скриншот сервера + заголовок]     │ │
│ └─────────────────────────────────────────────┘ │
│                                                  │
│  СТАТУС СЕРВЕРА                                  │
│  ● Online  127/200  Ping: 24ms  Build: 3889     │
│                                                  │
│  ┌──────────────────────────────────────────┐   │
│  │         ▶  ИГРАТЬ  (большая кнопка)      │   │
│  └──────────────────────────────────────────┘   │
│                                                  │
│  НОВОСТИ (3 последние карточки)                  │
│  [Дата] Заголовок...                             │
│  [Дата] Заголовок...                             │
│  [Дата] Заголовок...                             │
│                                                  │
│  БЫСТРЫЕ ДЕЙСТВИЯ                                │
│  [Проверить файлы]  [Сменить сервер]  [Настройки]│
└─────────────────────────────────────────────────┘

Функции:
  - Hero banner: загружается с GET /api/launcher/banner (URL + title + link)
  - Статус сервера: GET /api/servers/{id}/status (polling 30 сек или WS)
  - Кнопка ИГРАТЬ: запускает полный pipeline проверки+запуска
  - Новости: GET /api/news?limit=3
  - Быстрые действия: shortcuts на соответствующие страницы

2.2 СЕРВЕРЫ (Server Browser) — как у FiveM [[31]]
┌─────────────────────────────────────────────────┐
│  ПОИСК: [________________] [Фильтры ▼] [Обновить]│
│                                                  │
│  ТАБЫ: [Все] [Избранные ★] [История] [Недавние] │
│                                                  │
│  СПИСОК СЕРВЕРОВ (таблица/карточки):             │
│  ★ | Название        | Онлайн  | Пинг | Теги     │
│  ★ | Capital RP      | 187/200 | 24ms | RP,RUS   │
│    | Los Santos Life | 94/128  | 67ms | RP,EN    │
│    | Drift Kings     | 32/64   | 12ms | Drift    │
│  ...                                             │
│                                                  │
│  DIRECT CONNECT: [IP:Port___________] [Подключиться]│
└─────────────────────────────────────────────────┘

Функции:
  - GET /api/servers → список с online/maxPlayers/ping/tags/description
  - Поиск по названию (client-side filter)
  - Фильтры: теги, мин/макс онлайн, макс пинг, язык
  - Сортировка: имя, онлайн, пинг (клик по заголовку колонки)
  - Избранное: локальное хранилище (JSON file)
  - История: последние 20 подключений с timestamp
  - Direct Connect: ввод IP:port → подключение без списка
  - Ping измеряется только для favorites+history при открытии [[47]]
  - Двойной клик / Enter = подключение

2.3 МАГАЗИН (Shop) — embedded WebView2
┌─────────────────────────────────────────────────┐
│  WebView2 → https://yoursite.com/shop?embed=true │
│  &token={jwt}&theme=dark&lang={locale}           │
│                                                  │
│  [Весь контент рендерится Next.js фронтом]       │
│  Лаунчер передаёт JWT через query param          │
│  Фронтенд в embed-режиме: нет header/footer/nav  │
└─────────────────────────────────────────────────┘

Функции:
  - WebView2 NuGet: Microsoft.Web.WebView2.Avalonia
  - JWT injection через URL parameter (не cookie!)
  - PostMessage API: фронтенд ↔ лаунчер (например, "open external link")
  - Loading spinner пока WebView грузится
  - Fallback: если WebView2 недоступен → открыть в системном браузере
  - Кэширование: WebView2 cache в %APPDATA%/gta5mp/webcache

2.4 ПРОФИЛЬ
┌─────────────────────────────────────────────────┐
│  [Аватар]  Username                    [Выйти]   │
│            Role: Player  Registered: 2024-01-15 │
│                                                  │
│  ПЕРСОНАЖИ                                       │
│  ┌──────────┐ ┌──────────┐ ┌──────────┐         │
│  │ Character │ │ Character │ │ [+ New]  │         │
│  │ Name      │ │ Name      │ │          │         │
│  │ Cash: $X  │ │ Cash: $X  │ │          │         │
│  │ Hours: X  │ │ Hours: X  │ │          │         │
│  └──────────┘ └──────────┘ └──────────┘         │
│                                                  │
│  СТАТИСТИКА                                      │
│  Часов в игре: 142  |  Покупок: 23  |  Deaths: 87│
└─────────────────────────────────────────────────┘

Функции:
  - GET /api/user/profile → user info + characters + stats
  - Аватар: Gravatar fallback или загрузка через PUT /api/user/avatar
  - Переключение персонажей → сохраняется как active_character_id
  - Кнопка «Выйти» → clear tokens → redirect to login

2.5 НАСТРОЙКИ
┌─────────────────────────────────────────────────┐
│  ИГРА                                            │
│  Путь к GTA V:  [C:\...\GTA V______] [Обзор...] │
│  Версия:         b3889 ✓                          │
│  Целостность:    [Проверить файлы]               │
│                                                  │
│  ЛАУНЧЕР                                         │
│  Язык:              [Русский ▼]                  │
│  Тема:              [Тёмная ▼]                   │
│  Акцентный цвет:    [Amber ▼]                    │
│  Уведомления:       [✓] Включены                 │
│  Автообновление:    [✓] Включено                 │
│  Минимизировать в трей при запуске игры: [✓]     │
│                                                  │
│  РАЗРАБОТЧИК                                     │
│  Консоль:           [ ] Включена                 │
│  Лог-уровень:       [Info ▼]                     │
│  Экспорт логов:     [Экспортировать...]          │
│                                                  │
│                              [Сохранить]          │
└─────────────────────────────────────────────────┘

Функции:
  - Путь к игре: автодетект (Steam/Epic/Rockstar реестр) + ручной выбор
  - Проверка файлов: SHA-256 manifest с сервера → прогресс-бар → результат
  - Настройки сохраняются в %APPDATA%/gta5mp/settings.json
  - Смена языка/темы мгновенная (без перезапуска)

2.6 АДМИНКА (видна только role=admin/moderator)
┌─────────────────────────────────────────────────┐
│  ТАБЫ: [Игроки] [Баны] [Магазин] [Логи]         │
│                                                  │
│  ИГРОКИ: таблица с поиском, фильтр по статусу    │
│  БАНЫ: форма бана (user, reason, duration)       │
│  МАГАЗИН: CRUD товаров, toggle active            │
│  ЛОГИ: таблица событий с фильтрами               │
└─────────────────────────────────────────────────┘

Функции:
  - Role check при открытии: GET /api/user/profile → role
  - Если не admin → redirect на Home + toast "Нет доступа"
  - Все запросы через admin middleware (server-side проверка)

================================================================================
3. GAME VERIFICATION PIPELINE
================================================================================

При нажатии «ИГРАТЬ» выполняется последовательно:

Step 1: Detect Game Installation
  - Steam registry → Epic registry → Rockstar registry → saved path → manual
  - Если не найдено → показать диалог выбора папки
  - Таймаут: 5 сек на автодетект

Step 2: Check Version
  - FileVersionInfo.GetVersionInfo(GTA5.exe).FilePrivatePart == 3889
  - Неверная версия → показать сообщение + ссылка на даунгрейд/апдейт
  - Блокировать запуск до исправления

Step 3: Verify Integrity
  - GET /api/launcher/manifest → [{path, sha256, size}]
  - Параллельный хешинг (SHA-256) критических файлов:
      GTA5.exe, ScriptHookV.dll, dinput8.dll, OurMod.asi
  - Прогресс-бар в UI
  - Mismatch/Missing → авто-скачивание корректных файлов + замена
  - Если не удалось восстановить → ошибка + инструкция

Step 4: Check Conflicts
  - Glob search в game root + scripts/:
      RageCoop*, GTACoop*, altv*, ragemp*, FiveM*, ScriptHookVDotNet*
  - Найдено → показать список + кнопка «Удалить конфликты»
  - Подтверждение перед удалением

Step 5: Check Updates
  - Launcher self-update: GET /api/launcher/version
  - Mod update: GET /api/launcher/mod-version
  - Если есть обновление → показать changelog + прогресс загрузки
  - Атомарная замена: rename old→.bak, move new→target, delete .bak

Step 6: Launch
  - Записать session token в named pipe / temp file
  - Process.Start(GTA5.exe, "-skipIntro -noPauseOnFocusLoss")
  - Минимизировать лаунчер в трей (если настроено)
  - Мониторить Process.HasExited → восстановить окно при выходе

Каждый шаг имеет таймаут и cancellation token.
UI показывает текущий шаг + прогресс + возможность отмены.

================================================================================
4. AUTH & TOKEN MANAGEMENT
================================================================================

Login flow:
  POST /api/auth/login {username, password}
  → {accessToken (15min), refreshToken (7d), user}

Token storage:
  %APPDATA%/gta5mp/tokens.json
  Зашифрован через DPAPI (Windows) / Keychain (macOS) / libsecret (Linux)
  НИКОГДА plaintext

Silent refresh:
  При 401 на любом API call → POST /api/auth/refresh {refreshToken}
  Успех → обновить access token, повторить исходный запрос
  Failure → redirect на Login page

Передача токена в игру:
  Named pipe \\.\pipe\gta5mp_session_{userId}
  Или temp file %TEMP%/gta5mp_session.json (удаляется после прочтения модом)
  Содержит: {accessToken, serverIp, serverPort, characterId}

================================================================================
5. NAMED PIPE PROTOCOL (Launcher ↔ ASI)
================================================================================

Лаунчер = pipe server. Мод = pipe client.

LAUNCHER → MOD:
  MSG_CONNECT    {serverIp, serverPort, ticket, accessToken}
  MSG_DISCONNECT {}
  MSG_STATUS_REQ {} → response: MOD_STATUS

MOD → LAUNCHER:
  MSG_GAME_READY        {} → лаунчер показывает "В игре"
  MSG_CONNECTED         {serverName, playerCount}
  MSG_DISCONNECTED      {reason}
  MSG_ERROR             {message}
  MSG_STATUS_RESP       {connected, ping, playerName, serverName}

Pipe name: gta5mp_launcher
Timeout подключения мода: 30 сек после запуска игры
Если мод не подключился → warning в UI, но не блокировка

================================================================================
6. AUTO-UPDATE SYSTEM
================================================================================

Launcher self-update:
  1. GET /api/launcher/version → {version, url, sha256, changelog}
  2. Сравнить с Assembly version
  3. Скачать в %TEMP%/gta5mp/update/
  4. Verify SHA-256
  5. Показать changelog + confirm
  6. Запустить updater helper (отдельный exe) → закрыть лаунчер →
     заменить файлы → перезапустить
  7. Updater helper — отдельный маленький exe, чтобы не locked files

Mod update (OurMod.asi):
  1. GET /api/launcher/mod-version → {version, url, sha256, minLauncherVer}
  2. Если minLauncherVer > current launcher → сначала обновить лаунчер
  3. Скачать → verify → атомарная замена (rename+move)
  4. Не требует перезапуска лаунчера

Прогресс: IProgress<double> → progress bar в UI + percentage text.
Отмена: CancellationToken на всех этапах загрузки.

================================================================================
7. СТРУКТУРА ПРОЕКТА ЛАУНЧЕРА
================================================================================

launcher/
├── Launcher.sln
├── Directory.Build.props
├── src/Launcher.App/
│   ├── App.axaml / App.axaml.cs
│   ├── Program.cs
│   ├── ViewModels/
│   │   ├── MainViewModel.cs        Sidebar state, navigation
│   │   ├── HomeViewModel.cs        Banner, status, news
│   │   ├── ServersViewModel.cs     Browser, search, filters, favorites
│   │   ├── ShopViewModel.cs        WebView2 host
│   │   ├── ProfileViewModel.cs     User info, characters
│   │   ├── SettingsViewModel.cs    Game path, theme, language
│   │   ├── AdminViewModel.cs       Role-gated admin panels
│   │   └── LoginViewModel.cs       Auth form
│   ├── Views/
│   │   ├── MainWindow.axaml        Sidebar + content frame
│   │   ├── HomePage.axaml
│   │   ├── ServersPage.axaml
│   │   ├── ShopPage.axaml          WebView2 container
│   │   ├── ProfilePage.axaml
│   │   ├── SettingsPage.axaml
│   │   ├── AdminPage.axaml
│   │   └── LoginPage.axaml
│   ├── Services/
│   │   ├── IGameVerifier.cs + GameVerifier.cs
│   │   ├── IUpdateService.cs + UpdateService.cs
│   │   ├── IAuthService.cs + AuthService.cs
│   │   ├── IGameLauncher.cs + GameLauncher.cs
│   │   ├── IPipeServer.cs + PipeServer.cs
│   │   ├── IServerListService.cs + ServerListService.cs
│   │   ├── INewsService.cs + NewsService.cs
│   │   └── TokenStorage.cs         DPAPI encrypted
│   ├── Models/
│   │   ├── GameInstallInfo.cs
│   │   ├── ServerInfo.cs
│   │   ├── UpdateInfo.cs
│   │   ├── UserProfile.cs
│   │   ├── NewsItem.cs
│   │   └── LauncherSettings.cs
│   ├── Converters/                 Value converters for bindings
│   ├── Assets/                     Icons, fonts, images
│   └── Themes/
│       ├── DarkTheme.axaml         Цветовая палитра
│       └── Styles.axaml            Global styles
└── tests/Launcher.Tests/
    ├── GameVerifierTests.cs
    ├── UpdateServiceTests.cs
    ├── AuthServiceTests.cs
    └── TokenStorageTests.cs

================================================================================
8. ПОРЯДОК РЕАЛИЗАЦИИ
================================================================================

L1.  Avalonia scaffold + dark theme + sidebar + navigation
     Критерий: пустые страницы переключаются, тема соответствует палитре
L2.  LoginPage + AuthService + TokenStorage (DPAPI)
     Критерий: логин → токен сохранён зашифрован → silent refresh работает
L3.  GameVerifier: detect + version + integrity + conflicts
     Критерий: находит GTA V b3889, детектит coop-файлы, хеширует файлы
L4.  HomeViewModel + HomePage: banner, status polling, news, PLAY button
     Критерий: статус обновляется, новости загружаются, кнопка запускает pipeline
L5.  ServersPage: list + search + filters + favorites + direct connect
     Критерий: список загружается, поиск фильтрует, избранное сохраняется
L6.  GameLauncher + PipeServer: full launch pipeline
     Критерий: игра запускается, мод подключается через pipe, статус в UI
L7.  UpdateService: launcher self-update + mod update
     Критерий: обновление скачивается, хеш OK, атомарная замена
L8.  ShopPage: WebView2 embedding + JWT injection
     Критерий: магазин отображается, авторизован, embed-режим
L9.  ProfilePage + SettingsPage
     Критерий: профиль загружается, настройки сохраняются, тема меняется
L10. AdminPage (role-gated)
     Критерий: видна только админам, CRUD работает
L11. Polish: animations, toasts, error handling, i18n, tray icon
     Критерий: выглядит как production продукт

================================================================================
9. API ENDPOINTS ДЛЯ ЛАУНЧЕРА
================================================================================

GET  /api/launcher/manifest      → [{path, sha256, size}]
GET  /api/launcher/version       → {version, downloadUrl, changelog, sha256}
GET  /api/launcher/mod-version   → {version, downloadUrl, sha256, minLauncherVer}
GET  /api/launcher/banner        → {imageUrl, title, link}
GET  /api/servers                → [{id, name, ip, port, online, max, ping, tags, desc}]
GET  /api/servers/{id}/status    → {online, max, ping, version}
GET  /api/news?limit=N           → [{id, title, summary, date, imageUrl}]
POST /api/auth/login             → {accessToken, refreshToken, user}
POST /api/auth/refresh           → {accessToken}
GET  /api/user/profile           → {user, characters[], stats}
PUT  /api/user/settings          → {settings}
GET  /api/admin/players          → [{user, character, lastSeen, status}]
POST /api/admin/ban              → {success}
GET  /api/admin/shop/items       → [ShopItemDto]
POST /api/admin/shop/items       → ShopItemDto
PUT  /api/admin/shop/items/{id}  → ShopItemDto

================================================================================
КОНЕЦ ДОКУМЕНТА
================================================================================