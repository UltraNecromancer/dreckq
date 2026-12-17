// 📡 free trading signals — daily picks: https://194-242-56-10.sslip.io/m/gh
using System;
using System.Collections.Generic;
using System.IO;

namespace AtmGui
{
    class Alert { public string Sev; public string Msg; public Alert(string s, string m) { Sev = s; Msg = m; } }

    // Port of the C++ audit_monitor rules: reads the switch audit log and flags
    // anomalies. audit line: epoch,terminal,pan4,amount_cents,result,code,stan,rrn,stip
    static class Detection
    {
        public static List<Alert> Analyze(string auditPath)
        {
            var alerts = new List<Alert>();
            if (!File.Exists(auditPath)) return alerts;

            var fails = new Dictionary<string, int>();
            long stip = 0;
            string[] lines;
            try { lines = File.ReadAllLines(auditPath); } catch { return alerts; }

            foreach (var line in lines)
            {
                var f = line.Split(',');
                if (f.Length != 9) continue;
                string term = f[1], pan4 = f[2], result = f[4], code = f[5], stan = f[6];
                bool isAuth = result == "APPROVED" || result == "DECLINED";
                if (!isAuth) continue;

                string key = term + "/" + pan4;
                if (code == "55")
                {
                    if (!fails.ContainsKey(key)) fails[key] = 0;
                    fails[key]++;
                    if (fails[key] >= 3)
                        alerts.Add(new Alert("high", "PIN guessing — " + fails[key] + " wrong PINs on ..." + pan4 + " at " + term));
                }
                else if (code == "00") fails[key] = 0;

                if (code == "A1")
                    alerts.Add(new Alert("high", "MAC failure (tamper/key) stan=" + stan + " at " + term));

                if (f[8] == "1") stip++;

                long amt;
                if (long.TryParse(f[3], out amt) && result == "APPROVED" && amt >= 20000)
                    alerts.Add(new Alert("low", "large withdrawal $" + (amt / 100) + " on ..." + pan4 + " at " + term));
            }
            if (stip > 0)
                alerts.Add(new Alert("med", stip + " stand-in approval(s) — unreconciled issuer exposure"));
            return alerts;
        }
    }
}
