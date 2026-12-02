using System;
using System.Collections.Generic;
using System.Linq;
using System.Diagnostics;
using System.Reflection;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.IO.Compression;
using System.Net.Http;
using System.Text.Json;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace PolygonLauncher
{
    /// <summary>
    /// Лаунчер в стиле брендированных лаунчеров (как у крупных RP-проектов):
    /// слева меню, справа экран с баннером сервера и кнопкой «Играть».
    /// </summary>
    public class MainForm : Form
    {
        private const string LauncherVersion = "0.9.48";

        private static readonly Color Bg = Color.FromArgb(11, 13, 18);
        private static readonly Color SidebarBg = Color.FromArgb(16, 19, 26);
        private static readonly Color CardBg = Color.FromArgb(22, 26, 36);
        private static readonly Color Accent = Color.FromArgb(245, 158, 11);
        private static readonly Color Muted = Color.FromArgb(148, 163, 184);
        private static readonly Color Dim = Color.FromArgb(100, 116, 139);
        private static readonly Color Good = Color.FromArgb(34, 197, 94);
        private static readonly Color Warn = Color.FromArgb(245, 158, 11);
        private static readonly Color Bad = Color.FromArgb(239, 68, 68);

        /// <summary>Файлы прежних сборок: уносим в Polygon_backup, чтобы не мешали.</summary>
        private static readonly string[] ObsoletePatterns =
        {
            "GTACoOp*", "Polygon.Shared.dll", "Polygon.Client.dll", "RP.Hud*", "RP.Phone*",
            "ScriptHookVDotNet*", "protobuf-net*", "LemonUI*", "Lidgren*", "MaxMind*",
            "NAudio*", "Newtonsoft.Json.dll", "GeoLite2.mmdb", "ClientSettings.xml",
            "System.Buffers.dll", "System.Memory.dll", "System.Collections.Immutable.dll",
            "System.Numerics.Vectors.dll", "System.Runtime.CompilerServices.Unsafe.dll",
        };
        /// <summary>Что нового в игре (клиент + сервер).</summary>
        private static readonly string[] GameChanges =
        {
            "0.9.48 — одежда приходит вместе с созданием персонажа (Full Sync), без дефолтного педа",
            "0.7.0 — персонаж сохраняется в базу: позиция, одежда, деньги (§3.5)",
            "0.6.7 — чужой пед больше не застревает у стены: догоняет владельца",
            "0.6.6 — чужие педы прыгают и стреляют (ANIMATION_STATE)",
            "0.6.4 — одежда, ники и скорость игроков идут через state bags (§3.2 ТЗ)",
            "0.6.4 — чужой пед идёт задачей: видна анимация ходьбы и бега",
            "0.6.3 — единое время суток и общая точка спавна на парковке у Легиона",
            "0.6.2 — ESC больше не ставит игру на паузу",
            "0.6.1 — клиент сам загружает ScriptHookV, SHVDN не нужен",
            "0.6.0 — HUD: онлайн на сервере и внутриигровое время",
        };

        /// <summary>Что нового в лаунчере.</summary>
        private static readonly string[] LauncherChanges =
        {
            "0.6.7 — та же версия, что и игра",
            "0.6.4 — находит зависший GTA5 без окна и запускает заново",
            "0.6.3 — не запускает второй экземпляр, а поднимает окно игры",
            "0.6.2 — пишет в launcher.log все шаги запуска и обновления",
            "0.6.1 — прогресс обновления внутри лаунчера и кнопка «Перезапустить»",
            "0.6.0 — сам находит папку игры, если сохранённый путь чужой",
        };

        private static readonly string[] ClientFiles =
        {
            "polygon_client.asi",
            "GameNetworkingSockets.dll",
            "libprotobuf.dll",
            "libprotobuf-lite.dll",
            "abseil_dll.dll",
            "libcrypto-3-x64.dll",
            "libssl-3-x64.dll",
        };

        // скрытые настройки соединения
        // адрес сервера зашит в лаунчер: игрок его не видит и не может испортить
        private const string DefaultServerIp = "192.168.200.200";
        private string _serverIp = DefaultServerIp;
        private int _serverPort = 4499;
        private int _httpPort = 4567;

        private readonly DarkTextBox _gamePath = new DarkTextBox();
        private readonly DarkTextBox _playerName = new DarkTextBox();
        private readonly Label _clientStatus = new Label();
        private readonly Label _serverStatus = new Label();
        private readonly Label _heroStatus = new Label();
        private readonly Label _versionLabel = new Label();
        private readonly Label _log = new Label();
        private readonly RoundButton _updateButton = new RoundButton();
        private readonly ProgressBarFlat _progress = new ProgressBarFlat();
        private readonly Label _progressLabel = new Label();
        private readonly RoundButton _restartButton = new RoundButton();
        private string _stagedUpdate;

        private readonly Panel _pageHome = new Panel();
        private readonly Panel _pageUpdates = new Panel();
        private readonly Panel _pageSettings = new Panel();
        private readonly RoundButton _navHome = new RoundButton();
        private readonly RoundButton _navUpdates = new RoundButton();
        private readonly RoundButton _navSettings = new RoundButton();

        private static readonly HttpClient Http = new HttpClient { Timeout = TimeSpan.FromSeconds(25) };

        public MainForm()
        {
            Text = "Polygon RP";
            ClientSize = new Size(980, 620);
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Bg;
            ForeColor = Color.FromArgb(241, 245, 249);
            Font = new Font("Segoe UI", 10f);
            DoubleBuffered = true;

            BuildSidebar();
            BuildPages();

            LoadSettings();
            ShowPage(_pageHome, _navHome);
            RefreshClientStatus();
            RefreshAccountState();
            _ = CheckServerAsync();

            // статус сервера и онлайн обновляем сами
            var timer = new System.Windows.Forms.Timer { Interval = 10000 };
            timer.Tick += async (_, _) => await CheckServerAsync();
            timer.Start();
        }

        // ------------------------------------------------------------- сайдбар

        /// <summary>Двойная буферизация: иначе на скруглённых кнопках остаются артефакты.</summary>
        private static void EnableDoubleBuffering(Control control)
        {
            typeof(Control)
                .GetProperty("DoubleBuffered", BindingFlags.Instance | BindingFlags.NonPublic)
                ?.SetValue(control, true);
        }

        private void BuildSidebar()
        {
            var sidebar = new Panel { BackColor = SidebarBg, Dock = DockStyle.Left, Width = 220 };
            EnableDoubleBuffering(sidebar);
            Controls.Add(sidebar);

            var logo = new Label
            {
                Text = "P",
                Font = new Font("Segoe UI", 16f, FontStyle.Bold),
                ForeColor = Bg,
                BackColor = Accent,
                TextAlign = ContentAlignment.MiddleCenter,
            };
            logo.SetBounds(22, 24, 40, 40);
            sidebar.Controls.Add(logo);

            sidebar.Controls.Add(new Label
            {
                Text = "Polygon",
                Font = new Font("Segoe UI", 13f, FontStyle.Bold),
                ForeColor = Color.FromArgb(241, 245, 249),
                AutoSize = true,
                Location = new Point(72, 26),
            });

            sidebar.Controls.Add(new Label
            {
                Text = "RP",
                Font = new Font("Segoe UI", 13f, FontStyle.Bold),
                ForeColor = Accent,
                AutoSize = true,
                Location = new Point(72, 47),
            });

            StyleNav(_navHome, "Игра", 110);
            StyleNav(_navUpdates, "Обновления", 158);
            StyleNav(_navSettings, "Настройки", 206);

            _navHome.Click += (_, _) => ShowPage(_pageHome, _navHome);
            _navUpdates.Click += (_, _) => ShowPage(_pageUpdates, _navUpdates);
            _navSettings.Click += (_, _) => ShowPage(_pageSettings, _navSettings);

            sidebar.Controls.Add(_navHome);
            sidebar.Controls.Add(_navUpdates);
            sidebar.Controls.Add(_navSettings);

            _versionLabel.Text = "версия " + LauncherVersion;
            _versionLabel.ForeColor = Dim;
            _versionLabel.SetBounds(22, 560, 180, 20);
            sidebar.Controls.Add(_versionLabel);

            _serverStatus.Text = "●  проверяю сервер…";
            _serverStatus.ForeColor = Dim;
            _serverStatus.SetBounds(18, 520, 190, 20);
            sidebar.Controls.Add(_serverStatus);
        }

        private void StyleNav(RoundButton button, string text, int top)
        {
            button.Text = text;
            button.SetBounds(14, top, 192, 40);
            button.NormalColor = SidebarBg;
            button.HoverColor = Color.FromArgb(26, 30, 40);
            button.PressedColor = Color.FromArgb(30, 35, 47);
            button.BorderColor = SidebarBg;
            button.ForeColor = Muted;
        }

        private void ShowPage(Panel page, RoundButton navButton)
        {
            foreach (var candidate in new[] { _pageHome, _pageUpdates, _pageSettings })
                candidate.Visible = ReferenceEquals(candidate, page);

            foreach (var nav in new[] { _navHome, _navUpdates, _navSettings })
            {
                var active = ReferenceEquals(nav, navButton);
                nav.ForeColor = active ? Accent : Muted;
                nav.NormalColor = active ? Color.FromArgb(30, 35, 47) : SidebarBg;
            }
        }

        // -------------------------------------------------------------- страницы

        private void BuildPages()
        {
            foreach (var page in new[] { _pageHome, _pageUpdates, _pageSettings })
            {
                // явные границы: Dock=Fill заезжал под сайдбар
                page.SetBounds(220, 0, 760, 620);
                page.BackColor = Bg;
                EnableDoubleBuffering(page);
                Controls.Add(page);
            }

            BuildHome();
            BuildUpdates();
            BuildSettings();
        }

        private void BuildHome()
        {
            var hero = new HeroPanel
            {
                Location = new Point(28, 24),
                Size = new Size(430, 250),
            };
            _pageHome.Controls.Add(hero);

            hero.Controls.Add(new Label
            {
                Text = "P O L Y G O N   R P",
                Font = new Font("Segoe UI", 9f, FontStyle.Bold),
                ForeColor = Color.FromArgb(245, 158, 11),
                AutoSize = true,
                BackColor = Color.Transparent,
                Location = new Point(28, 26),
            });

            hero.Controls.Add(new Label
            {
                Text = "Сервер запущен",
                Font = new Font("Segoe UI", 20f, FontStyle.Bold),
                ForeColor = Color.White,
                AutoSize = true,
                BackColor = Color.Transparent,
                Location = new Point(26, 52),
            });

            _heroStatus.Text = "●  подключение…";
            _heroStatus.Font = new Font("Segoe UI", 10f);
            _heroStatus.ForeColor = Color.FromArgb(226, 232, 240);
            _heroStatus.BackColor = Color.Transparent;
            _heroStatus.AutoSize = true;
            _heroStatus.Location = new Point(30, 108);
            hero.Controls.Add(_heroStatus);

            var play = new RoundButton
            {
                Text = "ИГРАТЬ",
                Bold = true,
                NormalColor = Accent,
                HoverColor = Color.FromArgb(217, 119, 6),
                PressedColor = Color.FromArgb(180, 98, 5),
                ForeColor = Color.FromArgb(20, 22, 28),
                BorderColor = Color.Transparent,
                Radius = 12,
            };
            play.SetBounds(28, 160, 240, 56);
            play.Font = new Font("Segoe UI", 13f, FontStyle.Bold);
            play.Click += (_, _) => Play();
            hero.Controls.Add(play);

            // карточка персонажа
            var characterCard = new CardPanel { Location = new Point(472, 24), Size = new Size(268, 250) };
            _pageHome.Controls.Add(characterCard);

            characterCard.Controls.Add(new Label
            {
                Text = "ПЕРСОНАЖ",
                ForeColor = Dim,
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                AutoSize = true,
                Location = new Point(20, 18),
            });

            var nameField = new FieldPanel { Location = new Point(20, 46), Size = new Size(228, 40) };
            characterCard.Controls.Add(nameField);
            _playerName.SetBounds(12, 11, 204, 22);
            nameField.Controls.Add(_playerName);

            characterCard.Controls.Add(new Label
            {
                Text = "Этот ник увидят другие игроки",
                ForeColor = Dim,
                AutoSize = false,
                Size = new Size(228, 34),
                Location = new Point(20, 94),
            });

            _clientStatus.SetBounds(20, 140, 228, 44);
            _clientStatus.ForeColor = Muted;
            characterCard.Controls.Add(_clientStatus);

            // новости
            var newsCard = new CardPanel { Location = new Point(28, 290), Size = new Size(712, 200) };
            _pageHome.Controls.Add(newsCard);

            newsCard.Controls.Add(new Label
            {
                Text = "НОВОСТИ",
                ForeColor = Dim,
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                AutoSize = true,
                Location = new Point(20, 18),
            });

            newsCard.Controls.Add(new Label
            {
                Text = "Сервер работает на собственном ядре синхронизации.\r\n\r\n" +
                       "· Свой клиент без сторонних модов\r\n" +
                       "· Трафик и педы приходят с сервера\r\n" +
                       "· Повреждения машин одинаковы у всех",
                ForeColor = Color.FromArgb(226, 232, 240),
                AutoSize = false,
                Size = new Size(660, 140),
                Location = new Point(20, 48),
            });

            // аккаунт: вход или регистрация
            var accountCard = new CardPanel { Location = new Point(28, 500), Size = new Size(712, 150) };
            _pageHome.Controls.Add(accountCard);

            accountCard.Controls.Add(new Label
            {
                Text = "АККАУНТ",
                ForeColor = Dim,
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                AutoSize = true,
                Location = new Point(20, 16),
            });

            var loginField = new FieldPanel { Location = new Point(20, 44), Size = new Size(200, 38) };
            accountCard.Controls.Add(loginField);
            _loginBox.SetBounds(12, 10, 176, 22);
            loginField.Controls.Add(_loginBox);

            var passwordField = new FieldPanel { Location = new Point(230, 44), Size = new Size(200, 38) };
            accountCard.Controls.Add(passwordField);
            _passwordBox.SetBounds(12, 10, 176, 22);
            _passwordBox.UseSystemPasswordChar = true;
            passwordField.Controls.Add(_passwordBox);

            var signIn = new RoundButton { Text = "Войти" };
            signIn.SetBounds(444, 44, 120, 38);
            signIn.Click += async (_, _) => await AuthorizeAsync(false);
            accountCard.Controls.Add(signIn);

            var signUp = new RoundButton { Text = "Создать" };
            signUp.SetBounds(574, 44, 120, 38);
            signUp.Click += async (_, _) => await AuthorizeAsync(true);
            accountCard.Controls.Add(signUp);

            var accountStatus = new Label
            {
                Name = "accountStatus",
                Text = "вход не выполнен",
                ForeColor = Muted,
                AutoSize = false,
                Size = new Size(680, 40),
                Location = new Point(20, 96),
            };
            accountCard.Controls.Add(accountStatus);

            // нижняя полоса со статусом
            _log.SetBounds(30, 500, 920, 40);
            _log.ForeColor = Muted;
            _pageHome.Controls.Add(_log);
        }

        private void BuildUpdates()
        {
            var card = new CardPanel { Location = new Point(28, 24), Size = new Size(704, 590) };
            _pageUpdates.Controls.Add(card);

            card.Controls.Add(new Label
            {
                Text = "ОБНОВЛЕНИЯ",
                ForeColor = Dim,
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                AutoSize = true,
                Location = new Point(24, 20),
            });

            var info = new Label
            {
                Text = $"Установлено: лаунчер {LauncherVersion}\r\n\r\n" +
                       "Лаунчер проверит версию на сервере и обновит себя и клиент.",
                ForeColor = Color.FromArgb(226, 232, 240),
                AutoSize = false,
                Size = new Size(650, 80),
                Location = new Point(24, 50),
            };
            card.Controls.Add(info);

            var check = new RoundButton { Text = "Проверить обновления", Bold = true };
            check.SetBounds(24, 148, 230, 44);
            check.Click += async (_, _) => await UpdateLauncherAsync();
            card.Controls.Add(check);

            var updateClient = new RoundButton { Text = "Обновить клиент" };
            updateClient.SetBounds(268, 148, 210, 44);
            updateClient.Click += (_, _) => UpdateClient();
            card.Controls.Add(updateClient);

            // прогресс обновления — показывается только когда есть что делать
            _progress.SetBounds(24, 205, 656, 22);
            _progress.Visible = false;
            card.Controls.Add(_progress);

            _progressLabel.SetBounds(24, 233, 656, 44);
            _progressLabel.ForeColor = Muted;
            _progressLabel.Visible = false;
            card.Controls.Add(_progressLabel);

            _restartButton.Text = "Перезапустить лаунчер";
            _restartButton.SetBounds(24, 290, 220, 40);
            _restartButton.NormalColor = Accent;
            _restartButton.HoverColor = Color.FromArgb(217, 119, 6);
            _restartButton.PressedColor = Color.FromArgb(180, 98, 5);
            _restartButton.ForeColor = Color.FromArgb(20, 22, 28);
            _restartButton.Bold = true;
            _restartButton.BorderColor = Color.Transparent;
            _restartButton.Visible = false;
            _restartButton.Click += (_, _) => RestartForUpdate();
            card.Controls.Add(_restartButton);

            // два отдельных списка: игра и лаунчер
            card.Controls.Add(new Label
            {
                Text = "ЧТО НОВОГО В ИГРЕ",
                ForeColor = Dim,
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                AutoSize = true,
                Location = new Point(24, 400),
            });

            card.Controls.Add(new Label
            {
                Text = string.Join("\r\n", GameChanges),
                ForeColor = Color.FromArgb(226, 232, 240),
                AutoSize = false,
                Size = new Size(330, 150),
                Location = new Point(24, 424),
            });

            card.Controls.Add(new Label
            {
                Text = "ЧТО НОВОГО В ЛАУНЧЕРЕ",
                ForeColor = Dim,
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                AutoSize = true,
                Location = new Point(370, 400),
            });

            card.Controls.Add(new Label
            {
                Text = string.Join("\r\n", LauncherChanges),
                ForeColor = Color.FromArgb(226, 232, 240),
                AutoSize = false,
                Size = new Size(330, 150),
                Location = new Point(370, 424),
            });
        }

        private void BuildSettings()
        {
            var card = new CardPanel { Location = new Point(28, 24), Size = new Size(704, 260) };
            _pageSettings.Controls.Add(card);

            card.Controls.Add(new Label
            {
                Text = "ПАПКА С ИГРОЙ",
                ForeColor = Dim,
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                AutoSize = true,
                Location = new Point(24, 20),
            });

            var pathField = new FieldPanel { Location = new Point(24, 48), Size = new Size(440, 42) };
            card.Controls.Add(pathField);

            _gamePath.SetBounds(12, 12, 416, 22);
            pathField.Controls.Add(_gamePath);
            _gamePath.DoubleClick += (_, _) => ChooseFolder();
            _gamePath.TextChanged += (_, _) => RefreshClientStatus();

            var browse = new RoundButton { Text = "Обзор…" };
            browse.SetBounds(472, 48, 110, 42);
            browse.Click += (_, _) => ChooseFolder();
            card.Controls.Add(browse);

            var find = new RoundButton { Text = "Найти игру" };
            find.SetBounds(590, 48, 106, 42);
            find.Click += (_, _) => AutoDetectGame();
            card.Controls.Add(find);

            var save = new RoundButton { Text = "Сохранить настройки" };
            save.SetBounds(24, 120, 220, 40);
            save.Click += (_, _) =>
            {
                SaveSettings();
                RefreshClientStatus();
                _log.Text = "Настройки сохранены.";
            };
            card.Controls.Add(save);

            card.Controls.Add(new Label
            {
                Text = "Адрес сервера настраивается в launcher.ini рядом с лаунчером.",
                ForeColor = Dim,
                AutoSize = true,
                Location = new Point(24, 180),
            });
        }

        // -------------------------------------------------------------- настройки

        private static string SettingsPath =>
            Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "launcher.ini");

        private string PayloadDir => Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "payload");

        private string GameDir => _gamePath.Text.Trim();

        /// <summary>Пишем в launcher.log: по нему видно, что происходит на чужом ПК.</summary>
        private static void LogLine(string message)
        {
            try
            {
                var path = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "launcher.log");
                File.AppendAllText(path, $"[{DateTime.Now:HH:mm:ss}] {message}{Environment.NewLine}");
            }
            catch (Exception)
            {
            }
        }

        private void LoadSettings()
        {
            var gamePath = @"D:\Games\Grand Theft Auto V Legacy";

            if (File.Exists(SettingsPath))
            {
                foreach (var line in File.ReadAllLines(SettingsPath))
                {
                    var parts = line.Split('=', 2);
                    if (parts.Length != 2) continue;

                    var value = parts[1].Trim();

                    switch (parts[0].Trim())
                    {
                        case "GamePath": gamePath = value; break;
                        case "ServerIp": _serverIp = value; break;
                        case "ServerPort": int.TryParse(value, out _serverPort); break;
                        case "HttpPort": int.TryParse(value, out _httpPort); break;
                        case "Name": _playerName.Text = value; break;
                        case "Token": _accountToken = value; break;
                        case "Account": _accountLogin = value; break;
                    }
                }
            }

            // 127.0.0.1 в конфиге — почти всегда след старой версии:
            // клиент подключался к самому себе и не мог достучаться до сервера
            if (_serverIp.Length == 0 || _serverIp == "127.0.0.1" || _serverIp == "localhost")
            {
                _serverIp = DefaultServerIp;
            }

            _gamePath.Text = gamePath;
            if (_playerName.Text.Length == 0)
                _playerName.Text = _accountLogin.Length > 0 ? _accountLogin : Environment.UserName;
            SaveSettings();

            LogLine($"старт {LauncherVersion}, папка игры: {GameDir}");

            // путь мог прийти с другого ПК (например мой D:\Games) — тогда ищем сами
            if (!File.Exists(Path.Combine(gamePath, "GTA5.exe")))
            {
                LogLine("GTA5.exe не найден по сохранённому пути — ищу сам");
                AutoDetectGame();
            }
        }

        private void SaveSettings()
        {
            File.WriteAllLines(SettingsPath, new[]
            {
                "GamePath=" + GameDir,
                "ServerIp=" + _serverIp,
                "ServerPort=" + _serverPort,
                "HttpPort=" + _httpPort,
                "Name=" + _playerName.Text.Trim(),
                "Token=" + _accountToken,
                "Account=" + _accountLogin,
            });
        }

        // ------------------------------------------------------------ папка игры

        private void ChooseFolder()
        {
            try
            {
                using var dialog = new FolderBrowserDialog
                {
                    Description = "Выбери папку, где лежит GTA5.exe",
                    UseDescriptionForTitle = true,
                    ShowNewFolderButton = false,
                };

                if (dialog.ShowDialog(this) != DialogResult.OK) return;

                _gamePath.Text = dialog.SelectedPath;
                SaveSettings();
                RefreshClientStatus();

                _log.Text = File.Exists(Path.Combine(GameDir, "GTA5.exe"))
                    ? "Папка игры выбрана: GTA5.exe найден."
                    : "В этой папке нет GTA5.exe.";
            }
            catch (Exception error)
            {
                MessageBox.Show(this, "Не удалось открыть выбор папки:\n" + error.Message,
                    "Polygon RP", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
        }

        private void AutoDetectGame()
        {
            foreach (var candidate in new[]
                     {
                         @"D:\Games\Grand Theft Auto V Legacy",
                         @"C:\Games\Grand Theft Auto V Legacy",
                         @"E:\Games\Grand Theft Auto V Legacy",
                         @"C:\Program Files\Rockstar Games\Grand Theft Auto V",
                         @"C:\Program Files (x86)\Steam\steamapps\common\Grand Theft Auto V",
                         @"D:\SteamLibrary\steamapps\common\Grand Theft Auto V",
                         @"E:\SteamLibrary\steamapps\common\Grand Theft Auto V",
                     })
            {
                if (!File.Exists(Path.Combine(candidate, "GTA5.exe"))) continue;

                _gamePath.Text = candidate;
                SaveSettings();
                RefreshClientStatus();
                _log.Text = "Игра найдена: " + candidate;
                return;
            }

            foreach (var drive in DriveInfo.GetDrives())
            {
                if (drive.DriveType != DriveType.Fixed && drive.DriveType != DriveType.Removable) continue;

                try
                {
                    foreach (var dir in Directory.EnumerateDirectories(drive.RootDirectory.FullName, "*GTA*",
                                 SearchOption.TopDirectoryOnly))
                    {
                        if (File.Exists(Path.Combine(dir, "GTA5.exe")))
                        {
                            _gamePath.Text = dir;
                            SaveSettings();
                            RefreshClientStatus();
                            _log.Text = "Игра найдена: " + dir;
                            return;
                        }

                        foreach (var nested in Directory.EnumerateDirectories(dir))
                        {
                            if (!File.Exists(Path.Combine(nested, "GTA5.exe"))) continue;

                            _gamePath.Text = nested;
                            SaveSettings();
                            RefreshClientStatus();
                            _log.Text = "Игра найдена: " + nested;
                            return;
                        }
                    }
                }
                catch (Exception)
                {
                }
            }

            _log.Text = "GTA5.exe не найден — выбери папку через «Обзор…».";
        }

        // ----------------------------------------------------------------- клиент

        private bool ClientMatches(out int missing, out int stale)
        {
            missing = 0;
            stale = 0;

            foreach (var name in ClientFiles)
            {
                var source = Path.Combine(PayloadDir, name);
                var target = Path.Combine(GameDir, name);

                if (!File.Exists(source)) continue;
                if (!File.Exists(target)) { missing++; continue; }
                if (new FileInfo(source).Length != new FileInfo(target).Length) stale++;
            }

            return missing == 0 && stale == 0;
        }

        private void RefreshClientStatus()
        {
            if (!File.Exists(Path.Combine(GameDir, "GTA5.exe")))
            {
                _clientStatus.Text = "●  клиент: папка игры не выбрана";
                _clientStatus.ForeColor = Dim;
                return;
            }

            if (ClientMatches(out var missing, out var stale))
            {
                _clientStatus.Text = "●  клиент актуален";
                _clientStatus.ForeColor = Good;
                return;
            }

            _clientStatus.Text = $"●  клиент нужно обновить\r\n   нет {missing}, устарело {stale}";
            _clientStatus.ForeColor = Warn;
        }

        /// <summary>
        /// Обновляет клиент по необходимости: если файлы на месте и совпадают
        /// с эталоном — ничего не трогает.
        /// </summary>
        private void UpdateClient()
        {
            if (!File.Exists(Path.Combine(GameDir, "GTA5.exe")))
            {
                SetStatus("Сначала выбери папку с игрой в настройках.", Warn);
                return;
            }


            if (GameRunning())
            {
                SetStatus("GTA запущена — закрой игру и нажми «Обновить клиент» ещё раз.", Warn);
                return;
            }

            if (ClientMatches(out var missing, out var stale))
            {
                SetStatus($"Клиент уже актуален — обновлять нечего (версия {LauncherVersion}).", Good);
                return;
            }

            SetStatus($"Обновляю клиент: не хватает {missing}, устарело {stale}…", Muted);
            Application.DoEvents();

            var copied = InstallClientCore(out var failed);

            if (failed == 0)
            {
                SetStatus($"Клиент обновлён: {copied} файлов. Версия {LauncherVersion}.", Good);
            }
            else
            {
                SetStatus($"Не удалось заменить {failed} файлов — закрой игру и повтори.", Bad);
            }
        }

        private void InstallClient()
        {
            var copied = InstallClientCore(out var failed);

            if (failed == 0)
                SetStatus($"Клиент установлен: {copied} файлов.", Good);
            else
                SetStatus($"Установлено {copied}, ошибок {failed}. Закрой игру и повтори.", Bad);
        }

        /// <summary>Игра запущена? Тогда файлы клиента заняты и заменить их нельзя.</summary>
        private static bool GameRunning()
        {
            try
            {
                return Process.GetProcessesByName("GTA5").Length > 0;
            }
            catch (Exception)
            {
                return false;
            }
        }

        /// <summary>Копирует файлы клиента и конфиг. Возвращает число скопированных.</summary>
        private int InstallClientCore(out int failed)
        {
            failed = 0;

            if (!File.Exists(Path.Combine(GameDir, "GTA5.exe")))
            {
                SetStatus("В этой папке нет GTA5.exe.", Bad);
                return 0;
            }

            if (!Directory.Exists(PayloadDir))
            {
                SetStatus("Рядом с лаунчером нет папки payload.", Bad);
                return 0;
            }

            var cleaned = CleanupObsolete();

            var copied = 0;

            foreach (var name in ClientFiles)
            {
                var source = Path.Combine(PayloadDir, name);
                if (!File.Exists(source)) continue;

                try
                {
                    File.Copy(source, Path.Combine(GameDir, name), true);
                    copied++;
                }
                catch (Exception)
                {
                    failed++;
                }
            }

            try
            {
                File.WriteAllLines(Path.Combine(GameDir, "Polygon.ini"), new[]
                {
                    "; Polygon RP - настройки клиента",
                    "ServerIp=" + _serverIp,
                    "ServerPort=" + _serverPort,
                    "Name=" + _playerName.Text.Trim(),
                "Token=" + _accountToken,
                "Account=" + _accountLogin,
                    "AutoTeleport=0",
                });
            }
            catch (Exception)
            {
                failed++;
            }

            SaveSettings();
            RefreshClientStatus();

            return copied;
        }

        /// <summary>
        /// Уносит файлы прежних сборок (C#-моды, GTACoop) в Polygon_backup.
        /// Возвращает число убранных файлов.
        /// </summary>
        private int CleanupObsolete()
        {
            var backup = Path.Combine(GameDir, "Polygon_backup");
            var moved = 0;

            var searchDirs = new[] { GameDir, Path.Combine(GameDir, "scripts") };

            foreach (var dir in searchDirs)
            {
                if (!Directory.Exists(dir)) continue;

                foreach (var pattern in ObsoletePatterns)
                {
                    foreach (var file in Directory.GetFiles(dir, pattern))
                    {
                        try
                        {
                            Directory.CreateDirectory(backup);
                            var target = Path.Combine(backup, Path.GetFileName(file));
                            if (File.Exists(target)) File.Delete(target);
                            File.Move(file, target);
                            moved++;
                        }
                        catch (Exception)
                        {
                            // файл занят игрой — пропускаем, уберётся в следующий раз
                        }
                    }
                }
            }

            return moved;
        }

        // -------------------------------------------------------------- сервер

        private async Task CheckServerAsync()
        {
            try
            {
                using var response = await Http.GetAsync($"http://{_serverIp}:{_httpPort}/api/version");

                if (!response.IsSuccessStatusCode)
                {
                    SetOffline();
                    return;
                }

                var json = await response.Content.ReadAsStringAsync();
                using var document = JsonDocument.Parse(json);

                var client = document.RootElement.TryGetProperty("client", out var value) ? value.GetString() : null;

                var online = await ReadOnlineAsync();

                _serverStatus.ForeColor = Good;
                _serverStatus.Text = online < 0 ? "●  сервер доступен" : $"●  онлайн {online}";

                var parts = new List<string> { "●  сервер доступен" };
                if (online >= 0) parts.Add($"онлайн {online}");
                if (!string.IsNullOrEmpty(client)) parts.Add("клиент " + client);

                _heroStatus.Text = string.Join("  ·  ", parts);
                _heroStatus.ForeColor = Color.FromArgb(134, 239, 172);
            }
            catch (Exception)
            {
                SetOffline();
            }
        }

        /// <summary>Сколько игроков сейчас на сервере. -1 — не удалось узнать.</summary>
        private async Task<int> ReadOnlineAsync()
        {
            try
            {
                var json = await Http.GetStringAsync($"http://{_serverIp}:{_httpPort}/api/status");
                using var document = JsonDocument.Parse(json);

                return document.RootElement.TryGetProperty("players", out var value)
                    ? value.GetInt32()
                    : -1;
            }
            catch (Exception)
            {
                return -1;
            }
        }

        private void SetOffline()
        {
            _serverStatus.Text = "●  сервер не отвечает";
            _serverStatus.ForeColor = Bad;
            _heroStatus.Text = "●  сервер не отвечает";
            _heroStatus.ForeColor = Color.FromArgb(252, 165, 165);
        }

        private async Task UpdateLauncherAsync()
        {
            SetStatus("Проверяю обновления…", Muted);
            _restartButton.Visible = false;
            _stagedUpdate = null;
            _progress.Visible = false;
            _progress.Value = 0;

            LogLine($"проверка обновлений, установлено {LauncherVersion}");

            try
            {
                var json = await Http.GetStringAsync($"http://{_serverIp}:{_httpPort}/api/version");
                using var document = JsonDocument.Parse(json);

                var remote = document.RootElement.TryGetProperty("launcher", out var value) ? value.GetString() : null;

                if (string.IsNullOrEmpty(remote))
                {
                    SetStatus("Сервер не сообщил версию лаунчера.", Bad);
                    return;
                }

                LogLine($"сервер сообщил версию {remote}");

                if (CompareVersions(remote, LauncherVersion) <= 0)
                {
                    SetStatus($"У тебя уже последняя версия — {LauncherVersion}. Обновлять нечего.", Good);
                    return;
                }

                ShowProgress(0, $"Скачиваю обновление {remote}…");
                SetStatus($"Найдена версия {remote}, скачиваю…", Muted);

                var temp = UpdateDir;
                TryDeleteDirectory(temp);
                Directory.CreateDirectory(temp);

                LogLine($"каталог обновления: {temp}");
                var zipPath = Path.Combine(temp, "update.zip");
                await DownloadWithProgressAsync(
                    $"http://{_serverIp}:{_httpPort}/files/PolygonLauncher.zip", zipPath);

                _progressLabel.Text = "Распаковываю файлы…";
                await Task.Run(() =>
                {
                    var staged = Path.Combine(temp, "staged");
                    if (Directory.Exists(staged)) Directory.Delete(staged, true);
                    ZipFile.ExtractToDirectory(zipPath, staged);
                    _stagedUpdate = staged;
                });

                LogLine("архив распакован, ждём перезапуска");

                ShowProgress(100, "Готово");
                SetStatus($"Обновление {remote} готово. Нажми «Перезапустить».", Good);
                _restartButton.Visible = true;
            }
            catch (Exception error)
            {
                _progress.Visible = false;
                LogLine("ошибка обновления: " + error);
                SetStatus("Не удалось обновить: " + error.Message, Bad);
            }
        }

        /// <summary>Рабочая папка обновления: рядом с лаунчером, не в %TEMP%.</summary>
        private static string UpdateDir =>
            Path.Combine(AppDomain.CurrentDomain.BaseDirectory, ".update");

        private static void TryDeleteDirectory(string path)
        {
            if (!Directory.Exists(path)) return;

            for (var attempt = 0; attempt < 5; attempt++)
            {
                try
                {
                    Directory.Delete(path, true);
                    return;
                }
                catch (Exception)
                {
                    System.Threading.Thread.Sleep(300);
                }
            }
        }

        /// <summary>Статус сразу в двух местах: на главной и на странице обновлений.</summary>
        private void SetStatus(string text, Color color)
        {
            _log.ForeColor = color;
            _log.Text = text;

            _progressLabel.ForeColor = color;
            _progressLabel.Text = text;
            _progressLabel.Visible = true;
        }

        private void ShowProgress(int percent, string caption)
        {
            _progress.Visible = true;
            _progressLabel.Visible = true;
            _progress.Value = percent;
            _progress.Caption = caption;
        }

        private async Task DownloadWithProgressAsync(string url, string destination)
        {
            using var response = await Http.GetAsync(url, HttpCompletionOption.ResponseHeadersRead);
            response.EnsureSuccessStatusCode();

            var total = response.Content.Headers.ContentLength ?? -1;
            var buffer = new byte[81920];
            long received = 0;

            using var source = await response.Content.ReadAsStreamAsync();
            using var target = File.Create(destination);

            while (true)
            {
                var read = await source.ReadAsync(buffer);
                if (read <= 0) break;

                await target.WriteAsync(buffer.AsMemory(0, read));
                received += read;

                if (total > 0)
                {
                    var percent = (int)(received * 100 / total);
                    ShowProgress(percent,
                        $"Скачиваю… {received / 1048576} из {total / 1048576} МБ ({percent}%)");
                }
                else
                {
                    ShowProgress(0, $"Скачиваю… {received / 1048576} МБ");
                }
            }
        }

        private void RestartForUpdate()
        {
            if (string.IsNullOrEmpty(_stagedUpdate) || !Directory.Exists(_stagedUpdate))
            {
                _log.Text = "Нечего применять — скачай обновление заново.";
                return;
            }

            _restartButton.Enabled = false;
            _log.Text = "Перезапускаюсь и заменяю файлы…";

            LogLine("перезапуск для применения обновления");
            RunUpdater(_stagedUpdate);
            Application.Exit();
        }

        private void RunUpdater(string stagedDir)
        {
            var target = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
            var script = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "updater.bat");

            File.WriteAllLines(script, new[]
            {
                "@echo off",
                "timeout /t 2 /nobreak >nul",
                $"robocopy \"{stagedDir}\" \"{target}\" /E /R:8 /W:2 >nul",
                $"start \"\" \"{Path.Combine(target, "PolygonLauncher.exe")}\"",
                "del \"%~f0\"",
            });

            Process.Start(new ProcessStartInfo(script) { CreateNoWindow = true, UseShellExecute = true });
        }

        private static int CompareVersions(string left, string right)
        {
            var a = left.Split('.');
            var b = right.Split('.');

            for (var i = 0; i < Math.Max(a.Length, b.Length); i++)
            {
                var x = i < a.Length && int.TryParse(a[i], out var parsedA) ? parsedA : 0;
                var y = i < b.Length && int.TryParse(b[i], out var parsedB) ? parsedB : 0;

                if (x != y) return x < y ? -1 : 1;
            }

            return 0;
        }

        // ------------------------------------------------------------------ игра

        private void Play()
        {
            var exe = Path.Combine(GameDir, "GTA5.exe");

            if (!File.Exists(exe))
            {
                LogLine($"запуск: нет GTA5.exe в {GameDir}");
                AutoDetectGame();
                exe = Path.Combine(GameDir, "GTA5.exe");
            }

            if (!File.Exists(exe))
            {
                LogLine("запуск отменён: игра не найдена");
                ShowPage(_pageSettings, _navSettings);
                SetStatus("Не нашёл GTA5.exe. Нажми «Найти игру» или «Обзор…» и укажи папку с игрой.", Bad);
                return;
            }

            // Игра уже запущена: второй процесс не стартует
            var running = Process.GetProcessesByName("GTA5");
            if (running.Length > 0)
            {
                // окно есть — просто показываем его
                var withWindow = running.FirstOrDefault(p => p.MainWindowHandle != IntPtr.Zero);

                if (withWindow != null)
                {
                    LogLine("игра уже запущена — поднимаю окно");
                    try
                    {
                        BringToFront(withWindow);
                    }
                    catch (Exception)
                    {
                    }

                    SetStatus("GTA уже запущена. Переключился на её окно.", Warn);
                    return;
                }

                // процесс есть, а окна нет — чаще всего завис на загрузке
                LogLine($"GTA5 есть ({running.Length} процесс(ов)), но окна нет — завершаю и запускаю заново");
                SetStatus("GTA5 висит без окна — завершаю и запускаю заново…", Warn);
                Application.DoEvents();

                foreach (var process in running)
                {
                    try
                    {
                        process.Kill();
                    }
                    catch (Exception error)
                    {
                        LogLine("не удалось завершить: " + error.Message);
                    }
                }

                for (var wait = 0; wait < 10 && Process.GetProcessesByName("GTA5").Length > 0; wait++)
                {
                    System.Threading.Thread.Sleep(500);
                }

                LogLine("зависший процесс завершён, запускаю заново");
            }

            // файлы клиента копируем только когда игра закрыта
            InstallClient();

            try
            {
                LogLine($"запускаю {exe}");
                var process = Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = GameDir });

                SetStatus("Игра запускается…", Muted);

                if (process != null)
                {
                    // если процесс умер за 15 секунд — это не «через раз», это ошибка
                    var watcher = new System.Windows.Forms.Timer { Interval = 15000 };
                    watcher.Tick += (_, _) =>
                    {
                        watcher.Stop();
                        watcher.Dispose();

                        try
                        {
                            // GTA5.exe умеет перезапускать себя (код 4919 = 0x1337)
                            // и выходить, оставляя живой игру — проверяем процессы, а не хэндл
                            var alive = Process.GetProcessesByName("GTA5");

                            if (process.HasExited && alive.Length == 0)
                            {
                                LogLine($"игра завершилась, код {process.ExitCode}");
                                SetStatus($"Игра завершилась (код {process.ExitCode}). " +
                                          "Проверь, что закрыт предыдущий запуск.", Bad);
                            }
                            else
                            {
                                LogLine(process.HasExited
                                    ? $"GTA5 перезапустилась сама (код {process.ExitCode}), идёт {alive.Length} процесс(ов)"
                                    : "игра работает");

                                SetStatus("Игра запущена. Клиент подключится автоматически.", Good);
                            }
                        }
                        catch (Exception)
                        {
                        }
                    };
                    watcher.Start();
                }
            }
            catch (Exception error)
            {
                LogLine("ошибка запуска: " + error.Message);
                SetStatus("Не удалось запустить игру: " + error.Message, Bad);
            }
        }

        /// <summary>Поднять окно уже запущенной игры.</summary>
        private static void BringToFront(Process process)
        {
            var handle = process.MainWindowHandle;
            if (handle == IntPtr.Zero) return;

            ShowWindow(handle, 9);   // SW_RESTORE
            SetForegroundWindow(handle);
        }

        [System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool SetForegroundWindow(IntPtr hWnd);

        [System.Runtime.InteropServices.DllImport("user32.dll")]
        private static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);

        // ------------------------------------------------------------- аккаунт

        private readonly TextBox _loginBox = new TextBox();
        private readonly TextBox _passwordBox = new TextBox();
        private string _accountToken = "";
        private string _accountLogin = "";

        /// <summary>Вход или регистрация через HTTP API сервера (§5 bridge).</summary>
        private async Task AuthorizeAsync(bool register)
        {
            var login = _loginBox.Text.Trim();
            var password = _passwordBox.Text;

            var error = ValidateCredentials(login, password);
            if (error != null)
            {
                SetAccountStatus(error, Bad);
                return;
            }

            var path = register ? "/api/auth/register" : "/api/auth/login";
            SetAccountStatus(register ? "создаю аккаунт…" : "проверяю…", Muted);

            try
            {
                var payload = JsonSerializer.Serialize(new { login, password });
                using var content = new StringContent(payload, System.Text.Encoding.UTF8,
                                                      "application/json");

                using var response = await Http.PostAsync(
                    $"http://{_serverIp}:{_httpPort}{path}", content);

                var body = await response.Content.ReadAsStringAsync();
                using var document = JsonDocument.Parse(body);

                var ok = document.RootElement.TryGetProperty("ok", out var okValue) && okValue.GetBoolean();

                if (!ok)
                {
                    var message = document.RootElement.TryGetProperty("error", out var errorValue)
                        ? errorValue.GetString()
                        : "не удалось";

                    SetAccountStatus(message, Bad);
                    LogLine($"аккаунт: {message}");
                    return;
                }

                _accountToken = document.RootElement.GetProperty("token").GetString();
                _accountLogin = login;

                _passwordBox.Text = "";
                SaveSettings();
                RefreshAccountState();

                SetAccountStatus(register
                    ? $"аккаунт {login} создан, вход выполнен"
                    : $"вход выполнен: {login}", Good);

                LogLine($"аккаунт: вход {login}");
            }
            catch (Exception exception)
            {
                SetAccountStatus("сервер недоступен: " + exception.Message, Bad);
                LogLine("аккаунт: " + exception);
            }
        }

        /// <summary>Правила логина и пароля — те же, что проверяет сервер.</summary>
        private static string ValidateCredentials(string login, string password)
        {
            if (login.Length < 3 || login.Length > 20)
                return "логин: от 3 до 20 символов";

            if (!char.IsLetter(login[0]))
                return "логин: должен начинаться с буквы";

            foreach (var character in login)
            {
                if (!char.IsLetterOrDigit(character) && character != '_')
                    return "логин: только буквы, цифры и подчёркивание";
            }

            if (password.Length < 8)
                return "пароль: минимум 8 символов";

            if (password.Length > 64)
                return "пароль: максимум 64 символа";

            if (password.Any(char.IsWhiteSpace))
                return "пароль: без пробелов";

            if (!password.Any(char.IsLetter) || !password.Any(char.IsDigit))
                return "пароль: нужны буквы и цифры";

            return null;
        }

        private void SetAccountStatus(string text, Color color)
        {
            var label = FindAccountStatus();
            if (label == null) return;

            label.Text = text;
            label.ForeColor = color;
        }

        private Label FindAccountStatus()
        {
            var found = FindByName(_pageHome, "accountStatus");
            return found;
        }

        private static Label FindByName(Control parent, string name)
        {
            foreach (Control child in parent.Controls)
            {
                if (child is Label label && label.Name == name) return label;

                if (child.Controls.Count > 0)
                {
                    var nested = FindByName(child, name);
                    if (nested != null) return nested;
                }
            }

            return null;
        }

        private void RefreshAccountState()
        {
            if (string.IsNullOrEmpty(_accountToken))
            {
                SetAccountStatus("вход не выполнен — создай аккаунт или войди", Muted);
                return;
            }

            SetAccountStatus($"вход выполнен: {_accountLogin}", Good);
        }
    }
}
