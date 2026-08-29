// Reports the kernel-specific limits that determine the largest safe -g.
#define CL_TARGET_OPENCL_VERSION 100
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <CL/cl.h>
#define MAXSRC 4000000
int main(int argc,char**argv){
  unsigned pi=1,di=0; const char* filt="erratic_flush_five";
  for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"-p"))pi=atoi(argv[++i]);
    else if(!strcmp(argv[i],"-d"))di=atoi(argv[++i]); else if(!strcmp(argv[i],"-f"))filt=argv[++i]; }
  char*code=malloc(MAXSRC),*buf=malloc(MAXSRC);
  snprintf(code,MAXSRC,"#include \"filters/%s.cl\"\n\n",filt);
  FILE*fp=fopen("search.cl","r"); if(!fp){fprintf(stderr,"run from repo root\n");return 1;}
  size_t n=fread(buf,1,MAXSRC-1,fp); buf[n]=0; fclose(fp); strcat(code,buf);
  size_t cs=strlen(code);
  cl_platform_id pl[8]; cl_uint np; clGetPlatformIDs(8,pl,&np);
  cl_device_id dv[8]; cl_uint nd; clGetDeviceIDs(pl[pi],CL_DEVICE_TYPE_ALL,8,dv,&nd);
  cl_device_id d=dv[di]; char nm[256]={0};
  clGetDeviceInfo(d,CL_DEVICE_NAME,sizeof nm,nm,NULL);
  cl_int e; cl_context c=clCreateContext(NULL,1,&d,NULL,NULL,&e);
  cl_program p=clCreateProgramWithSource(c,1,(const char**)&code,&cs,&e);
  e=clBuildProgram(p,1,&d,"-I \".\"",NULL,NULL);
  if(e){ char lg[8192]; clGetProgramBuildInfo(p,d,CL_PROGRAM_BUILD_LOG,sizeof lg,lg,NULL);
    printf("build failed: %s\n",lg); return 1; }
  cl_kernel k=clCreateKernel(p,"search",&e);
  size_t wg=0,pref=0; cl_ulong pm=0,lm=0;
  clGetKernelWorkGroupInfo(k,d,CL_KERNEL_WORK_GROUP_SIZE,sizeof wg,&wg,NULL);
  clGetKernelWorkGroupInfo(k,d,CL_KERNEL_PREFERRED_WORK_GROUP_SIZE_MULTIPLE,sizeof pref,&pref,NULL);
  clGetKernelWorkGroupInfo(k,d,CL_KERNEL_PRIVATE_MEM_SIZE,sizeof pm,&pm,NULL);
  clGetKernelWorkGroupInfo(k,d,CL_KERNEL_LOCAL_MEM_SIZE,sizeof lm,&lm,NULL);
  size_t dmax=0; clGetDeviceInfo(d,CL_DEVICE_MAX_WORK_GROUP_SIZE,sizeof dmax,&dmax,NULL);
  printf("device                : %s\n",nm);
  printf("filter                : %s\n",filt);
  printf("device max work group : %zu\n",dmax);
  printf("KERNEL max work group : %zu   <-- largest safe -g\n",wg);
  printf("preferred multiple    : %zu\n",pref);
  printf("private mem / item    : %llu bytes\n",(unsigned long long)pm);
  printf("local mem / group     : %llu bytes\n",(unsigned long long)lm);
  printf("\n");
  printf("  -> largest valid -g is %zu. Immolate sets localSize = -g, so a larger\n", wg);
  printf("     value fails at clEnqueueNDRangeKernel with CL_OUT_OF_RESOURCES (-5).\n");
  printf("     This is the KERNEL limit, which is lower than the device limit (%zu)\n", dmax);
  printf("     because each work-item needs %llu bytes of private memory.\n",(unsigned long long)pm);
  if (pref && wg >= pref) printf("     Prefer a multiple of %zu.\n", pref);
  return 0;
}
