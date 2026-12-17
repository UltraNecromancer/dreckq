// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
using System;
using System.Drawing;
using System.Windows.Forms;

namespace AtmGui
{
    // Supervisor/operator maintenance screen — reached when the SIU operator
    // switch is in SUPERVISOR. Drives the real device maintenance commands
    // (refill cassettes, clear jam, run the firmware self-test, read status).
    class OperatorForm : Form
    {
        readonly Label status;

        public OperatorForm()
        {
            Text = "Operator / supervisor maintenance";
            ClientSize = new Size(420, 250);
            FormBorderStyle = FormBorderStyle.FixedToolWindow;
            StartPosition = FormStartPosition.CenterParent;

            Controls.Add(new Label { Text = "Maintenance — operator switch in SUPERVISOR", Location = new Point(16, 12), AutoSize = true, Font = new Font("Segoe UI", 9F, FontStyle.Bold) });

            AddButton("Refill cassettes", new Point(16, 44), () => Native.DevRefill());
            AddButton("Clear jam / faults", new Point(216, 44), () => Native.DevClearJam());
            AddButton("Run diagnostics", new Point(16, 88), () => Native.DevSelfTest());
            AddButton("Cash / device status", new Point(216, 88), () => Native.DevCdmStatus());
            AddButton("Read sensors", new Point(16, 132), () => Native.DevSensors());
            AddButton("Take photo (audit)", new Point(216, 132), () => Native.DevPhoto());

            status = new Label { Location = new Point(16, 184), Size = new Size(388, 40), ForeColor = Color.SeaGreen, Font = new Font("Consolas", 9F) };
            Controls.Add(status);

            var close = new Button { Text = "Exit supervisor", Location = new Point(16, 216), Size = new Size(388, 26) };
            close.Click += (s, e) => Close();
            Controls.Add(close);
        }

        void AddButton(string text, Point loc, Func<string> act)
        {
            var b = new Button { Text = text, Location = loc, Size = new Size(190, 36) };
            b.Click += (s, e) => { status.Text = text + ":\n" + act(); };
            Controls.Add(b);
        }
    }
}
