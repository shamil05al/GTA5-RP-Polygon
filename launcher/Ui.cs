using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Windows.Forms;

namespace PolygonLauncher
{
    /// <summary>Панель-карточка со скруглёнными углами и тонкой рамкой.</summary>
    public class CardPanel : Panel
    {
        public int Radius { get; set; } = 12;
        public Color BorderColor { get; set; } = Color.FromArgb(45, 49, 66);
        public Color FillColor { get; set; } = Color.FromArgb(26, 29, 39);

        public CardPanel()
        {
            DoubleBuffered = true;
            BackColor = Color.Transparent;
            SetStyle(ControlStyles.SupportsTransparentBackColor, true);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;

            var rect = new Rectangle(0, 0, Width - 1, Height - 1);
            using var path = Rounded(rect, Radius);
            using var fill = new SolidBrush(FillColor);
            using var border = new Pen(BorderColor);

            e.Graphics.FillPath(fill, path);
            e.Graphics.DrawPath(border, path);

            base.OnPaint(e);
        }

        private static GraphicsPath Rounded(Rectangle rect, int radius)
        {
            var path = new GraphicsPath();
            var diameter = radius * 2;

            path.AddArc(rect.X, rect.Y, diameter, diameter, 180, 90);
            path.AddArc(rect.Right - diameter, rect.Y, diameter, diameter, 270, 90);
            path.AddArc(rect.Right - diameter, rect.Bottom - diameter, diameter, diameter, 0, 90);
            path.AddArc(rect.X, rect.Bottom - diameter, diameter, diameter, 90, 90);

            path.CloseFigure();
            return path;
        }
    }

    /// <summary>Кнопка со скруглёнными углами и подсветкой при наведении.</summary>
    public class RoundButton : Button
    {
        public int Radius { get; set; } = 8;
        public Color NormalColor { get; set; } = Color.FromArgb(38, 43, 56);
        public Color HoverColor { get; set; } = Color.FromArgb(52, 58, 74);
        public Color PressedColor { get; set; } = Color.FromArgb(30, 34, 45);
        public Color BorderColor { get; set; } = Color.FromArgb(56, 62, 80);
        public bool Bold { get; set; }

        private bool _hover;
        private bool _pressed;

        public RoundButton()
        {
            FlatStyle = FlatStyle.Flat;
            FlatAppearance.BorderSize = 0;
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint |
                     ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);

            BackColor = Color.Transparent;
            ForeColor = Color.FromArgb(241, 245, 249);
            Font = new Font("Segoe UI", 9.5f);
        }

