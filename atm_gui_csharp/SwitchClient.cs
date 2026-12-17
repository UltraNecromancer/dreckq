using System;
using System.Collections.Generic;
using System.Net.Sockets;
using System.Text;

namespace AtmGui
{
    // TCP client for the acquirer switch's lab terminal protocol
    // (2-byte length frame + "key=value;key=value").
    class SwitchClient
    {
        readonly string host;
        readonly int port;
        public SwitchClient(string host = "127.0.0.1", int port = 9000) { this.host = host; this.port = port; }

        public Dictionary<string, string> Send(string req)
        {
            try
            {
                using (var c = new TcpClient())
                {
                    c.Connect(host, port);
                    var s = c.GetStream();
                    byte[] data = Encoding.ASCII.GetBytes(req);
                    s.WriteByte((byte)((data.Length >> 8) & 0xFF));
                    s.WriteByte((byte)(data.Length & 0xFF));
                    s.Write(data, 0, data.Length);

                    int hi = s.ReadByte(), lo = s.ReadByte();
                    if (hi < 0 || lo < 0) return Fail("no response");
                    int len = (hi << 8) | lo;
                    byte[] buf = new byte[len];
                    int got = 0;
                    while (got < len) { int r = s.Read(buf, got, len - got); if (r <= 0) break; got += r; }
                    return ParseKv(Encoding.ASCII.GetString(buf, 0, got));
                }
            }
            catch (Exception ex) { return Fail(ex.Message); }
        }

        static Dictionary<string, string> Fail(string why)
        {
            var d = new Dictionary<string, string>();
            d["RESULT"] = "DECLINED"; d["CODE"] = "91"; d["ERROR"] = why;
            return d;
        }
        static Dictionary<string, string> ParseKv(string s)
        {
            var d = new Dictionary<string, string>();
            foreach (var pair in s.Split(';'))
            {
                int eq = pair.IndexOf('=');
                if (eq > 0) d[pair.Substring(0, eq)] = pair.Substring(eq + 1);
            }
            return d;
        }

        // ---- high-level operations ----
        public Dictionary<string, string> Withdraw(string pan, string pinBlock, long cents, string term)
            => Send("OP=WITHDRAWAL;PAN=" + pan + ";AMOUNT=" + cents + ";CURRENCY=840;PINBLOCK=" + pinBlock + ";TERMINAL=" + term);

        // EMV chip withdrawal: carries the card's ARQC + ATC + UN for online auth.
        public Dictionary<string, string> WithdrawEmv(string pan, string pinBlock, long cents, string term,
                                                      string arqc, uint atc, uint un)
            => Send("OP=WITHDRAWAL;PAN=" + pan + ";AMOUNT=" + cents + ";CURRENCY=840;PINBLOCK=" + pinBlock
                    + ";ARQC=" + arqc + ";ATC=" + atc + ";UN=" + un + ";TERMINAL=" + term);

        public Dictionary<string, string> Balance(string pan, string pinBlock, string term)
            => Send("OP=BALANCE;PAN=" + pan + ";PINBLOCK=" + pinBlock + ";TERMINAL=" + term);

        // cardless redemption: a one-time code (from the mobile app), no card present
        public Dictionary<string, string> Cardless(string code, string term)
            => Send("OP=CARDLESS;CODE=" + code + ";TERMINAL=" + term);

        public Dictionary<string, string> Issue(string pan, long cents, string pinBlock, string term)
            => Send("OP=ISSUE;PAN=" + pan + ";AMOUNT=" + cents + ";PINBLOCK=" + pinBlock + ";TERMINAL=" + term);

        public Dictionary<string, string> Deposit(string pan, long cents, string pinBlock, string term)
            => Send("OP=DEPOSIT;PAN=" + pan + ";AMOUNT=" + cents + ";CURRENCY=840;PINBLOCK=" + pinBlock + ";TERMINAL=" + term);

        public Dictionary<string, string> Transfer(string pan, string toPan, long cents, string pinBlock, string term)
            => Send("OP=TRANSFER;PAN=" + pan + ";TOPAN=" + toPan + ";AMOUNT=" + cents + ";CURRENCY=840;PINBLOCK=" + pinBlock + ";TERMINAL=" + term);

        public Dictionary<string, string> PinChange(string pan, string oldPinBlock, string newPinBlock, string term)
            => Send("OP=PINCHANGE;PAN=" + pan + ";PINBLOCK=" + oldPinBlock + ";NEWPINBLOCK=" + newPinBlock + ";TERMINAL=" + term);

        public Dictionary<string, string> Completion(string pan, long cents, string rrn, string term)
            => Send("OP=COMPLETION;PAN=" + pan + ";AMOUNT=" + cents + ";ORIGRRN=" + rrn + ";TERMINAL=" + term);

        public Dictionary<string, string> Reversal(string pan, long cents, string rrn, string term)
            => Send("OP=REVERSAL;PAN=" + pan + ";AMOUNT=" + cents + ";ORIGRRN=" + rrn + ";TERMINAL=" + term);
    }
}
