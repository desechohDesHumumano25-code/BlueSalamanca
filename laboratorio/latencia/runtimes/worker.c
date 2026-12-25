#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <unistd.h>
#include <sys/wait.h>
#include <openssl/evp.h>
static void fail(const char *s){perror(s); exit(1);}
static void task(const char *line){
 char op[32]; unsigned long n=0;
 if(sscanf(line,"%31s %lu",op,&n)<1)exit(2);
 if(!strcmp(op,"noop"))puts("ok");
 else if(!strcmp(op,"cpu")){
   uint32_t x=1;
   for(unsigned long i=0;i<n;i++)x=UINT32_C(1664525)*x+UINT32_C(1013904223);
   printf("%" PRIu32 "\n",x);
 } else if(!strcmp(op,"file")){
   FILE *f=fopen("fixture.bin","rb"); if(!f)fail("fopen");
   if(fseek(f,0,SEEK_END))fail("fseek"); long sz=ftell(f); if(sz<0)fail("ftell"); rewind(f);
   unsigned char *buf=malloc((size_t)sz); if(!buf)fail("malloc");
   if(fread(buf,1,(size_t)sz,f)!=(size_t)sz)fail("fread"); fclose(f);
   unsigned char digest[EVP_MAX_MD_SIZE]; unsigned int len;
   if(!EVP_Digest(buf,(size_t)sz,digest,&len,EVP_sha256(),NULL))exit(3);free(buf);
   for(unsigned int i=0;i<len;i++)printf("%02x",digest[i]);puts("");
 } else if(!strcmp(op,"spawn")){
   int fds[2], status; if(pipe(fds))fail("pipe"); pid_t pid=fork(); if(pid<0)fail("fork");
   if(pid==0){close(fds[0]); if(dup2(fds[1],STDOUT_FILENO)<0)_exit(126);close(fds[1]);execl("/usr/bin/printf","printf","bridge_ok",(char*)0);_exit(127);}
   close(fds[1]);char buf[128];ssize_t got;while((got=read(fds[0],buf,sizeof buf))>0)fwrite(buf,1,(size_t)got,stdout);
   if(got<0)fail("read");close(fds[0]);if(waitpid(pid,&status,0)<0||!WIFEXITED(status)||WEXITSTATUS(status))exit(4);puts("");
 } else exit(5);
 fflush(stdout);
}
int main(int argc,char **argv){
 if(argc<2)return 2;
 if(!strcmp(argv[1],"serve")){
   char line[128]; puts("ready");fflush(stdout);
   while(fgets(line,sizeof line,stdin)){if(!strcmp(line,"quit\n"))break;task(line);}
 }else{char line[128];snprintf(line,sizeof line,"%s %s",argv[1],argc>2?argv[2]:"");task(line);}
 return 0;
}
