using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Net.Sockets;
using System.Windows.Forms;

namespace PolygonLauncher
{
    /// <summary>
    /// Минимальный лаунчер: раскладывает клиент в папку игры,
    /// пишет конфиг и запускает GTA.
    /// </summary>
    public class MainForm : Form
    {
        private readonly TextBox _gamePath = new TextBox();
        private readonly TextBox _serverIp = new TextBox();
        private readonly TextBox _serverPort = new TextBox();
        private readonly TextBox _playerName = new TextBox();
        private readonly Label _status = new Label();
        private readonly Label _clientStatus = new Label();
        private readonly Button _playButton = new Button();

        private const string ClientAsi = "polygon_client.asi";

        // файлы клиента: ASI + библиотеки GNS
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

        public MainForm()
        {
            Text = "Polygon RP";
            Width = 640;
            Height = 420;
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            BackColor = Color.FromArgb(15, 17, 23);
            ForeColor = Color.FromArgb(241, 245, 249);
            Font = new Font("Segoe UI", 10f);

            BuildUi();
            LoadSettings();
            RefreshClientStatus();
            CheckServer();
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

            Controls.Add(title);
            Controls.Add(subtitle);

            AddRow("Папка с игрой", _gamePath, 100, 320);
            AddButton("Обзор…", 24 + 320 + 8, 100, 90, ChooseFolder);

            AddRow("Сервер", _serverIp, 150, 170);
            AddLabel("Порт", 24 + 130 + 170 + 12, 152);
            _serverPort.SetBounds(24 + 130 + 170 + 60, 150, 90, 26);
            _serverPort.BackColor = Color.FromArgb(26, 29, 39);
            _serverPort.ForeColor = Color.FromArgb(241, 245, 249);
            _serverPort.BorderStyle = BorderStyle.FixedSingle;
            Controls.Add(_serverPort);

            AddRow("Ник", _playerName, 200, 240);

            _clientStatus.SetBounds(26, 250, 560, 22);
            _clientStatus.ForeColor = Color.FromArgb(148, 163, 184);
            Controls.Add(_clientStatus);

            var installButton = new Button
            {
                Text = "Установить клиент",
                Left = 26,
                Top = 285,
                Width = 170,
                Height = 34,
                BackColor = Color.FromArgb(38, 43, 56),
                ForeColor = Color.FromArgb(241, 245, 249),
                FlatStyle = FlatStyle.Flat,
            };
            installButton.Click += (_, _) => InstallClient();
            Controls.Add(installButton);

            _playButton.Text = "ИГРАТЬ";
            _playButton.SetBounds(210, 285, 200, 34);
            _playButton.BackColor = Color.FromArgb(245, 158, 11);
            _playButton.ForeColor = Color.FromArgb(15, 17, 23);
            _playButton.FlatStyle = FlatStyle.Flat;
            _playButton.Font = new Font("Segoe UI", 11f, FontStyle.Bold);
            _playButton.Click += (_, _) => Play();
            Controls.Add(_playButton);

            _status.SetBounds(26, 335, 560, 40);
            _status.ForeColor = Color.FromArgb(148, 163, 184);
            Controls.Add(_status);
        }

        private void AddRow(string caption, TextBox box, int top, int width)
        {
            AddLabel(caption, 26, top + 2);
            box.SetBounds(24 + 130, top, width, 26);
            box.BackColor = Color.FromArgb(26, 29, 39);
            box.ForeColor = Color.FromArgb(241, 245, 249);
            box.BorderStyle = BorderStyle.FixedSingle;
            Controls.Add(box);
        }

        private void AddLabel(string text, int left, int top)
        {
            var label = new Label
            {
                Text = text,
                Left = left,
                Top = top,
                Width = 120,
                ForeColor = Color.FromArgb(148, 163, 184),
            };
            Controls.Add(label);
        }

        private void AddButton(string text, int left, int top, int width, Action action)
        {
            var button = new Button
            {
                Text = text,
                Left = left,
                Top = top,
                Width = width,
                Height = 26,
                BackColor = Color.FromArgb(38, 43, 56),
                ForeColor = Color.FromArgb(241, 245, 249),
                FlatStyle = FlatStyle.Flat,
            };
            button.Click += (_, _) => action();
            Controls.Add(button);
        }

        // ------------------------------------------------------------ настройки

        private static string SettingsPath =>
            Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "launcher.ini");

