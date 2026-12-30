using System;
using System.IO;
using System.Text;
using System.Reflection;
using System.Collections.Generic;
using System.Linq;
[assembly: AssemblyVersion("1.0.0.0")]
static class Runner
{
    static void Capture(Evidence e)
    {
        // Count candidates before Open filters out nonmatching usages. Pin this dependency to Hid.cs.
        var paths=(IEnumerable<string>)typeof(Hid).GetMethod("Paths",BindingFlags.Static|BindingFlags.NonPublic).Invoke(null,null);
        var candidates=paths.ToArray();
        Console.Error.WriteLine(Checker.Json(candidates));
        if(candidates.Length!=1 || candidates[0].IndexOf("vid_cafe&pid_4005",StringComparison.OrdinalIgnoreCase)<0) {
            e.Error="Expected one application HID; candidates="+candidates.Length;
            return;
        }
        using(var device=Hid.Select(null,false,Hid.APP)) {
            if(device==null) {
                // Recheck the same path: a vanished device throws, a descriptor mismatch returns null.
                var open=typeof(Hid).GetMethod("Open",BindingFlags.Static|BindingFlags.NonPublic);
                using(var probe=(Hid)open.Invoke(null,new object[]{candidates[0],false})) {
                    if(probe==null) e.IdentityViolation="HID attributes or usage mismatch on CAFE:4005 path";
                    else e.Error="Device changed during selection";
                }
                return;
            }
            e.Serial=device.Serial;
            Console.Error.WriteLine("Open CAFE:{0:X4} FF00:01 65/65 serial={1}",device.Pid,Checker.Json(e.Serial));
            if(!Checker.ValidSerial(e.Serial)) return;
            for(int i=0;i<3;i++) {
                var q=e.Tx[i]=new byte[64];
                q[0]=0xA5; q[1]=1; q[2]=(byte)((254+i)&255); q[3]=1;
                Console.Error.WriteLine("{0:o} TX {1}",DateTime.UtcNow,BitConverter.ToString(q));
                e.Rx[i]=device.Exchange(q,3000);
                Console.Error.WriteLine("{0:o} RX {1}",DateTime.UtcNow,BitConverter.ToString(e.Rx[i]));
            }
        }
    }
    static void Main()
    {
        Console.OutputEncoding=new UTF8Encoding(false);
        var e=new Evidence();
        try { Capture(e); }
        catch(Exception ex) {
            Console.Error.WriteLine(ex);
            if(ex is IOException && (ex.Message=="Invalid device serial" || ex.Message=="Expected 65-byte Windows reports")) e.IdentityViolation=ex.Message;
            else e.Error=ex.GetType().Name+": "+ex.Message;
        }
        Console.WriteLine(Checker.Evaluate(e));
    }
}
