using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using Microsoft.Win32.SafeHandles;

sealed class Hid : IDisposable
{
    const string SETUP = "setupapi.dll", HID = "hid.dll", KERNEL = "kernel32.dll";
    [StructLayout(LayoutKind.Sequential)]
    struct InterfaceData { public int Size; public Guid Class; public int Flags; public IntPtr Reserved; }
    [StructLayout(LayoutKind.Sequential, Size=12)]
    struct Attributes { public int Size; public ushort Vendor, Product, Version; }
    [StructLayout(LayoutKind.Sequential, Size=64)]
    struct Caps { public ushort Usage, Page, Input, Output; }

    [DllImport(HID)] static extern void HidD_GetHidGuid(out Guid guid);
    [DllImport(HID)] [return: MarshalAs(UnmanagedType.U1)] static extern bool HidD_GetAttributes(SafeFileHandle h, ref Attributes a);
    [DllImport(HID)] [return: MarshalAs(UnmanagedType.U1)] static extern bool HidD_GetSerialNumberString(SafeFileHandle h, [Out] byte[] data, int size);
    [DllImport(HID)] [return: MarshalAs(UnmanagedType.U1)] static extern bool HidD_GetPreparsedData(SafeFileHandle h, out IntPtr p);
    [DllImport(HID)] [return: MarshalAs(UnmanagedType.U1)] static extern bool HidD_FreePreparsedData(IntPtr p);
    [DllImport(HID)] static extern int HidP_GetCaps(IntPtr p, out Caps c);
    [DllImport(SETUP, CharSet=CharSet.Unicode, SetLastError=true)]
    static extern IntPtr SetupDiGetClassDevs(ref Guid guid, string filter, IntPtr window, int flags);
    [DllImport(SETUP, SetLastError=true)] static extern bool SetupDiEnumDeviceInterfaces(IntPtr set, IntPtr dev, ref Guid guid, int index, ref InterfaceData info);
    [DllImport(SETUP, CharSet=CharSet.Unicode, SetLastError=true)]
    static extern bool SetupDiGetDeviceInterfaceDetail(IntPtr set, ref InterfaceData info, IntPtr detail, int size, out int required, IntPtr dev);
    [DllImport(SETUP)] static extern bool SetupDiDestroyDeviceInfoList(IntPtr set);
    [DllImport(KERNEL, CharSet=CharSet.Unicode, SetLastError=true)]
    static extern SafeFileHandle CreateFile(string path, uint access, int share, IntPtr security, int mode, int flags, IntPtr template);

    public const int APP=0x4005, BOOT=0x4006;
    public readonly int Pid;
    public readonly string Serial;
    readonly SafeFileHandle handle;
    Hid(SafeFileHandle h, int pid, string serial) { handle=h; Pid=pid; Serial=serial; }
    public void Dispose() { handle.Dispose(); }

    static IEnumerable<string> Paths()
    {
        Guid guid;
        HidD_GetHidGuid(out guid);
        IntPtr set=SetupDiGetClassDevs(ref guid,null,IntPtr.Zero,0x12);
        if (set==new IntPtr(-1)) throw new Win32Exception();
        try {
            InterfaceData info=new InterfaceData();
            info.Size=Marshal.SizeOf(info);
            for(int i=0;;i++) {
                if(!SetupDiEnumDeviceInterfaces(set,IntPtr.Zero,ref guid,i,ref info)) {
                    if(Marshal.GetLastWin32Error()==259) yield break;
                    throw new Win32Exception();
                }
                int size;
                SetupDiGetDeviceInterfaceDetail(set,ref info,IntPtr.Zero,0,out size,IntPtr.Zero);
                if(size<8) throw new Win32Exception();
                IntPtr detail=Marshal.AllocHGlobal(size);
                try {
                    // Unicode cbSize differs by architecture; DevicePath always begins at byte 4.
                    Marshal.WriteInt32(detail,IntPtr.Size==8 ? 8 : 6);
                    if(!SetupDiGetDeviceInterfaceDetail(set,ref info,detail,size,out size,IntPtr.Zero)) throw new Win32Exception();
                    string path=Marshal.PtrToStringUni(IntPtr.Add(detail,4));
                    if(path.IndexOf("vid_cafe&pid_4005",StringComparison.OrdinalIgnoreCase)>=0 ||
                       path.IndexOf("vid_cafe&pid_4006",StringComparison.OrdinalIgnoreCase)>=0) yield return path;
                } finally { Marshal.FreeHGlobal(detail); }
            }
        } finally { SetupDiDestroyDeviceInfoList(set); }
    }
    static Hid Open(string path, bool write)
    {
        SafeFileHandle h=CreateFile(path,write ? 0xc0000000u : 0u,3,IntPtr.Zero,3,0x40000000,IntPtr.Zero);
        if(h.IsInvalid) throw new Win32Exception();
        try {
            Attributes a=new Attributes { Size=12 };
            if(!HidD_GetAttributes(h,ref a)) throw new IOException("Cannot read HID attributes");
            if(a.Vendor!=0xcafe || (a.Product!=APP && a.Product!=BOOT)) return null;
            IntPtr p;
            if(!HidD_GetPreparsedData(h,out p)) throw new IOException("Cannot read HID descriptor");
            Caps c;
            try {
                if(HidP_GetCaps(p,out c)!=0x110000) throw new IOException("Invalid HID capabilities");
            } finally { HidD_FreePreparsedData(p); }
            if(c.Page!=0xff00 || c.Usage!=1) return null;
            if(c.Input!=65 || c.Output!=65) throw new IOException("Expected 65-byte Windows reports");
            byte[] raw=new byte[256];
            if(!HidD_GetSerialNumberString(h,raw,raw.Length)) throw new IOException("Cannot read serial");
            string sn=Encoding.Unicode.GetString(raw).TrimEnd('\0');
            if(sn.Length!=24 || sn.Contains("\0")) throw new IOException("Invalid device serial");
            Hid result=new Hid(h,a.Product,sn);
            h=null;
            return result;
        } finally { if(h!=null) h.Dispose(); }
    }

