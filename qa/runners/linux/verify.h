#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef unsigned char Byte;
typedef struct {const Byte *p; unsigned n,off;} Object;
typedef struct {int layout,eps,hid; unsigned in,out,page,id,len,mask,ifs,iad;} Result;
static unsigned word(const Byte *p){return p[0]+256u*p[1];}

static Result verify(Object dev,Object cfg,Object report){
    Result r={0};
    const Byte *c=cfg.p;
    if(dev.n<18||cfg.n<9||!report.n)return r;
    r.layout=dev.n==18&&dev.p[0]==18&&dev.p[1]==1&&dev.p[17]==1&&
        c[0]==9&&c[1]==2&&word(c+2)==cfg.n&&c[4]==3;
    int iface=-1,hd=0;
    r.eps=1;
    const unsigned classes[]={2,10,3}, counts[]={1,2,2};
    const unsigned addresses[]={0x81,2,0x82,3,0x83};
    const int owners[]={0,1,1,2,2};
    for(unsigned i=9;i<cfg.n;){
        const Byte *p=c+i;
        if(cfg.n-i<2||p[0]<2||p[0]>cfg.n-i){
            r.layout=r.eps=0;return r;
        }
        if(p[1]==11){
            r.iad++;
            r.layout &= p[0]==8&&!r.ifs&&!p[2]&&p[3]==2&&p[4]==2;
        }else if(p[1]==4){
            if(p[0]!=9||p[2]>2){r.layout=r.eps=0;return r;}
            iface=p[2];
            r.layout &= !(r.ifs&(1u<<iface))&&!p[3]&&p[5]==classes[iface];
            r.ifs|=1u<<iface;
            r.eps &= p[4]==counts[iface];
        }else if(p[1]==5){
            unsigned k=0;
            if(p[0]!=7){r.eps=0;i+=p[0];continue;}
            while(k<5&&addresses[k]!=p[2])k++;
            r.eps &= k<5&&owners[k]==iface&&!(r.mask&(1u<<k))&&
                (p[3]&3)==(iface==1?2:3)&&(iface!=2||word(p+4)==64);
            r.mask|=1u<<k;
        }else if(p[1]==0x21&&iface==2&&p[0]>=9&&p[5]&&p[6]==0x22){
            hd++;r.len=word(p+7);
        }else if(p[1]==2)r.layout=0;
        i+=p[0];
    }
    r.layout &= r.ifs==7&&r.iad==1;
    r.eps &= r.mask==31;
    unsigned size=0,count=0,depth=0,app=0;
    for(unsigned i=0;i<report.n;){
        unsigned tag=report.p[i++],n=tag&3,v=0;
        if(n==3)n=4;
        if(tag==254||n>report.n-i)return r;
        for(unsigned j=0;j<n;j++)v|=(unsigned)report.p[i++]<<(8*j);
        switch(tag&252){
        case 4:r.page=v;break;
        case 0x74:size=v;break;
        case 0x94:count=v;break;
        case 0x84:r.id=1;break;
        case 0xa0:if(!depth&&v==1&&r.page==0xff00)app++;depth++;break;
        case 0xc0:if(!depth)return r;depth--;break;
        case 0x80:case 0x90:
            if(!depth||r.page!=0xff00||!size||!count||size>512||count>512)return r;
            if((tag&252)==0x80)r.in+=size*count;else r.out+=size*count;
            if(r.in>512||r.out>512)return r;
            break;
        case 0xa4:case 0xb4:return r;
        }
    }
    r.hid=hd==1&&r.len==report.n&&app&&!depth&&!r.id&&r.in==512&&r.out==512;
    return r;
}
