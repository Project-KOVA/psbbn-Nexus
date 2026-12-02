#define NXVE_ICON_VTABLE 0x100caa18u
#define NXVE_MISSING_COUNT 5
static const char *const nxve_missing_names[]={"_exit","execve","getrlimit","kill","socketpair"};
extern int nxve_prior_op_1(void *,const int *);
extern int nxve_prior_op_2(void *,const int *);
extern int nxve_prior_op_3(void *,const int *);
extern int nxve_prior_op_4(void *,const int *);
extern int nxve_prior_op_5(void *,const int *);
extern int nxve_prior_op_6(void *,const int *);
extern int nxve_prior_op_7(void *,const int *);
extern int nxve_prior_op_8(void *,const int *);
extern int nxve_prior_op_9(void *,const int *);
extern int nxve_prior_op_10(void *,const int *);
extern int nxve_prior_op_11(void *,const int *);
extern int nxve_prior_op_12(void *,const int *);
extern int nxve_prior_op_101(void *,const int *);
extern int nxve_prior_op_102(void *,const int *);
extern int nxve_prior_op_103(void *,const int *);
extern int nxve_prior_op_104(void *,const int *);
extern int nxve_prior_op_105(void *,const int *);
extern int nxve_prior_op_106(void *,const int *);
static __inline__ int nxve_forward_native(int op,void *amx,const int *p){switch(op){case 1:return nxve_prior_op_1(amx,p);case 2:return nxve_prior_op_2(amx,p);case 3:return nxve_prior_op_3(amx,p);case 4:return nxve_prior_op_4(amx,p);case 5:return nxve_prior_op_5(amx,p);case 6:return nxve_prior_op_6(amx,p);case 7:return nxve_prior_op_7(amx,p);case 8:return nxve_prior_op_8(amx,p);case 9:return nxve_prior_op_9(amx,p);case 10:return nxve_prior_op_10(amx,p);case 11:return nxve_prior_op_11(amx,p);case 12:return nxve_prior_op_12(amx,p);case 101:return nxve_prior_op_101(amx,p);case 102:return nxve_prior_op_102(amx,p);case 103:return nxve_prior_op_103(amx,p);case 104:return nxve_prior_op_104(amx,p);case 105:return nxve_prior_op_105(amx,p);case 106:return nxve_prior_op_106(amx,p);default:return -1;}}
