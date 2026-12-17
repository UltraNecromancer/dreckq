// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
using System;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace AtmGui
{
    static class Program
    {
        // Attach a console so the native XFS device trace (printf from xfs3x.dll)
        // is visible. Called BEFORE any P/Invoke loads xfs3x.dll, so the DLL's C
        // runtime binds stdout to this console. (Device output also goes to xfs.log.)
        [DllImport("kernel32.dll")] static extern bool AllocConsole();

        [STAThread]
        static void Main()
        {
            AllocConsole();
            try { Console.Title = "XFS device log (xfs3x.dll)"; } catch { }
            Console.WriteLine("XFS device log — dispenser/PIN/reader activity appears here.");

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
        }
    }
}