    public static Hid Select(string serial, bool list, int expected)
    {
        string chosen=null, identity=null;
        int pid=0;
        foreach(string path in Paths()) using(Hid d=Open(path,false)) {
            if(d==null || (serial!=null && !String.Equals(serial,d.Serial,StringComparison.OrdinalIgnoreCase))) continue;
            if(list) { Console.WriteLine("CAFE:{0:X4} {1} {2}",d.Pid,d.Pid==APP?"app":"boot",d.Serial); continue; }
            if(chosen!=null) throw new InvalidOperationException("Ambiguous devices; use --serial or disconnect duplicates");
            chosen=path; identity=d.Serial; pid=d.Pid;
        }
        if(chosen==null || (expected!=0 && expected!=pid)) return null;
        Hid device=Open(chosen,true);
        if(device==null || device.Serial!=identity || device.Pid!=pid) {
            if(device!=null) device.Dispose();
            throw new IOException("Device changed while opening");
        }
        return device;
    }

    [DllImport(KERNEL, SetLastError=true)] static extern unsafe bool WriteFile(SafeFileHandle h, byte* b,int n,out int count,NativeOverlapped* op);
    [DllImport(KERNEL, SetLastError=true)] static extern unsafe bool ReadFile(SafeFileHandle h, byte* b,int n,out int count,NativeOverlapped* op);
    [DllImport(KERNEL, SetLastError=true)] static extern unsafe bool GetOverlappedResult(SafeFileHandle h,NativeOverlapped* op,out int count,bool wait);
    [DllImport(KERNEL)] static extern unsafe bool CancelIoEx(SafeFileHandle h,NativeOverlapped* op);

    unsafe void Transfer(byte[] data,bool write,int timeout)
    {
        using(ManualResetEvent done=new ManualResetEvent(false)) fixed(byte* b=data) {
            NativeOverlapped op=new NativeOverlapped();
            op.EventHandle=done.SafeWaitHandle.DangerousGetHandle();
            int count;
            bool ok=write ? WriteFile(handle,b,65,out count,&op) : ReadFile(handle,b,65,out count,&op);
            if(!ok && Marshal.GetLastWin32Error()!=997) throw new Win32Exception();
            if(!ok && !done.WaitOne(timeout)) {
                // Keep both buffers alive until the kernel completes cancellation.
                CancelIoEx(handle,&op);
                GetOverlappedResult(handle,&op,out count,true);
                throw new TimeoutException(write ? "HID write timeout" : "HID ACK timeout");
            }
            if(!GetOverlappedResult(handle,&op,out count,false)) throw new Win32Exception();
            if(count!=65 || data[0]!=0) throw new IOException("Invalid HID report length or ID");
        }
    }
    public byte[] Exchange(byte[] request,int timeout)
    {
        byte[] data=new byte[65];
        Buffer.BlockCopy(request,0,data,1,64);
        Transfer(data,true,3000);
        Transfer(data,false,timeout);
        byte[] reply=new byte[64];
        Buffer.BlockCopy(data,1,reply,0,64);
        return reply;
    }
}
