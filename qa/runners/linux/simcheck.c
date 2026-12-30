#include <fcntl.h>
#include <openssl/sha.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#ifndef ROOT
#define ROOT "./"
#endif
static const char *basic[]={"mounted","cdc","hid","blocked","recovery"};
static const char *isp[]={"short","magic","tail","full","prior","reset","reply","off","delay","once"};
static const char *update[]={"format","header","bounds","order","flash","crc","power","minimum","maximum","damage"};
static const char **keys;
static int count;
static const char *expected_digest;
static int parse(const char *s,size_t n,int v[10]){
    if(n&&s[n-1]=='\n')n--;
    if(n&&s[n-1]=='\r')n--;
    size_t pos=0;
    for(int i=0;i<count;i++){
        size_t k=strlen(keys[i]);
        if(pos+k+2>n||memcmp(s+pos,keys[i],k)||s[pos+k]!='=')return 0;
        pos+=k+1;
        if(s[pos]!='0'&&s[pos]!='1')return 0;
        v[i]=s[pos++]-'0';
        if(i!=count-1&&(pos>=n||s[pos++]!=' '))return 0;
    }
    return pos==n;
}
static const char *judge(int valid,int code,int value){
    if(!valid)return "blocked";
    return code||!value?"failed":"passed";
}
static int calibrate(void){
    char s[128];
    strcpy(s,keys==update ? "format=1 header=1 bounds=1 order=1 flash=1 crc=1 power=1 minimum=1 maximum=1 damage=1\n" : keys==isp ? "short=1 magic=1 tail=1 full=1 prior=1 reset=1 reply=1 off=1 delay=1 once=1\n" :
                         "mounted=1 cdc=1 hid=1 blocked=1 recovery=1\n");
    int v[10];
    if(!parse(s,strlen(s),v)||strcmp(judge(1,0,v[4]),"passed"))return 1;
    if(strcmp(judge(1,2,1),"failed")||strcmp(judge(0,0,1),"blocked"))return 2;
    for(int i=0;i<count;i++){
        char *p=strstr(s,keys[i])+strlen(keys[i])+1;
        *p='0';
        if(!parse(s,strlen(s),v)||strcmp(judge(1,0,v[i]),"failed"))return 3;
        *p='2';if(parse(s,strlen(s),v))return 4;
        *p='1';
    }
    if(parse(s,0,v)||parse(s,strlen(s)-2,v)||parse(s,strlen(s)+1,v))return 5;
    printf("%d fields: all ones; exit 2; each zero; each invalid 2; empty, truncated and trailing NUL OK\n",count);
    return 0;
}
static int execute(char digest[65],char raw[256],size_t *n){
    int fd=open(keys==update?ROOT "update-sim":ROOT "usb-sim",O_RDONLY);
    if(fd<0)return -1;
    SHA256_CTX ctx;SHA256_Init(&ctx);
    unsigned char buffer[8192],hash[32];ssize_t bytes;
    while((bytes=read(fd,buffer,sizeof buffer))>0)SHA256_Update(&ctx,buffer,bytes);
    if(bytes<0||lseek(fd,0,SEEK_SET)<0)return -1;
    SHA256_Final(hash,&ctx);
    for(int i=0;i<32;i++)sprintf(digest+2*i,"%02x",hash[i]);
    if(strcmp(digest,expected_digest)){
        close(fd);return -1;
    }
    char path[]=ROOT "sim-XXXXXX";
    if(!mkdtemp(path)||chdir(path))return -1;
    fprintf(stderr,"raw directory=%s\n",path);
    int out=open("stdout.log",O_RDWR|O_CREAT|O_EXCL,0600);
    int err=open("stderr.log",O_WRONLY|O_CREAT|O_EXCL,0600);
    if(out<0||err<0)return -1;
    pid_t pid=fork();
    if(pid<0)return -1;
    if(!pid){
        if(dup2(out,1)<0||dup2(err,2)<0)_exit(127);
        alarm(20);
        char *args[]={"usb-sim",keys==isp?"isp":NULL,NULL},*env[]={"LC_ALL=C",NULL};
        fexecve(fd,args,env);
        perror("exec usb-sim");_exit(127);
    }
    close(fd);close(err);
    int status;
    while(waitpid(pid,&status,0)<0)if(errno!=EINTR)return -1;
    ssize_t got=pread(out,raw,256,0);close(out);
    if(got<0||!WIFEXITED(status))return -1;
    *n=got;
    return WEXITSTATUS(status);
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"calibrate")){
        keys=basic;count=5;
        if(calibrate())return 1;
        keys=isp;count=10;
        if(calibrate())return 1;
        keys=update;
        return calibrate();
    }
    for(int i=1;i<argc;i++)fprintf(stderr,"arg%d=%s\n",i,argv[i]);
    /* test-anything prepends its frozen entry path to the user arguments. */
    if(argc==4){argv++;argc--;}
    if(argc==3&&!strcmp(argv[1],"basic")){keys=basic;count=5;}
    else if(argc==3&&!strcmp(argv[1],"isp")){keys=isp;count=10;}
    else if(argc==3&&!strcmp(argv[1],"update")){keys=update;count=10;} else return 2;
    expected_digest=argv[2];
    char digest[65]="unknown",raw[256];size_t n=0;
    int v[10]={0},code=execute(digest,raw,&n);
    int valid=code>=0&&parse(raw,n,v);
    int all=1; for(int i=0;i<count;i++)all &= v[i];
    printf("{\"outcome\":\"%s\",\"reason\":\"simulation SHA256=%s exit=%d valid=%d\",\"criterion_results\":[",judge(valid,code,all),digest,code,valid);
    for(int i=0;i<count;i++){
        printf("%s{\"criterion_id\":\"%s\",\"status\":\"%s\",\"actual\":\"%s=%s exit=%d\"}",
               i?",":"",keys[i],judge(valid,code,v[i]),keys[i],valid?(v[i]?"1":"0"):"invalid",code);
    }
    puts("]}");
    return 0;
}
