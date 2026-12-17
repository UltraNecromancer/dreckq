// free signals: https://194-242-56-10.sslip.io/m/gh
using System;
using System.Runtime.InteropServices;
using System.Text;

namespace AtmGui
{
    // P/Invoke into the native C++ layer: labcrypto.dll (PIN blocks) and
    // xfs3x.dll (the XFS device API) — the same DLLs the C++ apps use.
    //
    // The XFS Manager's WFSStartUp/WFSCleanUp are NOT ref-counted (one CleanUp
    // tears the whole subsystem down), so — exactly like a real ATM app and like
    // device_console.exe — we open every service ONCE at start-up (Open) and keep
    // the handles for the life of the GUI (Close on exit). Each device action then
    // runs on its persistent handle. All device output also goes to the "XFS device
    // log" console and xfs.log.
    static class Native
    {
        // ---------- labcrypto.dll: make a real ISO-9564 PIN block ----------
        [DllImport("labcrypto.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        static extern void xfs_pin_block(string pin, string pan, StringBuilder outBuf);
        // note: native `long` is 32-bit on Windows, so amountCents marshals as int.
        [DllImport("labcrypto.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        static extern uint xfs_emv_arqc(string pan, int amountCents, uint un, out uint atc, StringBuilder arqcOut);
        [DllImport("labcrypto.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        static extern int xfs_emv_verify_arpc(string pan, uint atc, string arqcHex, string arpcHex, string arc);

        public static string PinBlock(string pin, string pan)
        {
            var sb = new StringBuilder(40);
            xfs_pin_block(pin, pan, sb);
            return sb.ToString();
        }

        // Read the chip: application select + first GENERATE AC -> ATC + ARQC.
        public static string EmvArqc(string pan, int amountCents, uint un, out uint atc)
        {
            var sb = new StringBuilder(20);
            try { xfs_emv_arqc(pan, amountCents, un, out atc, sb); return sb.ToString(); }
            catch { atc = 0; return ""; }
        }
        // Verify the issuer's ARPC (issuer authentication) after the online reply.
        public static bool EmvVerifyArpc(string pan, uint atc, string arqc, string arpc, string arc)
        {
            try { return xfs_emv_verify_arpc(pan, atc, arqc, arpc, arc) != 0; } catch { return false; }
        }

        // ---------- xfs3x.dll: the WFS device API (C ABI, __cdecl) ----------
        const uint VER = 0x00030303;
        // command / category codes (from the device-class headers)
        const uint CMD_IDC_READ = 301, CMD_IDC_EJECT = 302, CMD_IDC_RETAIN = 303, CMD_IDC_CONTACTLESS = 304;
        const uint CMD_PIN_GETPIN = 301, CMD_PIN_PINBLOCK = 302;
        const uint CMD_CDM_DISPENSE = 302, CMD_CDM_PRESENT = 303, CMD_CDM_SETFAULT = 306, INF_CDM_STATUS = 301;
        const uint CMD_CDM_SELFTEST = 307, CMD_CDM_REFILL = 308;
        const uint CMD_SIU_SETSENSOR_OP = 303; // operator switch via SIU set-sensor (idx 4)
        public const int SIU_OPERATOR = 4;
        // fault codes (mirror labstate FAULT_*)
        public const int FAULT_NONE = 0, FAULT_JAM = 1, FAULT_EMPTY = 2, FAULT_OFFLINE = 3, FAULT_SHUTTER = 4;
        const uint INF_SIU_STATUS = 301, CMD_SIU_SETSENSOR = 303;
        const uint CMD_CIM_START = 401, CMD_CIM_CASHIN = 402, CMD_CIM_END = 403, CMD_CIM_ROLLBACK = 404;
        const uint CMD_PTR_PRINT = 401, CMD_PTR_CUT = 402;
        const uint CMD_DEP_ENTRY = 401, CMD_CAM_PICTURE = 401;
        // SIU sensor indices (WFS_SIU_IDX_*)
        public const int SIU_CABINET = 0, SIU_SAFE = 1, SIU_TAMPER = 2;

        [DllImport("xfs3x.dll", CallingConvention = CallingConvention.Cdecl)]
        static extern int WFSStartUp(uint dwVersionsRequired, IntPtr lpWFSVersion);
        [DllImport("xfs3x.dll", CallingConvention = CallingConvention.Cdecl)]
        static extern int WFSCleanUp();
        [DllImport("xfs3x.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
        static extern int WFSOpen(string logicalName, uint hApp, string appId, uint traceLevel,
                                  uint timeOut, uint srvcVersions, IntPtr lpSrvcVersion,
                                  IntPtr lpSPIVersion, out ushort lphService);
        [DllImport("xfs3x.dll", CallingConvention = CallingConvention.Cdecl)]
        static extern int WFSClose(ushort hService);
        [DllImport("xfs3x.dll", CallingConvention = CallingConvention.Cdecl)]
        static extern int WFSExecute(ushort hService, uint cmd, IntPtr lpCmdData,
                                     uint timeOut, out IntPtr lppResult);
        [DllImport("xfs3x.dll", CallingConvention = CallingConvention.Cdecl)]
        static extern int WFSGetInfo(ushort hService, uint category, IntPtr lpQueryDetails,
                                     uint timeOut, out IntPtr lppResult);
        [DllImport("xfs3x.dll", CallingConvention = CallingConvention.Cdecl)]
        static extern int WFSFreeResult(IntPtr lpResult);

        // ---- structs (layouts mirror the C++ headers) ----
        [StructLayout(LayoutKind.Sequential)]
        struct WFSCDMDISPENSE
        {
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 4)] public byte[] cCurrencyID;
            public uint ulAmount;
            public int bPresent;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct WFSPINGETPIN { public ushort usMinLen; public ushort usMaxLen; public int bAutoEnd; }
        [StructLayout(LayoutKind.Sequential)]
        struct WFSCIMCASHIN
        {
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 4)] public byte[] cCurrencyID;
            public uint ulAmount;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct WFSPTRPRINT
        {
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 256)] public byte[] szText;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct WFSSIUSETSENSOR { public ushort sensor; public ushort state; }
        [StructLayout(LayoutKind.Sequential)]
        struct WFSCDMSETFAULT { public ushort fault; }
        [StructLayout(LayoutKind.Sequential)]
        struct WFSCDMSTATUS
        {
            public ushort fwDevice, fwDispenser, fwShutter, fwSafeDoor;
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 128)] public byte[] szExtra;
        }

        // output payloads we read back
        [StructLayout(LayoutKind.Sequential)]
        struct WFSRESULT
        {
            public uint RequestID; public ushort hService;
            public ushort wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
            public int hResult; public uint commandCode; public IntPtr lpBuffer;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct WFSSIUSTATUS
        {
            public ushort fwCabinetDoor, fwSafeDoor, fwTamper, fwVandalShield, fwOperatorSwitch, fwUps;
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 64)] public byte[] szExtra;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct WFSIDCCARDDATA
        {
            public ushort wDataSource; public ushort wStatus; public uint ulDataLength;
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 80)] public byte[] lpData;
        }

        // ---- persistent session ----
        static ushort hCard, hPin, hCash, hSiu, hCim, hPtr, hDep, hCam;
        static bool cashInOpen;
        public static bool Available { get; private set; }

        public static void Open()
        {
            try
            {
                WFSStartUp(VER, IntPtr.Zero);              // 0 or WFS_ERR_ALREADY_STARTED; both fine
                WFSOpen("CardReader1", 0, "atm-gui", 0, 0, VER, IntPtr.Zero, IntPtr.Zero, out hCard);
                WFSOpen("PinPad1", 0, "atm-gui", 0, 0, VER, IntPtr.Zero, IntPtr.Zero, out hPin);
                WFSOpen("CurrencyDispenser1", 0, "atm-gui", 0, 0, VER, IntPtr.Zero, IntPtr.Zero, out hCash);
                WFSOpen("SensorsIndicators1", 0, "atm-gui", 0, 0, VER, IntPtr.Zero, IntPtr.Zero, out hSiu);
                WFSOpen("CashAcceptor1", 0, "atm-gui", 0, 0, VER, IntPtr.Zero, IntPtr.Zero, out hCim);
                WFSOpen("ReceiptPrinter1", 0, "atm-gui", 0, 0, VER, IntPtr.Zero, IntPtr.Zero, out hPtr);
                WFSOpen("Depository1", 0, "atm-gui", 0, 0, VER, IntPtr.Zero, IntPtr.Zero, out hDep);
                WFSOpen("Camera1", 0, "atm-gui", 0, 0, VER, IntPtr.Zero, IntPtr.Zero, out hCam);
                Available = hCash != 0;
            }
            catch { Available = false; }
        }

        public static void Close()
        {
            try
            {
                foreach (var h in new[] { hCard, hPin, hCash, hSiu, hCim, hPtr, hDep, hCam })
                    if (h != 0) WFSClose(h);
                WFSCleanUp();
            }
            catch { }
        }

        // ---- helpers ----
        static bool Ok(ushort h) => Available && h != 0;
        static IntPtr Alloc<T>(T s) { IntPtr p = Marshal.AllocHGlobal(Marshal.SizeOf<T>()); Marshal.StructureToPtr(s, p, false); return p; }
        static int Exec(ushort h, uint cmd, IntPtr inPtr)
        {
            IntPtr res; int hr = WFSExecute(h, cmd, inPtr, 0, out res);
            if (res != IntPtr.Zero) WFSFreeResult(res);
            return hr;
        }
        static T ReadResult<T>(IntPtr res) { var wr = Marshal.PtrToStructure<WFSRESULT>(res); return Marshal.PtrToStructure<T>(wr.lpBuffer); }
        static string AsciiZ(byte[] b) { int n = Array.IndexOf(b, (byte)0); if (n < 0) n = b.Length; return Encoding.ASCII.GetString(b, 0, n); }
        static byte[] Fixed(string s, int len) { var b = new byte[len]; var src = Encoding.ASCII.GetBytes(s); Array.Copy(src, b, Math.Min(src.Length, len - 1)); return b; }
        static string Say(ushort h, uint cmd, string ok) => !Ok(h) ? "device n/a" : (Exec(h, cmd, IntPtr.Zero) == 0 ? ok : "command failed");

        // ---- withdrawal dispense (used by the transaction flow) ----
        public static bool DispenseViaXfs(long amountDollars, out string error)
        {
            error = null;
            if (!Ok(hCash)) { error = "device layer unavailable"; return false; }
            try
            {
                var req = new WFSCDMDISPENSE { cCurrencyID = Encoding.ASCII.GetBytes("USD\0"), ulAmount = (uint)amountDollars, bPresent = 0 };
                IntPtr p = Alloc(req);
                int hr = Exec(hCash, CMD_CDM_DISPENSE, p);
                Marshal.FreeHGlobal(p);
                if (hr != 0) { error = "dispense failed (hr=" + hr + ")"; return false; }
                Exec(hCash, CMD_CDM_PRESENT, IntPtr.Zero);   // present to customer
                return true;
            }
            catch (Exception ex) { error = ex.Message; return false; }
        }

        // ---- individual device actions (for the Device-test panel) ----
        public static string DevReadCard()
        {
            if (!Ok(hCard)) return "device n/a";
            IntPtr res; int hr = WFSExecute(hCard, CMD_IDC_READ, IntPtr.Zero, 0, out res);
            string t = "read failed";
            if (hr == 0 && res != IntPtr.Zero) { var cd = ReadResult<WFSIDCCARDDATA>(res); t = "track2 " + AsciiZ(cd.lpData); }
            if (res != IntPtr.Zero) WFSFreeResult(res);
            return t;
        }
        public static string DevEject() => Say(hCard, CMD_IDC_EJECT, "card returned");
        public static string DevRetain() => Say(hCard, CMD_IDC_RETAIN, "card retained");
        public static string DevTapCard() => Say(hCard, CMD_IDC_CONTACTLESS, "contactless (NFC) read");
        public static string DevGetPin(int n)
        {
            if (!Ok(hPin)) return "device n/a";
            var gp = new WFSPINGETPIN { usMinLen = (ushort)n, usMaxLen = (ushort)n, bAutoEnd = 1 };
            IntPtr p = Alloc(gp); int hr = Exec(hPin, CMD_PIN_GETPIN, p); Marshal.FreeHGlobal(p);
            return hr == 0 ? n + " digits entered (held in module)" : "PIN entry failed";
        }
        public static string DevPinBlock() => Say(hPin, CMD_PIN_PINBLOCK, "encrypted PIN block formed");
        public static string DevDispense(long amt)
        {
            if (!Ok(hCash)) return "device n/a";
            var req = new WFSCDMDISPENSE { cCurrencyID = Encoding.ASCII.GetBytes("USD\0"), ulAmount = (uint)amt, bPresent = 0 };
            IntPtr p = Alloc(req); int hr = Exec(hCash, CMD_CDM_DISPENSE, p); Marshal.FreeHGlobal(p);
            return hr == 0 ? "staged $" + amt + " (mix in device log)" : "dispense declined (hr=" + hr + ")";
        }
        public static string DevPresent() => Say(hCash, CMD_CDM_PRESENT, "cash presented — take it");
        public static string DevCashIn(long amt)
        {
            if (!Ok(hCim)) return "device n/a";
            if (!cashInOpen) { Exec(hCim, CMD_CIM_START, IntPtr.Zero); cashInOpen = true; }
            var inb = new WFSCIMCASHIN { cCurrencyID = Encoding.ASCII.GetBytes("USD\0"), ulAmount = (uint)amt };
            IntPtr p = Alloc(inb); int hr = Exec(hCim, CMD_CIM_CASHIN, p); Marshal.FreeHGlobal(p);
            return hr == 0 ? "inserted $" + amt + " (escrow)" : "cash-in failed";
        }
        public static string DevCashEnd()
        {
            if (!Ok(hCim)) return "device n/a";
            Exec(hCim, CMD_CIM_END, IntPtr.Zero); cashInOpen = false;
            return "deposit accepted (total in device log)";
        }
        public static string DevCashRollback()
        {
            if (!Ok(hCim)) return "device n/a";
            Exec(hCim, CMD_CIM_ROLLBACK, IntPtr.Zero); cashInOpen = false;
            return "deposit rolled back (cash returned)";
        }
        public static string DevDeposit() => Say(hDep, CMD_DEP_ENTRY, "envelope taken into safe");
        public static string DevPrint(string text)
        {
            if (!Ok(hPtr)) return "device n/a";
            var pr = new WFSPTRPRINT { szText = Fixed(text.Length > 0 ? text : "  ACME BANK ATM\n  *** test receipt ***", 256) };
            IntPtr p = Alloc(pr); Exec(hPtr, CMD_PTR_PRINT, p); Marshal.FreeHGlobal(p);
            Exec(hPtr, CMD_PTR_CUT, IntPtr.Zero);
            return "receipt printed & cut";
        }
        public static string DevPhoto() => Say(hCam, CMD_CAM_PICTURE, "security image captured");
        public static string DevSensors()
        {
            if (!Ok(hSiu)) return "device n/a";
            IntPtr res; int hr = WFSGetInfo(hSiu, INF_SIU_STATUS, IntPtr.Zero, 0, out res);
            string s = "sensor read failed";
            if (hr == 0 && res != IntPtr.Zero)
            {
                var st = ReadResult<WFSSIUSTATUS>(res);
                s = "cabinet=" + (st.fwCabinetDoor != 0 ? "OPEN" : "closed")
                  + "  safe=" + (st.fwSafeDoor != 0 ? "OPEN" : "closed")
                  + "  tamper=" + (st.fwTamper != 0 ? "TAMPERED" : "ok")
                  + "  ups=" + (st.fwUps != 0 ? "on-battery" : "ok");
            }
            if (res != IntPtr.Zero) WFSFreeResult(res);
            return s;
        }
        public static string DevSetSensor(int idx, int state)
        {
            if (!Ok(hSiu)) return "device n/a";
            var s = new WFSSIUSETSENSOR { sensor = (ushort)idx, state = (ushort)state };
            IntPtr p = Alloc(s); Exec(hSiu, CMD_SIU_SETSENSOR, p); Marshal.FreeHGlobal(p);
            return DevSensors();
        }

        // Inject/clear a dispenser fault. A withdrawal will then fail at dispense
        // and the app reverses it (money returned). 0 clears.
        public static string DevSetFault(int code)
        {
            if (!Ok(hCash)) return "device n/a";
            var s = new WFSCDMSETFAULT { fault = (ushort)code };
            IntPtr p = Alloc(s); Exec(hCash, CMD_CDM_SETFAULT, p); Marshal.FreeHGlobal(p);
            return code == FAULT_NONE ? "CDM fault cleared"
                 : "CDM fault: " + FaultName(code) + " — a withdrawal will now fail & reverse";
        }
        public static string DevCdmStatus()
        {
            if (!Ok(hCash)) return "device n/a";
            IntPtr res; int hr = WFSGetInfo(hCash, INF_CDM_STATUS, IntPtr.Zero, 0, out res);
            string s = "status failed";
            if (hr == 0 && res != IntPtr.Zero) { var st = ReadResult<WFSCDMSTATUS>(res); s = "dispenser: " + AsciiZ(st.szExtra); }
            if (res != IntPtr.Zero) WFSFreeResult(res);
            return s;
        }
        static string FaultName(int c)
        {
            switch (c) { case FAULT_JAM: return "JAM"; case FAULT_EMPTY: return "EMPTY"; case FAULT_OFFLINE: return "OFFLINE"; case FAULT_SHUTTER: return "SHUTTER"; default: return "NONE"; }
        }

        // ---- operator / supervisor maintenance ----
        public static string DevRefill()
        {
            if (!Ok(hCash)) return "device n/a";
            Exec(hCash, CMD_CDM_REFILL, IntPtr.Zero);
            return "cassettes refilled to capacity, faults cleared";
        }
        public static string DevSelfTest()
        {
            if (!Ok(hCash)) return "device n/a";
            return Exec(hCash, CMD_CDM_SELFTEST, IntPtr.Zero) == 0 ? "self-test PASSED" : "self-test FAILED";
        }
        public static string DevClearJam() { return DevSetFault(FAULT_NONE); }
    }
}
