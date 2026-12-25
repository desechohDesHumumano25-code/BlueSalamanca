#define _GNU_SOURCE
#include <unistd.h>
#include <spawn.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <errno.h>
extern char **environ;
int main(int argc,char **argv){
 if(argc<2)return 2;
 int p[2];if(pipe(p))return 3;
 posix_spawn_file_actions_t a; if(posix_spawn_file_actions_init(&a))return 3;
 posix_spawn_file_actions_adddup2(&a,p[1],STDOUT_FILENO);
 posix_spawn_file_actions_addclose(&a,p[0]);
 posix_spawn_file_actions_addclose(&a,p[1]);
 posix_spawn_file_actions_addopen(&a,STDIN_FILENO,"/dev/null",0,0);
 pid_t pid;struct timespec t0,t1;struct rusage ru;int status=0;
 clock_gettime(CLOCK_MONOTONIC,&t0);
 int err=posix_spawnp(&pid,argv[1],&a,NULL,&argv[1],environ);
 posix_spawn_file_actions_destroy(&a);close(p[1]);if(err){errno=err;perror("spawn");return 4;}
 char b[256];ssize_t n;while((n=read(p[0],b,sizeof b))>0){if(fwrite(b,1,(size_t)n,stdout)!=(size_t)n)return 5;}
 close(p[0]); if(n<0 || wait4(pid,&status,0,&ru)<0)return 6;
 clock_gettime(CLOCK_MONOTONIC,&t1);
 if(!WIFEXITED(status)||WEXITSTATUS(status)!=0)return 7;
 double wall=(t1.tv_sec-t0.tv_sec)*1000.0+(t1.tv_nsec-t0.tv_nsec)/1e6;
 printf("METRICS %.9f %.6f %.6f %ld %ld %ld %ld %ld\n",
 wall,ru.ru_utime.tv_sec*1000.0+ru.ru_utime.tv_usec/1000.0,ru.ru_stime.tv_sec*1000.0+ru.ru_stime.tv_usec/1000.0,
 ru.ru_maxrss,ru.ru_inblock,ru.ru_oublock,ru.ru_nvcsw,ru.ru_nivcsw);
 return 0;
}
