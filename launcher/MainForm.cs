using System;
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
        private const string LauncherVersion = "0.3.2";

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
        private string _serverIp = "192.168.200.200";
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
            _ = CheckServerAsync();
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

            // нижняя полоса со статусом
            _log.SetBounds(30, 500, 920, 40);
            _log.ForeColor = Muted;
            _pageHome.Controls.Add(_log);
        }

        private void BuildUpdates()
        {
            var card = new CardPanel { Location = new Point(28, 24), Size = new Size(924, 300) };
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
                Size = new Size(600, 80),
                Location = new Point(24, 50),
            };
            card.Controls.Add(info);

            var check = new RoundButton { Text = "Проверить обновления" };
            check.SetBounds(24, 148, 200, 40);
            check.Click += async (_, _) => await UpdateLauncherAsync();
            card.Controls.Add(check);

            _updateButton.Text = "Обновить лаунчер";
            _updateButton.SetBounds(236, 148, 190, 40);
            _updateButton.Click += async (_, _) => await UpdateLauncherAsync();
            card.Controls.Add(_updateButton);

            var updateClient = new RoundButton { Text = "Обновить клиент" };
            updateClient.SetBounds(438, 148, 210, 40);
            updateClient.Click += (_, _) => UpdateClient();
            card.Controls.Add(updateClient);

            var paths = new Label
            {
                Text = "Клиент лежит в папке payload рядом с лаунчером.",
                ForeColor = Dim,
                AutoSize = true,
                Location = new Point(24, 210),
            };
            card.Controls.Add(paths);
        }

        private void BuildSettings()
        {
            var card = new CardPanel { Location = new Point(28, 24), Size = new Size(924, 260) };
            _pageSettings.Controls.Add(card);

            card.Controls.Add(new Label
            {
                Text = "ПАПКА С ИГРОЙ",
                ForeColor = Dim,
                Font = new Font("Segoe UI", 8.5f, FontStyle.Bold),
                AutoSize = true,
                Location = new Point(24, 20),
            });

            var pathField = new FieldPanel { Location = new Point(24, 48), Size = new Size(600, 42) };
            card.Controls.Add(pathField);

            _gamePath.SetBounds(12, 12, 576, 22);
            pathField.Controls.Add(_gamePath);
            _gamePath.DoubleClick += (_, _) => ChooseFolder();
            _gamePath.TextChanged += (_, _) => RefreshClientStatus();

            var browse = new RoundButton { Text = "Обзор…" };
            browse.SetBounds(640, 48, 130, 42);
            browse.Click += (_, _) => ChooseFolder();
            card.Controls.Add(browse);

            var find = new RoundButton { Text = "Найти игру" };
            find.SetBounds(782, 48, 130, 42);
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
                    }
                }
            }

            _gamePath.Text = gamePath;
            if (_playerName.Text.Length == 0) _playerName.Text = Environment.UserName;
            if (!File.Exists(SettingsPath)) SaveSettings();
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
                _log.Text = "Сначала выбери папку с игрой в настройках.";
                return;
            }

            if (ClientMatches(out var missing, out var stale))
            {
                _log.Text = $"Клиент уже актуален (версия {LauncherVersion}), обновлять нечего.";
                return;
            }

            _log.Text = $"Обновляю клиент: нет {missing}, устарело {stale}…";
            InstallClient();
            _log.Text = $"Клиент обновлён до версии {LauncherVersion}.";
        }

        private void InstallClient()
        {
            if (!File.Exists(Path.Combine(GameDir, "GTA5.exe")))
            {
                _log.Text = "В этой папке нет GTA5.exe.";
                return;
            }

            if (!Directory.Exists(PayloadDir))
            {
                _log.Text = "Рядом с лаунчером нет папки payload.";
                return;
            }

            var cleaned = CleanupObsolete();

            var copied = 0;
            var failed = 0;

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
                    "AutoTeleport=0",
                });
            }
            catch (Exception)
            {
                failed++;
            }

            SaveSettings();
            RefreshClientStatus();

            _log.Text = failed == 0
                ? $"Клиент установлен: {copied} файлов." + (cleaned > 0 ? $" Убрано старое: {cleaned}." : "")
                : $"Установлено {copied}, ошибок {failed}. Закрой игру и повтори.";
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

                _serverStatus.Text = "●  сервер доступен";
                _serverStatus.ForeColor = Good;

                _heroStatus.Text = "●  сервер доступен" + (string.IsNullOrEmpty(client) ? "" : "  ·  клиент " + client);
                _heroStatus.ForeColor = Color.FromArgb(134, 239, 172);
            }
            catch (Exception)
            {
                SetOffline();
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
            _log.Text = "Проверяю обновления…";

            try
            {
                var json = await Http.GetStringAsync($"http://{_serverIp}:{_httpPort}/api/version");
                using var document = JsonDocument.Parse(json);

                var remote = document.RootElement.TryGetProperty("launcher", out var value) ? value.GetString() : null;

                if (string.IsNullOrEmpty(remote))
                {
                    _log.Text = "Сервер не сообщил версию лаунчера.";
                    return;
                }

                if (CompareVersions(remote, LauncherVersion) <= 0)
                {
                    _log.Text = $"У тебя последняя версия ({LauncherVersion}).";
                    return;
                }

                _log.Text = $"Скачиваю обновление {remote}…";

                var bytes = await Http.GetByteArrayAsync(
                    $"http://{_serverIp}:{_httpPort}/files/PolygonLauncher.zip");

                var temp = Path.Combine(Path.GetTempPath(), "polygon_update");
                if (Directory.Exists(temp)) Directory.Delete(temp, true);
                Directory.CreateDirectory(temp);

                var zipPath = Path.Combine(temp, "update.zip");
                await File.WriteAllBytesAsync(zipPath, bytes);

                var staged = Path.Combine(temp, "staged");
                ZipFile.ExtractToDirectory(zipPath, staged);

                RunUpdater(staged);
                Application.Exit();
            }
            catch (Exception error)
            {
                _log.Text = "Не удалось обновить: " + error.Message;
            }
        }

        private void RunUpdater(string stagedDir)
        {
            var target = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
            var script = Path.Combine(Path.GetTempPath(), "polygon_updater.bat");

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
                _log.Text = "Не найден GTA5.exe — выбери папку в настройках.";
                return;
            }

            InstallClient();

            try
            {
                Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = GameDir });
                _log.Text = "Игра запущена. Клиент подключится автоматически.";
            }
            catch (Exception error)
            {
                _log.Text = "Не удалось запустить игру: " + error.Message;
            }
        }
    }
}
