using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Net.Http;
using System.Text.Json;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace PolygonLauncher
{
    /// <summary>
    /// Лаунчер: раскладывает клиент, проверяет версии, обновляет себя и запускает игру.
    /// </summary>
    public class MainForm : Form
    {
        private const string LauncherVersion = "0.2.0";
        private const string ClientAsi = "polygon_client.asi";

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

        private readonly TextBox _gamePath = new TextBox();
        private readonly TextBox _playerName = new TextBox();
        private readonly Label _status = new Label();
        private readonly Label _clientStatus = new Label();
        private readonly Label _version = new Label();
        private readonly Button _playButton = new Button();
        private readonly Button _updateButton = new Button();

        // адрес сервера скрыт из интерфейса и берётся из launcher.ini
        private string _serverIp = "192.168.200.200";
        private int _serverPort = 4499;
        private int _httpPort = 4567;

        private static readonly HttpClient Http = new HttpClient { Timeout = TimeSpan.FromSeconds(15) };

        public MainForm()
        {
            Text = "Polygon RP";
            Width = 640;
            Height = 460;
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            BackColor = Color.FromArgb(15, 17, 23);
            ForeColor = Color.FromArgb(241, 245, 249);
            Font = new Font("Segoe UI", 10f);

            BuildUi();
            LoadSettings();
            RefreshClientStatus();
            _ = CheckServerAsync();
        }

        private void BuildUi()
        {
            var title = new Label
            {
                Text = "Polygon RP",
                Font = new Font("Segoe UI", 20f, FontStyle.Bold),
                ForeColor = Color.FromArgb(245, 158, 11),
                Left = 24,
                Top = 18,
                AutoSize = true,
            };

            var subtitle = new Label
            {
                Text = "свой сервер · своя синхронизация",
                ForeColor = Color.FromArgb(148, 163, 184),
                Left = 26,
                Top = 58,
                AutoSize = true,
            };

            _version.Text = "лаунчер " + LauncherVersion;
            _version.SetBounds(420, 24, 190, 22);
            _version.TextAlign = ContentAlignment.MiddleRight;
            _version.ForeColor = Color.FromArgb(100, 116, 139);

            Controls.Add(title);
            Controls.Add(subtitle);
            Controls.Add(_version);

            AddRow("Папка с игрой", _gamePath, 100, 250);
            AddButton("Обзор…", 24 + 130 + 250 + 8, 100, 88, ChooseFolder);

            AddRow("Ник", _playerName, 148, 240);

            _clientStatus.SetBounds(26, 196, 560, 22);
            _clientStatus.ForeColor = Color.FromArgb(148, 163, 184);
            Controls.Add(_clientStatus);

            var checkClientButton = MakeButton("Проверить клиент", 26, 226, 170);
            checkClientButton.Click += (_, _) => CheckClient();
            Controls.Add(checkClientButton);

            var installButton = MakeButton("Установить клиент", 206, 226, 170);
            installButton.Click += (_, _) => InstallClient();
            Controls.Add(installButton);

            _updateButton.Text = "Обновить лаунчер";
            _updateButton.SetBounds(386, 226, 170, 34);
            StyleButton(_updateButton);
            _updateButton.Click += async (_, _) => await UpdateLauncherAsync();
            Controls.Add(_updateButton);

            _playButton.Text = "ИГРАТЬ";
            _playButton.SetBounds(26, 275, 530, 42);
            _playButton.BackColor = Color.FromArgb(245, 158, 11);
            _playButton.ForeColor = Color.FromArgb(15, 17, 23);
            _playButton.FlatStyle = FlatStyle.Flat;
            _playButton.Font = new Font("Segoe UI", 13f, FontStyle.Bold);
            _playButton.Click += (_, _) => Play();
            Controls.Add(_playButton);

            _status.SetBounds(26, 330, 570, 60);
            _status.ForeColor = Color.FromArgb(148, 163, 184);
            Controls.Add(_status);
        }

        private void AddRow(string caption, TextBox box, int top, int width)
        {
            var label = new Label
            {
                Text = caption,
                Left = 26,
                Top = top + 4,
                Width = 120,
                ForeColor = Color.FromArgb(148, 163, 184),
            };

            box.SetBounds(24 + 130, top, width, 26);
            box.BackColor = Color.FromArgb(26, 29, 39);
            box.ForeColor = Color.FromArgb(241, 245, 249);
            box.BorderStyle = BorderStyle.FixedSingle;

            Controls.Add(label);
            Controls.Add(box);
        }

        private static Button MakeButton(string text, int left, int top, int width)
        {
            var button = new Button { Text = text };
            button.SetBounds(left, top, width, 34);
            StyleButton(button);
            return button;
        }

        private static void StyleButton(Button button)
        {
            button.BackColor = Color.FromArgb(38, 43, 56);
            button.ForeColor = Color.FromArgb(241, 245, 249);
            button.FlatStyle = FlatStyle.Flat;
        }

        private void AddButton(string text, int left, int top, int width, Action action)
        {
            var button = MakeButton(text, left, top, width);
            button.Height = 26;
            button.Click += (_, _) => action();
            Controls.Add(button);
        }

        // ------------------------------------------------------------ настройки

        private static string SettingsPath =>
            Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "launcher.ini");

        private string PayloadDir => Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "payload");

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
                "GamePath=" + _gamePath.Text.Trim(),
                "ServerIp=" + _serverIp,
                "ServerPort=" + _serverPort,
                "HttpPort=" + _httpPort,
                "Name=" + _playerName.Text.Trim(),
            });
        }

        private string GameDir => _gamePath.Text.Trim();

        // -------------------------------------------------------------- клиент

        private void ChooseFolder()
        {
            using var dialog = new FolderBrowserDialog { Description = "Папка с GTA5.exe" };
            if (dialog.ShowDialog() != DialogResult.OK) return;

            _gamePath.Text = dialog.SelectedPath;
            SaveSettings();
            RefreshClientStatus();
        }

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
                _clientStatus.Text = "клиент: папка игры не выбрана";
                _clientStatus.ForeColor = Color.FromArgb(148, 163, 184);
                return;
            }

            if (ClientMatches(out var missing, out var stale))
            {
                _clientStatus.Text = "клиент: актуален";
                _clientStatus.ForeColor = Color.FromArgb(34, 197, 94);
                return;
            }

            _clientStatus.Text = $"клиент: нужно обновить (нет {missing}, устарело {stale}) — нажми «Установить клиент»";
            _clientStatus.ForeColor = Color.FromArgb(245, 158, 11);
        }

        private void CheckClient()
        {
            if (!File.Exists(Path.Combine(GameDir, "GTA5.exe")))
            {
                _status.Text = "В выбранной папке нет GTA5.exe";
                return;
            }

            RefreshClientStatus();

            var ok = ClientMatches(out var missing, out var stale);
            _status.Text = ok
                ? "Проверка клиента: все файлы на месте и совпадают с эталоном."
                : $"Проверка клиента: не хватает {missing} файлов, отличаются {stale}.";
        }

        private void InstallClient()
        {
            if (!File.Exists(Path.Combine(GameDir, "GTA5.exe")))
            {
                _status.Text = "В этой папке нет GTA5.exe";
                return;
            }

            if (!Directory.Exists(PayloadDir))
            {
                _status.Text = "Рядом с лаунчером нет папки payload";
                return;
            }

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

            _status.Text = failed == 0
                ? $"Клиент установлен: {copied} файлов."
                : $"Установлено {copied}, ошибок {failed}. Закрой игру и повтори.";
        }

        // ----------------------------------------------------------- обновление

        private async Task CheckServerAsync()
        {
            var ok = await IsServerReachableAsync();
            _status.Text = ok ? "Сервер доступен" : "Сервер не отвечает";
        }

        private async Task<bool> IsServerReachableAsync()
        {
            try
            {
                var response = await Http.GetAsync($"http://{_serverIp}:{_httpPort}/api/version");
                return response.IsSuccessStatusCode;
            }
            catch (Exception)
            {
                return false;
            }
        }

        private async Task UpdateLauncherAsync()
        {
            _updateButton.Enabled = false;
            _status.Text = "Проверяю обновления…";

            try
            {
                var json = await Http.GetStringAsync($"http://{_serverIp}:{_httpPort}/api/version");
                using var document = JsonDocument.Parse(json);

                var remoteLauncher = document.RootElement.TryGetProperty("launcher", out var launcher)
                    ? launcher.GetString()
                    : null;

                if (string.IsNullOrEmpty(remoteLauncher))
                {
                    _status.Text = "Сервер не сообщил версию лаунчера";
                    return;
                }

                if (CompareVersions(remoteLauncher, LauncherVersion) <= 0)
                {
                    _status.Text = $"У тебя последняя версия лаунчера ({LauncherVersion})";
                    return;
                }

                _status.Text = $"Скачиваю обновление {remoteLauncher}…";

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
                _status.Text = "Не удалось обновить: " + error.Message;
            }
            finally
            {
                _updateButton.Enabled = true;
            }
        }

        private void RunUpdater(string stagedDir)
        {
            var target = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
            var script = Path.Combine(Path.GetTempPath(), "polygon_updater.bat");

            var lines = new[]
            {
                "@echo off",
                "chcp 65001 >nul",
                "timeout /t 2 /nobreak >nul",
                $"robocopy \"{stagedDir}\" \"{target}\" /E /R:8 /W:2 >nul",
                $"start \"\" \"{Path.Combine(target, "PolygonLauncher.exe")}\"",
                "del \"%~f0\"",
            };

            File.WriteAllLines(script, lines);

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

        // ---------------------------------------------------------------- игра

        private void Play()
        {
            var exe = Path.Combine(GameDir, "GTA5.exe");
            if (!File.Exists(exe))
            {
                _status.Text = "Не найден GTA5.exe";
                return;
            }

            InstallClient();

            try
            {
                Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = GameDir });
                _status.Text = "Игра запущена. Клиент подключится автоматически.";
            }
            catch (Exception error)
            {
                _status.Text = "Не удалось запустить игру: " + error.Message;
            }
        }
    }
}