        private void LoadSettings()
        {
            var gamePath = @"D:\Games\Grand Theft Auto V Legacy";

            if (File.Exists(SettingsPath))
            {
                foreach (var line in File.ReadAllLines(SettingsPath))
                {
                    var parts = line.Split('=', 2);
                    if (parts.Length != 2) continue;

                    switch (parts[0].Trim())
                    {
                        case "GamePath": gamePath = parts[1].Trim(); break;
                        case "ServerIp": _serverIp.Text = parts[1].Trim(); break;
                        case "ServerPort": _serverPort.Text = parts[1].Trim(); break;
                        case "Name": _playerName.Text = parts[1].Trim(); break;
                    }
                }
            }

            _gamePath.Text = gamePath;
            if (_serverIp.Text.Length == 0) _serverIp.Text = "127.0.0.1";
            if (_serverPort.Text.Length == 0) _serverPort.Text = "4499";
            if (_playerName.Text.Length == 0)
                _playerName.Text = Environment.UserName;
        }

        private void SaveSettings()
        {
            File.WriteAllLines(SettingsPath, new[]
            {
                "GamePath=" + _gamePath.Text.Trim(),
                "ServerIp=" + _serverIp.Text.Trim(),
                "ServerPort=" + _serverPort.Text.Trim(),
                "Name=" + _playerName.Text.Trim(),
            });
        }

        // -------------------------------------------------------------- действия

        private void ChooseFolder()
        {
            using var dialog = new FolderBrowserDialog { Description = "Папка с GTA5.exe" };
            if (dialog.ShowDialog() != DialogResult.OK) return;

            _gamePath.Text = dialog.SelectedPath;
            SaveSettings();
            RefreshClientStatus();
        }

        private string PayloadDir => Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "payload");

        private void InstallClient()
        {
            var gamePath = _gamePath.Text.Trim();

            if (!File.Exists(Path.Combine(gamePath, "GTA5.exe")))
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
                    File.Copy(source, Path.Combine(gamePath, name), true);
                    copied++;
                }
                catch (Exception)
                {
                    failed++;
                }
            }

            // конфиг клиента
            try
            {
                File.WriteAllLines(Path.Combine(gamePath, "Polygon.ini"), new[]
                {
                    "; Polygon RP - настройки клиента",
                    "ServerIp=" + _serverIp.Text.Trim(),
                    "ServerPort=" + _serverPort.Text.Trim(),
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
                ? $"Клиент установлен: {copied} файлов"
                : $"Установлено {copied}, ошибок {failed}. Закрой игру и повтори.";
        }

        private void RefreshClientStatus()
        {
            var gamePath = _gamePath.Text.Trim();
            var asiPath = Path.Combine(gamePath, ClientAsi);

            if (!File.Exists(Path.Combine(gamePath, "GTA5.exe")))
            {
                _clientStatus.Text = "клиент: папка игры не выбрана";
                _clientStatus.ForeColor = Color.FromArgb(148, 163, 184);
                return;
            }

            if (!File.Exists(asiPath) || !File.Exists(Path.Combine(PayloadDir, ClientAsi)))
            {
                _clientStatus.Text = "клиент: не установлен";
                _clientStatus.ForeColor = Color.FromArgb(239, 68, 68);
                return;
            }

            var installed = new FileInfo(asiPath);
            var source = new FileInfo(Path.Combine(PayloadDir, ClientAsi));

            if (installed.Length == source.Length && installed.LastWriteTime >= source.LastWriteTime)
            {
                _clientStatus.Text = "клиент: актуален";
                _clientStatus.ForeColor = Color.FromArgb(34, 197, 94);
            }
            else
            {
                _clientStatus.Text = "клиент: устарел — нажми «Установить клиент»";
                _clientStatus.ForeColor = Color.FromArgb(245, 158, 11);
            }
        }

        private void Play()
        {
            var gamePath = _gamePath.Text.Trim();
            var exe = Path.Combine(gamePath, "GTA5.exe");

            if (!File.Exists(exe))
            {
                _status.Text = "Не найден GTA5.exe";
                return;
            }

            InstallClient();

            try
            {
                Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = gamePath });
                _status.Text = "Игра запущена. Клиент подключится автоматически.";
            }
            catch (Exception error)
            {
                _status.Text = "Не удалось запустить игру: " + error.Message;
            }
        }

        private void CheckServer()
        {
            var host = _serverIp.Text.Trim();
            if (!int.TryParse(_serverPort.Text.Trim(), out var port)) return;

            try
            {
                using var client = new UdpClient();
                client.Client.ReceiveTimeout = 500;
                client.Connect(host, port);
                client.Send(new byte[] { 0 }, 1);

                _status.Text = $"Сервер {host}:{port} доступен";
            }
            catch (Exception)
            {
                _status.Text = $"Сервер {host}:{port} не отвечает";
            }
        }
    }
}
