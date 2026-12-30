#define _GNU_SOURCE
#include <elf.h>
#include <openssl/sha.h>
#include <stdlib.h>
#include "verify.h"
#ifndef ROOT
#define ROOT "./"
#endif
static Byte image[8388608];
static Object obj[3];
static int extract(size_t n){
    Elf32_Ehdr h;
    if(n<sizeof h)return 0;
    memcpy(&h,image,sizeof h);
    if(memcmp(h.e_ident,"\177ELF\1\1",6)||h.e_machine!=EM_RISCV||h.e_type!=ET_EXEC||
       h.e_shentsize!=sizeof(Elf32_Shdr)||h.e_phentsize!=sizeof(Elf32_Phdr)||
       h.e_shoff+h.e_shnum*sizeof(Elf32_Shdr)>n||h.e_phoff+h.e_phnum*sizeof(Elf32_Phdr)>n)return 0;
    for(unsigned i=0;i<h.e_shnum;i++){
        Elf32_Shdr s,t;
        memcpy(&s,image+h.e_shoff+i*sizeof s,sizeof s);
        if(s.sh_type!=SHT_SYMTAB||s.sh_link>=h.e_shnum||s.sh_offset+(size_t)s.sh_size>n)continue;
        memcpy(&t,image+h.e_shoff+s.sh_link*sizeof t,sizeof t);
        if(t.sh_offset+(size_t)t.sh_size>n)continue;
        for(unsigned j=0;j+sizeof(Elf32_Sym)<=s.sh_size;j+=sizeof(Elf32_Sym)){
            Elf32_Sym a;
            memcpy(&a,image+s.sh_offset+j,sizeof a);
            if(ELF32_ST_TYPE(a.st_info)!=STT_OBJECT||a.st_size<2||a.st_size>1024||a.st_name>=t.sh_size)continue;
            const char *name=(char*)image+t.sh_offset+a.st_name;
            if(!memchr(name,0,t.sh_size-a.st_name)||!strcasestr(name,"desc"))continue;
            int k=strcasestr(name,"report")?2:(strcasestr(name,"cfg")||strcasestr(name,"conf"))?1:strcasestr(name,"dev")?0:-1;
            if(k<0)continue;
            for(unsigned l=0;l<h.e_phnum;l++){
                Elf32_Phdr p;
                memcpy(&p,image+h.e_phoff+l*sizeof p,sizeof p);
                size_t d=a.st_value-p.p_vaddr;
                if(p.p_type!=PT_LOAD||d+a.st_size>p.p_filesz||p.p_offset+d+a.st_size>n)continue;
                if(obj[k].n)return 0;
                obj[k]=(Object){image+p.p_offset+d,a.st_size,p.p_offset+d};
                break;
            }
        }
    }
    return obj[0].n&&obj[1].n&&obj[2].n;
}
static void hex(const Byte *p,unsigned n){
    for(unsigned i=0;i<n;i++)printf("%02x",p[i]);
}
static void item(const char *key,int ok,int valid){
    printf("{\"criterion_id\":\"%s\",\"status\":\"%s\",\"actual\":\"",key,
           valid?(ok?"passed":"failed"):"blocked");
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"calibrate")){
        Byte d[18]={18,1,[17]=1};
        Byte c[]={9,2,88,0,3,1,0,128,50,8,11,0,2,2,2,1,0,
          9,4,0,0,1,2,2,1,0,7,5,129,3,8,0,10,9,4,1,0,2,10,0,0,0,
          7,5,2,2,64,0,0,7,5,130,2,64,0,0,9,4,2,0,2,3,0,0,0,
          9,33,17,1,0,1,34,19,0,7,5,3,3,64,0,1,7,5,131,3,64,0,1};
        Byte b[]={6,0,255,9,1,161,1,117,8,149,64,9,1,129,2,9,2,145,2,192};
        c[72]=sizeof b;
        Object D={d,sizeof d,0},C={c,sizeof c,0},B={b,sizeof b,0};
        Result r=verify(D,C,B);
        if(!r.layout||!r.eps||!r.hid)return 1;
        c[11]=1;if(verify(D,C,B).layout)return 2;c[11]=0;
        c[85]=63;if(verify(D,C,B).eps)return 3;c[85]=64;
        b[10]=63;if(verify(D,C,B).hid)return 4;b[10]=65;if(verify(D,C,B).hid)return 5;
        b[10]=64;b[11]=133;if(verify(D,C,B).hid)return 6;
        if(extract(0)||extract(100))return 7;
        puts("Synthetic only: nominal, IAD, EP83=63, counts 63/65, report ID, empty/invalid ELF OK");
        return 0;
    }
    FILE *f=fopen(ROOT "candidate.elf","rb");
    size_t n=f?fread(image,1,sizeof image,f):0;
    if(f)fclose(f);
    Byte hash[32];SHA256(image,n,hash);
    int valid=n<sizeof image&&extract(n);
    Result r=verify(obj[0],obj[1],obj[2]);
    printf("{\"outcome\":\"%s\",\"reason\":\"%s SHA256=",valid?(r.layout&&r.eps&&r.hid?"passed":"failed"):"blocked",valid?"ELF":"missing or ambiguous ELF evidence");
    hex(hash,32);
    printf("\",\"criterion_results\":[");
    item("layout",r.layout,valid);
    printf("interfaces_mask=%x IAD=%u device@%x=",r.ifs,r.iad,obj[0].off);hex(obj[0].p,obj[0].n);
    printf("\"},");item("eps",r.eps,valid);
    printf("mask[81,02,82,03,83]=%x config@%x=",r.mask,obj[1].off);hex(obj[1].p,obj[1].n);
    printf("\"},");item("hid",r.hid,valid);
    printf("page=%x id_present=%u IN=%u OUT=%u bits advertised=%u report@%x=",r.page,r.id,r.in,r.out,r.len,obj[2].off);hex(obj[2].p,obj[2].n);
    puts("\"}]}");
    return 0;
}
