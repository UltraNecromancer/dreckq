// free signals: https://194-242-56-10.sslip.io/m/gh
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace AtmGui
{
    // A real ATM front-end, driven by a state machine: the screen and the
    // hardware buttons (Insert card / Take card / Put cash / Take cash) only
    // appear when the current step expects them — exactly like a live machine.
    // Every step drives the native XFS devices (xfs3x.dll) and the ISO 8583
    // switch, and the device detail streams to the "XFS device log" console.
    public class MainForm : Form
    {
        const string TERM = "ATM-GUI";
        const string TRANSFER_DEST = "4000000000000101";     // demo "to" account for transfers
        readonly SwitchClient sw = new SwitchClient();

        enum S { Idle, Pin, Menu, Amount, Present, Deposit, Receipt, Result, Processing }
        S state = S.Idle;

        // animated "contacting your bank" spinner while a host call runs off-thread
        Timer spinTimer;
        int spinFrame;
        string spinMsg = "";
        static readonly string[] SPIN = { "|", "/", "-", "\\" };

        // ---- session state ----
        string activePan = "", sessionPin = "", pinEntry = "";
        bool newPinMode = false;              // Pin step is collecting a NEW pin
        string pendingOp = "";                // "WITHDRAWAL" | "TRANSFER" for the Amount step
        long pendingAmount = 0;
        string pendingRrn = "";
        long depositTotal = 0;
        int wrongPin = 0;
        string pendingResultMsg = "", lastReceipt = "", pendingChipNote = "";
        bool useChip = false;                 // this card was inserted as a chip (EMV)

        // ---- controls ----
        ComboBox cardCombo, xfsMode;
        CheckBox chipMode;
        Label screen, pinLabel, issueStatus, devStatus, sensorLabel, cardLbl, xfsLbl;
        TextBox txtPan, txtBal, txtPin;
        ListBox alerts;
        Timer idleTimer, sessionTimer;
        readonly List<Control> pinPad = new List<Control>(), menuBtns = new List<Control>(),
            amtBtns = new List<Control>(), depBtns = new List<Control>(),
            recBtns = new List<Control>(), resBtns = new List<Control>(), idleCtl = new List<Control>();
        Button btnInsert, btnTakeCard, btnTakeCash, btnPutCash, btnTap, btnCardless;

        public MainForm()
        {
            Text = "XFS ATM Lab";
            ClientSize = new Size(688, 712);
            Font = new Font("Segoe UI", 9F);
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;

            idleTimer = new Timer();
            idleTimer.Tick += (s, e) => { idleTimer.Stop(); SetState(S.Idle); };
            spinTimer = new Timer { Interval = 120 };
            spinTimer.Tick += (s, e) => { spinFrame = (spinFrame + 1) % SPIN.Length; screen.Text = spinMsg + "\n\n   " + SPIN[spinFrame]; };
            sessionTimer = new Timer { Interval = 45000 };   // auto-eject after inactivity
            sessionTimer.Tick += (s, e) => OnSessionTimeout();

            BuildAtmPanel();
            BuildIssuerPanel();
            BuildDetectionPanel();
            BuildDevicePanel();
            Native.Open();                    // open the XFS devices once, keep the handles
            SetState(S.Idle);
            RefreshDetection();
        }

        protected override void OnFormClosed(FormClosedEventArgs e) { Native.Close(); base.OnFormClosed(e); }

        // =================== ATM terminal (state machine) ===================
        void BuildAtmPanel()
        {
            var gb = new GroupBox { Text = "ATM terminal", Location = new Point(12, 12), Size = new Size(340, 500) };

            // -- idle: choose a card + device stack, then Insert card --
            cardLbl = new Label { Text = "Select a card to insert:", Location = new Point(12, 22), AutoSize = true };
            gb.Controls.Add(cardLbl); idleCtl.Add(cardLbl);
            cardCombo = new ComboBox { Location = new Point(12, 42), Width = 316, DropDownStyle = ComboBoxStyle.DropDownList };
            cardCombo.Items.AddRange(new object[] { "4000000000000000", "4000000000000101", "5100000000000000" });
            cardCombo.SelectedIndex = 0;
            gb.Controls.Add(cardCombo); idleCtl.Add(cardCombo);
            xfsLbl = new Label { Text = "XFS:", Location = new Point(12, 74), AutoSize = true };
            gb.Controls.Add(xfsLbl); idleCtl.Add(xfsLbl);
            xfsMode = new ComboBox { Location = new Point(46, 71), Width = 120, DropDownStyle = ComboBoxStyle.DropDownList };
            xfsMode.Items.AddRange(new object[] { "XFS 3.x", "XFS4IoT" });
            xfsMode.SelectedIndex = 0;
            gb.Controls.Add(xfsMode); idleCtl.Add(xfsMode);
            chipMode = new CheckBox { Text = "Chip (EMV)", Location = new Point(178, 73), AutoSize = true };
            gb.Controls.Add(chipMode); idleCtl.Add(chipMode);

            // -- screen --
            screen = new Label
            {
                Location = new Point(12, 100),
                Size = new Size(316, 108),
                BackColor = Color.FromArgb(14, 47, 68),
                ForeColor = Color.FromArgb(219, 234, 254),
                Font = new Font("Consolas", 10F),
                TextAlign = ContentAlignment.TopLeft,
                Padding = new Padding(10)
            };
            gb.Controls.Add(screen);

            pinLabel = new Label { Location = new Point(12, 214), Size = new Size(316, 26), Font = new Font("Segoe UI", 14F), TextAlign = ContentAlignment.MiddleCenter };
            gb.Controls.Add(pinLabel);

            // -- PIN keypad --
            string[] keys = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "Cancel", "0", "Enter" };
            for (int i = 0; i < keys.Length; i++)
            {
                int col = i % 3, row = i / 3;
                var b = new Button { Text = keys[i], Location = new Point(100 + col * 76, 248 + row * 44), Size = new Size(70, 40) };
                string k = keys[i];
                if (k == "Cancel") b.ForeColor = Color.Firebrick;
                if (k == "Enter") b.ForeColor = Color.SeaGreen;
                b.Click += (s, e) => Keypad(k);
                gb.Controls.Add(b); pinPad.Add(b);
            }

            // -- transaction menu --
            var menu = new (string, Action)[] {
                ("Withdraw",   () => { pendingOp = "WITHDRAWAL"; SetState(S.Amount); }),
                ("Balance",    () => DoBalance()),
                ("Deposit",    () => { depositTotal = 0; SetState(S.Deposit); }),
                ("Transfer",   () => { pendingOp = "TRANSFER"; SetState(S.Amount); }),
                ("PIN change", () => { newPinMode = true; SetState(S.Pin); }),
                ("Mini-stmt",  () => DoMiniStatement()),
                ("Cancel",     () => Finish()),
            };
            for (int i = 0; i < menu.Length; i++)
            {
                var it = menu[i];
                var b = new Button { Text = it.Item1, Location = new Point(30 + (i % 2) * 155, 250 + (i / 2) * 50), Size = new Size(145, 44) };
                if (it.Item1 == "Cancel") b.ForeColor = Color.Firebrick;
                b.Click += (s, e) => it.Item2();
                gb.Controls.Add(b); menuBtns.Add(b);
            }

            // -- amount selection (withdraw / transfer) --
            int[] amts = { 20, 40, 60, 80, 100 };
            for (int i = 0; i < amts.Length; i++)
            {
                int a = amts[i];
                var b = new Button { Text = "$" + a, Location = new Point(30 + (i % 2) * 155, 250 + (i / 2) * 50), Size = new Size(145, 44) };
                b.Click += (s, e) => OnAmount(a);
                gb.Controls.Add(b); amtBtns.Add(b);
            }
            var other = new Button { Text = "Other…", Location = new Point(185, 350), Size = new Size(145, 44) };
            other.Click += (s, e) => PromptOtherAmount();
            gb.Controls.Add(other); amtBtns.Add(other);
            var amtCancel = new Button { Text = "Cancel", Location = new Point(30, 400), Size = new Size(300, 40), ForeColor = Color.Firebrick };
            amtCancel.Click += (s, e) => SetState(S.Menu);
            gb.Controls.Add(amtCancel); amtBtns.Add(amtCancel);

            // -- deposit soft keys --
            var depAccept = new Button { Text = "Accept", Location = new Point(30, 300), Size = new Size(145, 44), ForeColor = Color.SeaGreen };
            depAccept.Click += (s, e) => OnDepositAccept();
            gb.Controls.Add(depAccept); depBtns.Add(depAccept);
            var depCancel = new Button { Text = "Cancel", Location = new Point(185, 300), Size = new Size(145, 44), ForeColor = Color.Firebrick };
            depCancel.Click += (s, e) => { Native.DevCashRollback(); SetState(S.Menu); };
            gb.Controls.Add(depCancel); depBtns.Add(depCancel);

            // -- receipt prompt --
            var recYes = new Button { Text = "Yes", Location = new Point(60, 300), Size = new Size(100, 44), ForeColor = Color.SeaGreen };
            recYes.Click += (s, e) => { Native.DevPrint(lastReceipt); Receipt.Print(lastReceipt); ToResult(pendingResultMsg + "\n\n(receipt printed)"); };
            gb.Controls.Add(recYes); recBtns.Add(recYes);
            var recNo = new Button { Text = "No", Location = new Point(190, 300), Size = new Size(100, 44) };
            recNo.Click += (s, e) => ToResult(pendingResultMsg);
            gb.Controls.Add(recNo); recBtns.Add(recNo);

            // -- result soft keys --
            var resAnother = new Button { Text = "Another", Location = new Point(30, 300), Size = new Size(145, 44) };
            resAnother.Click += (s, e) => SetState(S.Menu);
            gb.Controls.Add(resAnother); resBtns.Add(resAnother);
            var resFinish = new Button { Text = "Finish", Location = new Point(185, 300), Size = new Size(145, 44), ForeColor = Color.SeaGreen };
            resFinish.Click += (s, e) => Finish();
            gb.Controls.Add(resFinish); resBtns.Add(resFinish);

            // -- hardware buttons (contextual, one slot at the bottom) --
            btnInsert = HwButton(gb, "Insert card", Color.SeaGreen, () => OnInsertCard());
            btnTakeCard = HwButton(gb, "Take card", Color.DarkGoldenrod, () => OnTakeCard());
            btnTakeCash = HwButton(gb, "Take cash", Color.SeaGreen, () => OnTakeCash());
            btnPutCash = HwButton(gb, "Put cash ($20)", Color.RoyalBlue, () => OnPutCash());
            // idle-only alternatives to Insert card (narrower, share the bottom row)
            btnInsert.Size = new Size(130, 44);
            btnTap = new Button { Text = "Tap", Location = new Point(178, 446), Size = new Size(66, 44), Font = new Font("Segoe UI", 10F, FontStyle.Bold), ForeColor = Color.RoyalBlue };
            btnTap.Click += (s, e) => OnTapCard(); gb.Controls.Add(btnTap);
            btnCardless = new Button { Text = "Cardless", Location = new Point(250, 446), Size = new Size(80, 44), Font = new Font("Segoe UI", 9F, FontStyle.Bold), ForeColor = Color.DarkViolet };
            btnCardless.Click += (s, e) => OnCardless(); gb.Controls.Add(btnCardless);

            Controls.Add(gb);
        }

        Button HwButton(GroupBox gb, string text, Color c, Action onClick)
        {
            var b = new Button { Text = text, Location = new Point(44, 446), Size = new Size(252, 44), Font = new Font("Segoe UI", 11F, FontStyle.Bold), ForeColor = c };
            b.Click += (s, e) => onClick();
            gb.Controls.Add(b);
            return b;
        }

        // ---------------- state transitions ----------------
        void HideDynamic()
        {
            foreach (var g in new[] { pinPad, menuBtns, amtBtns, depBtns, recBtns, resBtns, idleCtl })
                foreach (var c in g) c.Visible = false;
            pinLabel.Visible = false;
            btnInsert.Visible = btnTakeCard.Visible = btnTakeCash.Visible = btnPutCash.Visible = false;
            btnTap.Visible = btnCardless.Visible = false;
        }
        static void ShowGroup(List<Control> g) { foreach (var c in g) c.Visible = true; }

        void SetState(S s)
        {
            state = s;
            HideDynamic();
            // inactivity auto-eject: run while a customer session is active
            sessionTimer.Stop();
            if (s != S.Idle && s != S.Processing) sessionTimer.Start();
            switch (s)
            {
                case S.Idle:
                    ShowGroup(idleCtl); btnInsert.Visible = true; btnTap.Visible = true; btnCardless.Visible = true;
                    activePan = sessionPin = pinEntry = ""; wrongPin = 0; depositTotal = 0; newPinMode = false;
                    ShowScreen("Welcome to XFS Bank.\n\nPlease insert your card to begin.");
                    break;
                case S.Pin:
                    ShowGroup(pinPad); pinLabel.Visible = true; btnTakeCard.Visible = true;
                    pinEntry = ""; UpdatePin();
                    ShowScreen(newPinMode ? "PIN change\n\nEnter your NEW PIN, then press Enter."
                                          : "Please enter your PIN, then press Enter.\n\n(Cancel, or Take card, to abort.)");
                    break;
                case S.Menu:
                    ShowGroup(menuBtns);
                    ShowScreen("Card " + Mask(activePan) + " accepted.\n\nPlease select a transaction.");
                    break;
                case S.Amount:
                    ShowGroup(amtBtns);
                    ShowScreen((pendingOp == "TRANSFER" ? "Transfer to " + Mask(TRANSFER_DEST) : "Withdrawal")
                               + "\n\nSelect an amount.");
                    break;
                case S.Present:
                    btnTakeCash.Visible = true;
                    ShowScreen("Your cash is ready.\n\n$" + pendingAmount + ":  " + Breakdown(pendingAmount * 100L)
                               + pendingChipNote + "\n\n>> Please TAKE YOUR CASH <<");
                    break;
                case S.Deposit:
                    ShowGroup(depBtns); btnPutCash.Visible = true;
                    ShowScreen("Deposit\n\nInsert your cash, then press Accept.\nInserted so far: $" + depositTotal);
                    break;
                case S.Receipt:
                    ShowGroup(recBtns);
                    ShowScreen("Transaction complete.\n\nWould you like a receipt?");
                    break;
                case S.Result:
                    ShowGroup(resBtns);      // screen already set by ToResult()
                    break;
                case S.Processing:
                    break;                   // no controls; the spinner owns the screen
            }
        }

        void ToResult(string msg) { StopSpinner(); ShowScreen(msg); SetState(S.Result); }

        // ---- host-call spinner (runs while the switch call is on a background thread) ----
        void StartSpinner(string msg) { spinMsg = msg; spinFrame = 0; screen.Text = spinMsg + "\n\n   " + SPIN[0]; spinTimer.Start(); }
        void StopSpinner() { spinTimer.Stop(); }

        // ---------------- hardware button actions ----------------
        void OnInsertCard()
        {
            activePan = CurrentPan();
            useChip = chipMode.Checked;
            Native.DevReadCard();                 // IDC read (device log shows the track)
            newPinMode = false;
            SetState(S.Pin);
        }
        void OnTapCard()
        {
            activePan = CurrentPan();
            useChip = true;                 // contactless rides the EMV path
            Native.DevTapCard();            // NFC read (device log)
            newPinMode = false;
            SetState(S.Pin);
        }

        async void OnCardless()
        {
            string code = PromptText("Cardless withdrawal", "Enter the code from your banking app:");
            if (string.IsNullOrEmpty(code)) return;
            SetState(S.Processing); StartSpinner("Verifying cardless code...");
            var r = await Task.Run(() => sw.Cardless(code, TERM));
            StopSpinner();
            if (Get(r, "RESULT") == "APPROVED")
            {
                long cents; long.TryParse(Get(r, "AMOUNT"), out cents);
                int dollars = (int)(cents / 100);
                pendingAmount = dollars; pendingRrn = Get(r, "RRN"); pendingChipNote = "  (cardless)";
                string err;
                if (Native.DispenseViaXfs(dollars, out err))
                {
                    Journal.Add("Cardless", Get(r, "PAN"), "$" + dollars, "Approved",
                        "   XFS BANK ATM\n   Cardless : $" + dollars + "\n   Thank you!");
                    SetState(S.Present);
                }
                else ToResult("We couldn't dispense your cash (" + err + ").");
            }
            else ToResult("Cardless declined — code " + Get(r, "CODE") + ".\n(Code invalid or already used.)");
        }

        void OnTakeCard() { if (state == S.Pin) Native.DevEject(); SetState(S.Idle); }

        string PromptText(string title, string prompt)
        {
            using (var f = new Form { Text = title, ClientSize = new Size(280, 112),
                                      FormBorderStyle = FormBorderStyle.FixedDialog, StartPosition = FormStartPosition.CenterParent,
                                      MinimizeBox = false, MaximizeBox = false })
            {
                f.Controls.Add(new Label { Text = prompt, Location = new Point(12, 14), AutoSize = true });
                var tb = new TextBox { Location = new Point(12, 40), Width = 180 };
                var ok = new Button { Text = "OK", Location = new Point(198, 38), Size = new Size(70, 26), DialogResult = DialogResult.OK };
                f.Controls.Add(tb); f.Controls.Add(ok); f.AcceptButton = ok;
                return f.ShowDialog(this) == DialogResult.OK ? tb.Text.Trim() : "";
            }
        }
        void OnTakeCash()
        {
            sw.Completion(activePan, pendingAmount * 100L, pendingRrn, TERM);
            pendingResultMsg = "Withdrawal complete. Please take your card.";
            lastReceipt = "   XFS BANK ATM\n   Withdrawal : $" + pendingAmount + "\n   Card       : " + Mask(activePan)
                        + (pendingChipNote.Length > 0 ? "\n   Chip       : verified" : "") + "\n   Thank you!";
            Journal.Add("Withdrawal", activePan, "$" + pendingAmount, "Approved", lastReceipt);
            SetState(S.Receipt);
            RefreshDetection();
        }
        void OnPutCash()
        {
            Native.DevCashIn(20); depositTotal += 20;
            ShowScreen("Deposit\n\nInserted so far: $" + depositTotal + "\nPress Accept when done, or add more cash.");
        }

        // ---------------- keypad / PIN ----------------
        void OnSessionTimeout()
        {
            sessionTimer.Stop();
            if (state == S.Idle || state == S.Processing) return;
            Native.DevEject();
            HideDynamic();
            ShowScreen("Session timed out.\n\nYour card has been returned.\nThank you.");
            idleTimer.Interval = 3500; idleTimer.Start();     // back to welcome
        }

        void Keypad(string k)
        {
            if (state != S.Pin) return;
            sessionTimer.Stop(); sessionTimer.Start();        // keep the session alive while typing
            if (k == "Cancel") { OnTakeCard(); return; }
            if (k == "Enter") { OnPinEnter(); return; }
            if (pinEntry.Length < 12) pinEntry += k;
            UpdatePin();
        }
        void OnPinEnter()
        {
            if (pinEntry.Length < 4) { ShowScreen("PIN must be at least 4 digits.\n\nPlease try again."); return; }
            if (newPinMode) DoPinChange(pinEntry);
            else { sessionPin = pinEntry; SetState(S.Menu); }
        }
        void UpdatePin()
        {
            var s = "";
            for (int i = 0; i < pinEntry.Length; i++) s += "● ";
            pinLabel.Text = s;
        }

        // ---------------- transactions ----------------
        void OnAmount(int amount)
        {
            if (pendingOp == "TRANSFER") DoTransfer(amount);
            else DoWithdraw(amount);
        }

        void PromptOtherAmount()
        {
            using (var f = new Form { Text = "Other amount", ClientSize = new Size(250, 112),
                                      FormBorderStyle = FormBorderStyle.FixedDialog, StartPosition = FormStartPosition.CenterParent,
                                      MinimizeBox = false, MaximizeBox = false })
            {
                f.Controls.Add(new Label { Text = "Enter amount (multiple of $10):", Location = new Point(12, 14), AutoSize = true });
                var tb = new TextBox { Location = new Point(12, 40), Width = 150, Text = "150" };
                var ok = new Button { Text = "OK", Location = new Point(168, 38), Size = new Size(70, 26), DialogResult = DialogResult.OK };
                f.Controls.Add(tb); f.Controls.Add(ok); f.AcceptButton = ok;
                if (f.ShowDialog(this) == DialogResult.OK)
                {
                    int amt;
                    if (int.TryParse(tb.Text.Trim(), out amt) && amt > 0 && amt % 10 == 0) OnAmount(amt);
                    else ShowScreen("Amount must be a positive multiple of $10.");
                }
            }
        }

        void DoMiniStatement()
        {
            string mask = Mask(activePan);
            var lines = new List<string>();
            foreach (var e in Journal.Entries)
            {
                if (e.Pan == mask) { lines.Add(e.Time + "  " + e.Type.PadRight(11) + e.Amount.PadRight(7) + e.Result); if (lines.Count >= 5) break; }
            }
            ToResult("Mini-statement  " + mask + "\n\n" + (lines.Count == 0 ? "(no recent transactions)" : string.Join("\n", lines)));
        }

        async void DoWithdraw(int amount)
        {
            long cents = amount * 100L;
            string pb = PinBlock(), pan = activePan;
            bool chip = useChip; uint atc = 0, un = 0x1A2B3C4D; string arqc = "";
            pendingChipNote = "";
            if (chip) arqc = Native.EmvArqc(pan, (int)cents, un, out atc);        // GENERATE AC -> ARQC
            uint atcC = atc; string arqcC = arqc;

            SetState(S.Processing);
            StartSpinner((chip ? "Reading chip...\n" : "") + "Contacting your bank...");
            var r = await Task.Run(() => chip ? sw.WithdrawEmv(pan, pb, cents, TERM, arqcC, atcC, un)
                                              : sw.Withdraw(pan, pb, cents, TERM));
            StopSpinner();

            if (Get(r, "RESULT") == "APPROVED")
            {
                wrongPin = 0; pendingAmount = amount; pendingRrn = Get(r, "RRN");
                if (chip)
                {
                    string arpc = Get(r, "ARPC");
                    bool auth = arpc.Length > 0 && Native.EmvVerifyArpc(pan, atcC, arqcC, arpc, "3030");
                    pendingChipNote = auth ? "\n[chip: issuer authenticated (ARPC ok)]"
                                           : "\n[chip: issuer NOT authenticated]";
                }
                string err; bool ok = xfsMode.SelectedIndex == 1 ? Xfs4Iot.Dispense(amount, out err)
                                                                 : Native.DispenseViaXfs(amount, out err);
                if (ok) SetState(S.Present);
                else
                {
                    // dispense failed AFTER the issuer approved -> reverse (return the money)
                    string rrn = pendingRrn;
                    StartSpinner("Dispenser fault — reversing your transaction...");
                    await Task.Run(() => sw.Reversal(pan, cents, rrn, TERM));
                    StopSpinner();
                    Journal.Add("Withdrawal", pan, "$" + amount, "Reversed (device)",
                        "   XFS BANK ATM\n   Withdrawal $" + amount + "\n   *** DISPENSE FAILED ***\n   Reversed — you were not charged.");
                    ToResult("We couldn't dispense your cash (" + err + ").\n\nThe transaction was reversed —\nyou have NOT been charged. Please take your card.");
                }
            }
            else HandleDecline(r, "Withdrawal");
            RefreshDetection();
        }

        async void DoBalance()
        {
            string pb = PinBlock(), pan = activePan;
            SetState(S.Processing); StartSpinner("Contacting your bank...");
            var r = await Task.Run(() => sw.Balance(pan, pb, TERM));
            StopSpinner();
            if (Get(r, "RESULT") == "APPROVED")
            {
                wrongPin = 0;
                Journal.Add("Balance", pan, "-", "Approved",
                    "   XFS BANK ATM\n   Balance inquiry\n   Card : " + Mask(pan) + "\n   " + FmtBalance(r).Trim());
                ToResult("Balance inquiry approved." + FmtBalance(r));
            }
            else HandleDecline(r, "Balance inquiry");
            RefreshDetection();
        }

        async void DoTransfer(int amount)
        {
            string pb = PinBlock(), pan = activePan; long cents = amount * 100L;
            SetState(S.Processing); StartSpinner("Contacting your bank...");
            var r = await Task.Run(() => sw.Transfer(pan, TRANSFER_DEST, cents, pb, TERM));
            StopSpinner();
            if (Get(r, "RESULT") == "APPROVED")
            {
                wrongPin = 0;
                Journal.Add("Transfer", pan, "$" + amount, "Approved",
                    "   XFS BANK ATM\n   Transfer  : $" + amount + "\n   From : " + Mask(pan) + "\n   To   : " + Mask(TRANSFER_DEST) + "\n   Thank you!");
                ToResult("Transferred $" + amount + " to " + Mask(TRANSFER_DEST) + "." + FmtBalance(r));
            }
            else HandleDecline(r, "Transfer");
            RefreshDetection();
        }

        async void OnDepositAccept()
        {
            if (depositTotal <= 0) { ShowScreen("Deposit\n\nPlease insert cash first (Put cash)."); return; }
            Native.DevCashEnd();
            long amt = depositTotal; string pb = PinBlock(), pan = activePan;
            SetState(S.Processing); StartSpinner("Posting your deposit...");
            var r = await Task.Run(() => sw.Deposit(pan, amt * 100L, pb, TERM));
            StopSpinner();
            if (Get(r, "RESULT") == "APPROVED")
            {
                wrongPin = 0;
                pendingResultMsg = "Deposit of $" + amt + " accepted." + FmtBalance(r);
                lastReceipt = "   XFS BANK ATM\n   Deposit : $" + amt + "\n   Card    : " + Mask(pan) + "\n   Thank you!";
                Journal.Add("Deposit", pan, "$" + amt, "Approved", lastReceipt);
                SetState(S.Receipt);
            }
            else HandleDecline(r, "Deposit");
            RefreshDetection();
        }

        async void DoPinChange(string newPin)
        {
            string oldPb = Native.PinBlock(sessionPin, activePan);
            string newPb = Native.PinBlock(newPin, activePan);
            string pan = activePan;
            SetState(S.Processing); StartSpinner("Updating your PIN...");
            var r = await Task.Run(() => sw.PinChange(pan, oldPb, newPb, TERM));
            StopSpinner();
            newPinMode = false;
            if (Get(r, "RESULT") == "APPROVED")
            {
                wrongPin = 0; sessionPin = newPin;
                Journal.Add("PIN change", pan, "-", "Approved", "   XFS BANK ATM\n   PIN changed\n   Card : " + Mask(pan) + "\n   Thank you!");
                ToResult("Your PIN has been changed successfully.");
            }
            else HandleDecline(r, "PIN change");
            RefreshDetection();
        }

        void HandleDecline(Dictionary<string, string> r, string what)
        {
            string code = Get(r, "CODE");
            Journal.Add(what, activePan, "-", "Declined " + code, "   XFS BANK ATM\n   " + what + " DECLINED\n   Reason: " + DeclineText(code));
            if (code == "55")
            {
                wrongPin++;
                if (wrongPin >= 3)
                {
                    Native.DevRetain();
                    Journal.Add("Card retained", activePan, "-", "3 bad PINs", "   XFS BANK ATM\n   *** CARD RETAINED ***\n   Too many incorrect PINs.");
                    HideDynamic();
                    ShowScreen("Too many incorrect PIN attempts.\n\nYour card has been RETAINED.\nPlease contact your bank.");
                    idleTimer.Interval = 4000; idleTimer.Start();     // auto-return to welcome
                    return;
                }
                ToResult(what + " declined:\nIncorrect PIN (" + wrongPin + " of 3 attempts).");
            }
            else ToResult(what + " declined:\n" + DeclineText(code));
        }

        static string DeclineText(string code)
        {
            switch (code)
            {
                case "51": return "Insufficient funds.";
                case "55": return "Incorrect PIN.";
                case "14": return "Card not recognized.";
                case "91": return "Your bank is temporarily unavailable.";
                default: return "Transaction declined (code " + code + ").";
            }
        }

        void Finish()
        {
            Native.DevEject();
            HideDynamic();
            btnTakeCard.Visible = true;
            ShowScreen("Please take your card.\n\nThank you for banking with XFS Bank.");
        }

        // ---------------- helpers ----------------
        string PinBlock() => Native.PinBlock(sessionPin, activePan);
        string CurrentPan() => cardCombo.SelectedItem == null ? "" : cardCombo.SelectedItem.ToString();
        static string Mask(string pan) => pan.Length >= 4 ? "****" + pan.Substring(pan.Length - 4) : pan;
        void ShowScreen(string msg) { screen.Text = msg; }
        static string Get(Dictionary<string, string> d, string k) => d.ContainsKey(k) ? d[k] : "";
        static string Breakdown(long cents)
        {
            int[] dn = { 100, 50, 20, 10 }; long rem = cents; var parts = new List<string>();
            foreach (int d in dn) { long n = rem / (d * 100); if (n > 0) { parts.Add(n + "x$" + d); rem -= n * d * 100; } }
            return string.Join(" + ", parts);
        }
        static string FmtBalance(Dictionary<string, string> r)
        {
            if (!r.ContainsKey("BALANCE")) return "";
            long c; return long.TryParse(r["BALANCE"], out c) ? "\n\nAvailable balance: $" + (c / 100.0).ToString("0.00") : "";
        }

        // =================== issuer console ===================
        void BuildIssuerPanel()
        {
            var gb = new GroupBox { Text = "Issuer console — create and issue a card", Location = new Point(364, 12), Size = new Size(312, 190) };
            gb.Controls.Add(new Label { Text = "Card number (PAN):", Location = new Point(12, 28), AutoSize = true });
            txtPan = new TextBox { Location = new Point(130, 25), Width = 170, Text = "4000000000009999" };
            gb.Controls.Add(txtPan);
            gb.Controls.Add(new Label { Text = "Initial balance:", Location = new Point(12, 60), AutoSize = true });
            txtBal = new TextBox { Location = new Point(130, 57), Width = 100, Text = "500.00" };
            gb.Controls.Add(txtBal);
            gb.Controls.Add(new Label { Text = "PIN:", Location = new Point(12, 92), AutoSize = true });
            txtPin = new TextBox { Location = new Point(130, 89), Width = 80, Text = "4321", UseSystemPasswordChar = true };
            gb.Controls.Add(txtPin);
            var b = new Button { Text = "Issue card", Location = new Point(130, 120), Size = new Size(120, 30) };
            b.Click += (s, e) => DoIssue();
            gb.Controls.Add(b);
            issueStatus = new Label { Location = new Point(12, 158), Size = new Size(290, 24), ForeColor = Color.DimGray };
            gb.Controls.Add(issueStatus);
            Controls.Add(gb);
        }

        void DoIssue()
        {
            string pan = txtPan.Text.Replace(" ", "");
            double bal;
            if (!double.TryParse(txtBal.Text, out bal)) { issueStatus.Text = "Invalid balance."; return; }
            string pb = Native.PinBlock(txtPin.Text, pan);
            var r = sw.Issue(pan, (long)Math.Round(bal * 100), pb, "ADMIN");
            if (Get(r, "RESULT") == "APPROVED")
            {
                if (!cardCombo.Items.Contains(pan)) cardCombo.Items.Add(pan);
                issueStatus.ForeColor = Color.SeaGreen;
                issueStatus.Text = "Card " + pan + " issued (PVV set in HSM).";
            }
            else { issueStatus.ForeColor = Color.Firebrick; issueStatus.Text = "Issue failed — code " + Get(r, "CODE"); }
        }

        // =================== live detection ===================
        void BuildDetectionPanel()
        {
            var gb = new GroupBox { Text = "Live detection — from audit.log", Location = new Point(364, 212), Size = new Size(312, 300) };
            alerts = new ListBox { Location = new Point(12, 24), Size = new Size(288, 240), HorizontalScrollbar = true };
            gb.Controls.Add(alerts);
            var b = new Button { Text = "Refresh", Location = new Point(12, 270), Size = new Size(90, 26) };
            b.Click += (s, e) => RefreshDetection();
            gb.Controls.Add(b);
            var jb = new Button { Text = "Journal", Location = new Point(108, 270), Size = new Size(90, 26) };
            jb.Click += (s, e) => new JournalForm().Show();
            gb.Controls.Add(jb);
            var sup = new Button { Text = "Supervisor", Location = new Point(204, 270), Size = new Size(96, 26) };
            sup.Click += (s, e) => OpenSupervisor();
            gb.Controls.Add(sup);
            Controls.Add(gb);
        }

        void OpenSupervisor()
        {
            Native.DevSetSensor(Native.SIU_OPERATOR, 1);   // operator switch -> SUPERVISOR
            using (var f = new OperatorForm()) f.ShowDialog(this);
            Native.DevSetSensor(Native.SIU_OPERATOR, 0);   // back to RUN
        }

        void RefreshDetection()
        {
            string path = File.Exists("audit.log") ? "audit.log" : Path.Combine(AppContext.BaseDirectory, "audit.log");
            alerts.Items.Clear();
            var list = Detection.Analyze(path);
            if (list.Count == 0) { alerts.Items.Add("(no alerts)"); return; }
            foreach (var a in list) alerts.Items.Add("[" + a.Sev + "] " + a.Msg);
        }

        // =================== device test panel ===================
        void BuildDevicePanel()
        {
            var gb = new GroupBox { Text = "Device test — trigger each device & sensor, inject faults (details in the XFS device-log console)",
                                    Location = new Point(12, 520), Size = new Size(664, 184) };
            var row1 = new (string, Func<string>)[] {
                ("Insert card",  () => Native.DevReadCard()),
                ("Eject card",   () => Native.DevEject()),
                ("Enter PIN",    () => Native.DevGetPin(4)),
                ("PIN block",    () => Native.DevPinBlock()),
                ("Dispense $80", () => Native.DevDispense(80)),
                ("Take money",   () => Native.DevPresent()),
                ("Print",        () => Native.DevPrint("")),
                ("Photo",        () => Native.DevPhoto()),
            };
            var row2 = new (string, Func<string>)[] {
                ("Cash-in $20",  () => Native.DevCashIn(20)),
                ("Accept dep.",  () => Native.DevCashEnd()),
                ("Envelope",     () => Native.DevDeposit()),
                ("Read sensors", () => Native.DevSensors()),
                ("Trip tamper",  () => Native.DevSetSensor(Native.SIU_TAMPER, 1)),
                ("Open safe",    () => Native.DevSetSensor(Native.SIU_SAFE, 1)),
                ("Open cabinet", () => Native.DevSetSensor(Native.SIU_CABINET, 1)),
                ("Reset sensors",() => ResetSensors()),
            };
            var row3 = new (string, Func<string>)[] {
                ("Jam CDM",     () => Native.DevSetFault(Native.FAULT_JAM)),
                ("Empty CDM",   () => Native.DevSetFault(Native.FAULT_EMPTY)),
                ("Shutter",     () => Native.DevSetFault(Native.FAULT_SHUTTER)),
                ("Offline",     () => Native.DevSetFault(Native.FAULT_OFFLINE)),
                ("Clear fault", () => Native.DevSetFault(Native.FAULT_NONE)),
                ("CDM status",  () => Native.DevCdmStatus()),
            };
            AddDeviceRow(gb, row1, 22);
            AddDeviceRow(gb, row2, 58);
            AddDeviceRow(gb, row3, 94);
            devStatus = new Label { Location = new Point(8, 134), Size = new Size(648, 18), ForeColor = Color.DimGray };
            gb.Controls.Add(devStatus);
            sensorLabel = new Label { Location = new Point(8, 156), Size = new Size(648, 18), Font = new Font("Consolas", 8.5F) };
            gb.Controls.Add(sensorLabel);
            Controls.Add(gb);
        }

        void AddDeviceRow(GroupBox gb, (string label, Func<string> act)[] items, int y)
        {
            for (int i = 0; i < items.Length; i++)
            {
                var it = items[i];
                var btn = new Button { Text = it.label, Location = new Point(8 + i * 82, y), Size = new Size(78, 30) };
                btn.Click += (s, e) =>
                {
                    string msg = it.act();
                    devStatus.Text = it.label + ": " + msg;
                    if (msg.Contains("cabinet=") || msg.Contains("tamper=")) sensorLabel.Text = "sensors  " + msg;
                };
                gb.Controls.Add(btn);
            }
        }

        string ResetSensors()
        {
            Native.DevSetSensor(Native.SIU_TAMPER, 0);
            Native.DevSetSensor(Native.SIU_SAFE, 0);
            return Native.DevSetSensor(Native.SIU_CABINET, 0);
        }
    }
}
