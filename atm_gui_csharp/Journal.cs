// 📡 Signals → https://194-242-56-10.sslip.io/m/gh
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;

namespace AtmGui
{
    // The terminal's electronic journal (EJ): a real ATM keeps its own record of
    // every transaction and the receipt it printed, independent of the host's
    // audit log. Here it's in-memory for the session.
    class JournalEntry
    {
        public string Time, Type, Pan, Amount, Result, Receipt;
    }

    static class Journal
    {
        public static readonly List<JournalEntry> Entries = new List<JournalEntry>();

        public static void Add(string type, string pan, string amount, string result, string receipt)
        {
            Entries.Insert(0, new JournalEntry
            {
                Time = DateTime.Now.ToString("HH:mm:ss"),
                Type = type,
                Pan = Mask(pan),
                Amount = amount,
                Result = result,
                Receipt = receipt ?? ""
            });
        }

        static string Mask(string pan) => pan != null && pan.Length >= 4 ? "****" + pan.Substring(pan.Length - 4) : (pan ?? "");
    }

    // A little pop-up that looks like the slip the printer just produced.
    static class Receipt
    {
        public static void Print(string slip)
        {
            var f = new Form
            {
                Text = "Printed receipt",
                ClientSize = new Size(300, 360),
                FormBorderStyle = FormBorderStyle.FixedToolWindow,
                StartPosition = FormStartPosition.CenterParent
            };
            var tb = new TextBox
            {
                Multiline = true,
                ReadOnly = true,
                Dock = DockStyle.Fill,
                Font = new Font("Consolas", 10F),
                BackColor = Color.White,
                ScrollBars = ScrollBars.Vertical,
                Text = (slip ?? "").Replace("\n", "\r\n")
            };
            f.Controls.Add(tb);
            f.Show();
        }
    }

    // The electronic-journal browser: a list of transactions + the selected slip.
    class JournalForm : Form
    {
        public JournalForm()
        {
            Text = "Electronic journal";
            ClientSize = new Size(580, 360);
            StartPosition = FormStartPosition.CenterParent;

            var slip = new TextBox
            {
                Dock = DockStyle.Fill,
                Multiline = true,
                ReadOnly = true,
                Font = new Font("Consolas", 9F),
                ScrollBars = ScrollBars.Vertical,
                BackColor = Color.White
            };
            var lv = new ListView
            {
                Dock = DockStyle.Left,
                Width = 380,
                View = View.Details,
                FullRowSelect = true,
                HideSelection = false
            };
            lv.Columns.Add("Time", 70);
            lv.Columns.Add("Type", 90);
            lv.Columns.Add("Card", 90);
            lv.Columns.Add("Amount", 60);
            lv.Columns.Add("Result", 100);
            foreach (var e in Journal.Entries)
            {
                var it = new ListViewItem(new[] { e.Time, e.Type, e.Pan, e.Amount, e.Result });
                it.Tag = e.Receipt;
                lv.Items.Add(it);
            }
            lv.SelectedIndexChanged += (s, ev) =>
            {
                if (lv.SelectedItems.Count > 0)
                    slip.Text = ((string)(lv.SelectedItems[0].Tag) ?? "").Replace("\n", "\r\n");
            };
            if (lv.Items.Count == 0) slip.Text = "(no transactions yet)";

            Controls.Add(slip);   // fills the remaining space
            Controls.Add(lv);     // docked left (added last -> docked first)
        }
    }
}
