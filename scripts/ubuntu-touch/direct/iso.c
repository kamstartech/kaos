/* Runs a command with its own private mounts; Android's unshare cannot do that. */
#define _GNU_SOURCE
#include <sched.h>
#include <stdio.h>
#include <sys/mount.h>
#include <unistd.h>
int main(int c,char**v){if(c<2||unshare(CLONE_NEWNS)||mount(0,"/",0,MS_REC|MS_PRIVATE,0)){perror("isolate");return 1;}execvp(v[1],v+1);perror(v[1]);return 1;}