        protected override void OnMouseEnter(EventArgs e) { _hover = true; Invalidate(); base.OnMouseEnter(e); }
        protected override void OnMouseLeave(EventArgs e) { _hover = false; _pressed = false; Invalidate(); base.OnMouseLeave(e); }
        protected override void OnMouseDown(MouseEventArgs e) { _pressed = true; Invalidate(); base.OnMouseDown(e); }
        protected override void OnMouseUp(MouseEventArgs e) { _pressed = false; Invalidate(); base.OnMouseUp(e); }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            ApplyRegion();
        }

        /// <summary>
        /// Скругление делаем через Region: углы реально обрезаются, поэтому
        /// под кнопкой видно фон родителя (в том числе градиент баннера).
        /// </summary>
        private void ApplyRegion()
        {
            if (Width <= 0 || Height <= 0) return;

            using var path = Rounded(new Rectangle(0, 0, Width, Height), Radius);
            Region = new Region(path);
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;

            var fill = Enabled
                ? (_pressed ? PressedColor : (_hover ? HoverColor : NormalColor))
                : Color.FromArgb(30, 33, 43);

            using (var brush = new SolidBrush(fill))
                e.Graphics.FillRectangle(brush, ClientRectangle);

            TextRenderer.DrawText(e.Graphics, Text, new Font("Segoe UI", 9.5f,
                    Bold ? FontStyle.Bold : FontStyle.Regular),
                ClientRectangle, Enabled ? ForeColor : Color.FromArgb(100, 110, 130),
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
        }

        protected override void OnPaintBackground(PaintEventArgs e)
        {
            // рисуем фон сами, чтобы не было прямоугольных артефактов
        }

        private static GraphicsPath Rounded(Rectangle rect, int radius)
        {
            var path = new GraphicsPath();
            var diameter = radius * 2;

            path.AddArc(rect.X, rect.Y, diameter, diameter, 180, 90);
            path.AddArc(rect.Right - diameter, rect.Y, diameter, diameter, 270, 90);
            path.AddArc(rect.Right - diameter, rect.Bottom - diameter, diameter, diameter, 0, 90);
            path.AddArc(rect.X, rect.Bottom - diameter, diameter, diameter, 90, 90);

            path.CloseFigure();
            return path;
        }
    }

    /// <summary>Поле ввода в стиле карточки.</summary>
    public class DarkTextBox : TextBox
    {
        public DarkTextBox()
        {
            BorderStyle = BorderStyle.None;
            BackColor = Color.FromArgb(20, 23, 32);
            ForeColor = Color.FromArgb(241, 245, 249);
            Font = new Font("Segoe UI", 10f);
        }
    }

    /// <summary>Панель с полем ввода внутри скруглённой рамки.</summary>
    public class FieldPanel : Panel
    {
        public FieldPanel()
        {
            DoubleBuffered = true;
            BackColor = Color.Transparent;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;

            var rect = new Rectangle(0, 0, Width - 1, Height - 1);
            using var path = Rounded(rect, 8);
            using var fill = new SolidBrush(Color.FromArgb(20, 23, 32));
            using var border = new Pen(Color.FromArgb(45, 49, 66));

            e.Graphics.FillPath(fill, path);
            e.Graphics.DrawPath(border, path);

            base.OnPaint(e);
        }

        private static GraphicsPath Rounded(Rectangle rect, int radius)
        {
            var path = new GraphicsPath();
            var diameter = radius * 2;

            path.AddArc(rect.X, rect.Y, diameter, diameter, 180, 90);
            path.AddArc(rect.Right - diameter, rect.Y, diameter, diameter, 270, 90);
            path.AddArc(rect.Right - diameter, rect.Bottom - diameter, diameter, diameter, 0, 90);
            path.AddArc(rect.X, rect.Bottom - diameter, diameter, diameter, 90, 90);

            path.CloseFigure();
            return path;
        }
    }

    /// <summary>Баннер с градиентом — hero-блок, как в лаунчерах крупных проектов.</summary>
    public class HeroPanel : Panel
    {
        public Color TopColor { get; set; } = Color.FromArgb(45, 34, 22);
        public Color BottomColor { get; set; } = Color.FromArgb(18, 21, 29);
        public Color AccentColor { get; set; } = Color.FromArgb(245, 158, 11);
        public int Radius { get; set; } = 14;

        public HeroPanel()
        {
            DoubleBuffered = true;
            BackColor = Color.Transparent;
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;

            var rect = new Rectangle(0, 0, Width - 1, Height - 1);
            using var path = Rounded(rect, Radius);

            using (var gradient = new LinearGradientBrush(rect, TopColor, BottomColor, 35f))
                e.Graphics.FillPath(gradient, path);

            using (var accent = new SolidBrush(AccentColor))
                e.Graphics.FillRectangle(accent, new Rectangle(0, 24, 4, Height - 48));

            using (var border = new Pen(Color.FromArgb(52, 58, 74)))
                e.Graphics.DrawPath(border, path);

            base.OnPaint(e);
        }

        private static GraphicsPath Rounded(Rectangle rect, int radius)
        {
            var path = new GraphicsPath();
            var diameter = radius * 2;

            path.AddArc(rect.X, rect.Y, diameter, diameter, 180, 90);
            path.AddArc(rect.Right - diameter, rect.Y, diameter, diameter, 270, 90);
            path.AddArc(rect.Right - diameter, rect.Bottom - diameter, diameter, diameter, 0, 90);
            path.AddArc(rect.X, rect.Bottom - diameter, diameter, diameter, 90, 90);

            path.CloseFigure();
            return path;
        }
    }

    /// <summary>Полоса прогресса в стиле лаунчера.</summary>
    public class ProgressBarFlat : Panel
    {
        private int _value;
        private string _caption = "";

        public Color FillColor { get; set; } = Color.FromArgb(245, 158, 11);
        public Color TrackColor { get; set; } = Color.FromArgb(32, 37, 49);
        public Color CaptionColor { get; set; } = Color.FromArgb(241, 245, 249);

        public ProgressBarFlat()
        {
            DoubleBuffered = true;
            BackColor = Color.Transparent;
            Height = 22;
        }

        public int Value
        {
            get => _value;
            set
            {
                _value = Math.Max(0, Math.Min(100, value));
                Invalidate();
            }
        }

        public string Caption
        {
            get => _caption;
            set { _caption = value ?? ""; Invalidate(); }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.SmoothingMode = SmoothingMode.AntiAlias;

            var rect = new Rectangle(0, 0, Width - 1, Height - 1);
            using (var path = Rounded(rect, Height / 2))
            using (var track = new SolidBrush(TrackColor))
                e.Graphics.FillPath(track, path);

            if (_value > 0)
            {
                var filled = Math.Max(Height, Width * _value / 100);
                var fillRect = new Rectangle(0, 0, filled, Height - 1);
                using var path = Rounded(fillRect, Height / 2);
                using var fill = new SolidBrush(FillColor);
                e.Graphics.FillPath(fill, path);
            }

            if (_caption.Length > 0)
            {
                TextRenderer.DrawText(e.Graphics, _caption, new Font("Segoe UI", 8.5f),
                    new Rectangle(0, 0, Width, Height), CaptionColor,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
            }

            base.OnPaint(e);
        }

        private static GraphicsPath Rounded(Rectangle rect, int radius)
        {
            var path = new GraphicsPath();
            var d = Math.Max(2, radius * 2);

            path.AddArc(rect.X, rect.Y, d, d, 180, 90);
            path.AddArc(rect.Right - d, rect.Y, d, d, 270, 90);
            path.AddArc(rect.Right - d, rect.Bottom - d, d, d, 0, 90);
            path.AddArc(rect.X, rect.Bottom - d, d, d, 90, 90);

            path.CloseFigure();
            return path;
        }
    }}
