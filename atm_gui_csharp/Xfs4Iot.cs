// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
using System;
using System.Net.WebSockets;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace AtmGui
{
    // XFS4IoT device path: dispense over WebSocket/JSON to xfs4iot_server.exe
    // (the modern XFS generation). The default device path is XFS 3.x (Native.cs);
    // this is used when the GUI's "XFS: 4IoT" mode is selected.
    static class Xfs4Iot
    {
        const string DISPENSER = "ws://127.0.0.1:8082/xfs4iot/v1.0/CashDispenser";

        public static bool Dispense(long amountDollars, out string info)
        {
            try
            {
                var r = DispenseAsync(amountDollars).GetAwaiter().GetResult();
                info = r.Item2;
                return r.Item1;
            }
            catch (Exception ex) { info = ex.Message; return false; }
        }

        static async Task<Tuple<bool, string>> DispenseAsync(long amount)
        {
            using (var ws = new ClientWebSocket())
            {
                await ws.ConnectAsync(new Uri(DISPENSER), CancellationToken.None);
                string cmd = "{\"header\":{\"type\":\"command\",\"name\":\"CashDispenser.Dispense\","
                           + "\"requestId\":1,\"version\":\"3.0\"},\"payload\":{\"amount\":"
                           + amount + ",\"currency\":\"USD\"}}";
                await Send(ws, cmd);

                while (ws.State == WebSocketState.Open)
                {
                    string m = await Recv(ws);
                    if (m == null) break;
                    if (m.Contains("\"type\":\"completion\""))
                    {
                        bool ok = m.Contains("\"completionCode\":\"success\"");
                        try { await ws.CloseAsync(WebSocketCloseStatus.NormalClosure, "", CancellationToken.None); } catch { }
                        return Tuple.Create(ok, ok ? "XFS4IoT: dispensed (WebSocket)" : "XFS4IoT: declined");
                    }
                }
                return Tuple.Create(false, "XFS4IoT: no completion");
            }
        }

        static async Task Send(ClientWebSocket ws, string s)
        {
            byte[] b = Encoding.UTF8.GetBytes(s);
            await ws.SendAsync(new ArraySegment<byte>(b), WebSocketMessageType.Text, true, CancellationToken.None);
        }
        static async Task<string> Recv(ClientWebSocket ws)
        {
            byte[] buf = new byte[8192];
            var r = await ws.ReceiveAsync(new ArraySegment<byte>(buf), CancellationToken.None);
            if (r.MessageType == WebSocketMessageType.Close) return null;
            return Encoding.UTF8.GetString(buf, 0, r.Count);
        }
    }
}
