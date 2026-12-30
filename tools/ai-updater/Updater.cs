using System;
using System.IO;
using System.Diagnostics;
using System.ComponentModel;
using System.Threading;
using System.Collections.Generic;

static class Updater
{
    static byte sequence;
    static string stage="arguments";
    const string HELP="ai-updater (list | enter | flash application.bin) [--serial <24 chars>]";

    static byte[] Load(string path)
    {
        stage="image";
        if(!String.Equals(Path.GetExtension(path),".bin",StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException("Expected application .bin");
        using(FileStream f=File.OpenRead(path)) {
            long n=f.Length;
            if(n<128 || n>20464 || n%4!=0) throw new InvalidDataException("Expected 128..20464 bytes, multiple of 4");
            byte[] image=new BinaryReader(f).ReadBytes((int)n);
            if(image.Length!=n || image[4]!='A' || image[5]!='I' || image[6]!='0' || image[7]!='1') throw new InvalidDataException("Missing AI01 at offset 4 or truncated file");
            if(image[0]!=0x6f || (image[1]&15)!=0) throw new InvalidDataException("Invalid application reset instruction");
            return image;
        }
    }
    static uint Crc32(byte[] image)
    {
        uint crc=0xffffffffu;
        foreach(byte b in image) {
            crc^=b;
            for(int i=0;i<8;i++) crc=(crc>>1)^((crc&1)!=0 ? 0xedb88320u : 0u);
        }
        return ~crc;
    }
    static void Put(byte[] data,int index,uint value)
    {
        for(int i=0;i<4;i++) data[index+i]=(byte)(value>>(8*i));
    }
    static byte[] Request(byte cmd)
    {
        byte[] q=new byte[64];
        q[1]=1; q[2]=unchecked(++sequence); q[3]=cmd;
        return q;
    }
    static byte[] Send(Hid d,byte[] q,int expected)
    {
        bool boot=d.Pid==Hid.BOOT;
        q[0]=(byte)(boot ? 0xb5 : 0xa5);
        byte[] r=d.Exchange(q,boot && q[3]!=2 ? 15000 : 3000);
        if(r[0]!=(boot ? 0x5b : 0x5a) || r[1]!=1 || r[2]!=q[2] || r[3]!=q[3]) throw new IOException("ACK header/sequence mismatch");
        if(r[4]!=0) {
            string[] errors={"OK","format","state/range","Flash","CRC"};
            throw new IOException("Device status "+r[4]+(boot && r[4]<errors.Length ? ": "+errors[r[4]] : ""));
        }
        if(boot) {
            uint actual=BitConverter.ToUInt32(r,8); // Windows is little-endian.
            if(actual!=expected) throw new IOException("ACK count "+actual+", expected "+expected);
        }
        return r;
    }
    static void Status(Hid d)
    {
        stage="app STATUS";
        byte[] r=Send(d,Request(1),0);
        if(r[5]!=3 || r[7]!=1 || r[21]!=1) throw new InvalidDataException("Unexpected app status or upgrade unsupported");
    }
    static void Enter(Hid d)
    {
        Status(d);
        stage="app ENTER";
        byte[] q=Request(0x7f);
        Buffer.BlockCopy(new byte[]{0x49,0x53,0x50,0x21},0,q,4,4);
        Send(d,q,0);
    }
    static void Flash(Hid d,byte[] image,uint crc)
    {
        stage="BEGIN";
        byte[] q=Request(1);
        Put(q,4,(uint)image.Length); Put(q,8,crc);
        Buffer.BlockCopy(image,0,q,12,8);
        Send(d,q,0);
        for(int pos=0;pos<image.Length;pos+=56) {
            stage="DATA offset "+pos;
            int length=Math.Min(56,image.Length-pos);
            q=Request(2);
            Put(q,4,(uint)pos);
            Buffer.BlockCopy(image,pos,q,8,length);
            Send(d,q,pos+length);
            if(pos%3584==0 || pos+length==image.Length) Console.WriteLine("ACK {0}/{1}",pos+length,image.Length);
        }
        stage="FINISH";
        Send(d,Request(3),image.Length);
    }
    static Hid WaitFor(string sn,int pid)
    {
        stage="waiting for "+pid.ToString("X4");
        Console.WriteLine(stage);
        Stopwatch timer=Stopwatch.StartNew();
        string last="not present";
        while(timer.ElapsedMilliseconds<20000) {
            try {
                Hid d=Hid.Select(sn,false,pid);
                if(d!=null) return d;
            } catch(Win32Exception e) { last=e.Message; }
              catch(IOException e) { last=e.Message; }
              catch(InvalidOperationException e) { last=e.Message; }
            Thread.Sleep(150);
        }
        throw new TimeoutException("20 s re-enumeration timeout: "+last);
    }
    static int Main(string[] args)
    {
        try {
            List<string> a=new List<string>(args);
            if(a.Count==1 && (a[0]=="--help" || a[0]=="-h")) { Console.WriteLine(HELP); return 0; }
            string sn=null;
            int index=a.IndexOf("--serial");
            if(index>=0) {
                if(index+1>=a.Count || a[index+1].Length!=24) throw new ArgumentException(HELP);
                sn=a[index+1]; a.RemoveRange(index,2);
            }
            bool flash=a.Count==2 && a[0]=="flash";
            if(!flash && (a.Count!=1 || (a[0]!="list" && a[0]!="enter"))) throw new ArgumentException(HELP);
            byte[] image=flash ? Load(a[1]) : null;
            uint crc=flash ? Crc32(image) : 0;
            if(flash) Console.WriteLine("Image {0} bytes CRC32 {1:X8}",image.Length,crc);
            stage="enumeration";
            bool fromApp;
            using(Hid d=Hid.Select(sn,a[0]=="list",0)) {
                if(a[0]=="list") return 0;
                if(d==null) throw new IOException("No matching HID device");
                sn=d.Serial;
                Console.WriteLine("Target {0} CAFE:{1:X4}",sn,d.Pid);
                fromApp=d.Pid==Hid.APP;
                if(fromApp) Enter(d);
                else if(flash) Flash(d,image,crc);
            }
            if(fromApp) using(Hid boot=WaitFor(sn,Hid.BOOT)) {
                if(flash) Flash(boot,image,crc);
            }
            if(!flash) { Console.WriteLine("Boot ready"); return 0; }
            using(Hid app=WaitFor(sn,Hid.APP)) Status(app);
            Console.WriteLine("Upgrade complete; app STATUS OK");
            return 0;
        } catch(Exception e) {
            Console.Error.WriteLine("Error [{0}]: {1}",stage,e.Message);
            return stage=="arguments" || stage=="image" ? 2 : 1;
        }
    }
}
