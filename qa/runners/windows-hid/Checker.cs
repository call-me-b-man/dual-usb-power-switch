using System;
using System.Linq;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

sealed class Evidence
{
    public string Serial, Error, IdentityViolation;
    public byte[][] Tx = new byte[3][], Rx = new byte[3][];
}

static class Checker
{
    public const string Pass="passed", Fail="failed", Block="blocked";
    public static string Json(object value) { return new JavaScriptSerializer().Serialize(value); }
    public static bool ValidSerial(string s) { return s!=null && Regex.IsMatch(s,@"\A[0-9a-fA-F]{24}\z"); }

    // Serial is set only after Hid.Select has verified PID, usage and both report sizes.
    public static string Evaluate(Evidence e)
    {
        string identity=e.IdentityViolation!=null ? Fail : e.Serial==null ? Block : ValidSerial(e.Serial) ? Pass : Fail;
        string reply=Block, state=Block;
        var headers=new System.Collections.Generic.List<string>();
        var values=new System.Collections.Generic.List<string>();
        bool complete=identity==Pass && e.Error==null, badReply=false, badState=false;
        int previous=-1;
        for(int i=0;i<3;i++) {
            byte seq=new byte[]{254,255,0}[i];
            byte[] t=e.Tx[i], r=e.Rx[i];
            if(t==null || t.Length!=64 || t[0]!=165 || t[1]!=1 || t[2]!=seq || t[3]!=1 || t.Skip(4).Any(x=>x!=0) || r==null || r.Length!=64 || identity!=Pass) {
                complete=false;
                continue;
            }
            headers.Add(BitConverter.ToString(r,0,5));
            if(r[0]!=90 || r[1]!=1 || r[2]!=seq || r[3]!=1 || r[4]!=0) {
                badReply=true;
                continue; // A mismatched response cannot establish status fields.
            }
            uint baud=BitConverter.ToUInt32(r,8);
            int tail=Array.FindIndex(r,22,b=>b!=0);
            values.Add(String.Format("{0:X2}:5={1},6={2},7={3},baud={4},20={5},21={6},firstNonzeroTail={7}",seq,r[5],r[6],r[7],baud,r[20],r[21],tail));
            badState |= r[5]!=3 || r[6]>3 || (previous>=0 && previous!=r[6]) || r[7]!=1 || baud<1200 || baud>460800 || r[20]!=0 || r[21]!=1 || tail>=0;
            previous=r[6];
        }
        reply=badReply ? Fail : complete ? Pass : Block;
        state=badState ? Fail : reply==Pass ? Pass : Block;
        string outcome=new[]{identity,reply,state}.Contains(Fail) ? Fail : state==Pass ? Pass : Block;
        string reason=outcome==Pass ? "FW-001 OK" : String.Format("identity={0}; reply={1}; state={2}; {3}",identity,reply,state,e.Error ?? e.IdentityViolation ?? "see stderr");
        return Json(new {outcome,reason,criterion_results=new[]{
            new {criterion_id="identity",status=identity,actual=e.IdentityViolation ?? (e.Serial==null ? e.Error ?? "no device" : "CAFE:4005 FF00:01 IN/OUT=65/65 SN="+e.Serial)},
            new {criterion_id="reply",status=reply,actual=headers.Count==0 ? "no valid capture" : String.Join(";",headers)},
            new {criterion_id="state",status=state,actual=values.Count==0 ? "no correlated response" : String.Join(";",values)}
        }});
    }
}
