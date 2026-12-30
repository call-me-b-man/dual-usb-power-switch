using System;
using System.Web.Script.Serialization;
using System.Linq;
class Calibration
{
    static int errors;
    static void Baud(byte[] b,uint n) { BitConverter.GetBytes(n).CopyTo(b,8); }
    static void Check(string name,string expected,Action<Evidence> change)
    {
        var e=new Evidence {Serial="0123456789ABCDEFabcdef01"};
        for(int i=0;i<3;i++) {
            byte seq=new byte[]{0xfe,0xff,0}[i];
            e.Tx[i]=new byte[64]; e.Rx[i]=new byte[64];
            new byte[]{0xa5,1,seq,1}.CopyTo(e.Tx[i],0);
            new byte[]{0x5a,1,seq,1,0,3,3,1}.CopyTo(e.Rx[i],0);
            Baud(e.Rx[i],115200); e.Rx[i][21]=1;
        }
        change(e);
        var result=new JavaScriptSerializer().DeserializeObject(Checker.Evaluate(e));
        dynamic v=result;
        string actual=v["outcome"].Substring(0,1);
        foreach(dynamic item in v["criterion_results"]) actual+=item["status"].Substring(0,1);
        if(actual!=expected) errors++;
        Console.WriteLine(Checker.Json(new {name,expected,actual,match=actual==expected,e,result}));
    }
    static int Main()
    {
        Check("normal","pppp",e=>{});
        Check("limits","pppp",e=>{Baud(e.Rx[0],1200); Baud(e.Rx[2],460800); foreach(var b in e.Rx)b[6]=0;});
        Check("serial","ffbb",e=>e.Serial=new string('G',24));
        Check("caps","ffbb",e=>e.IdentityViolation="Expected 65-byte Windows reports");
        foreach(int k in new[]{0,1,2,3,4}) Check("header"+k,"fpfb",e=>e.Rx[2][k]^=1);
        foreach(int k in new[]{5,6,7,20,21,22,63}) Check("state"+k,"fppf",e=>e.Rx[1][k]++);
        Check("unstable","fppf",e=>e.Rx[1][6]=2);
        Check("low","fppf",e=>Baud(e.Rx[0],1199));
        Check("high","fppf",e=>Baud(e.Rx[2],460801));
        Check("missing","bpbb",e=>e.Rx[1]=null);
        Check("truncated","bpbb",e=>e.Rx[2]=new byte[63]);
        Check("wrong stimulus","bpbb",e=>e.Tx[0][63]=1);
        foreach(string error in new[]{"no device","ambiguous"}) Check(error,"bbbb",e=>{e.Serial=null;e.Error=error;e.Tx=new byte[3][];e.Rx=new byte[3][];});
        Check("failure then timeout","fpbf",e=>{e.Rx[0][20]=1;e.Rx[2]=null;e.Error="timeout";});
        return errors;
    }
}
