typedef struct {unsigned int cod,dat,heap,top,entry,offset;const char *literal;} nxvr_signature;
static const nxvr_signature nxvr_scripts[]={{2812u,102624u,115920u,126160u,37188u,6064u,"BrowserHDDURL"},{3628u,151376u,173732u,183972u,46168u,8968u,"BRDEVMODE"},{1036u,15380u,20304u,25424u,556u,4764u,"/opt0/cache/ictmp%04d"},{1204u,15568u,21816u,26936u,2508u,4400u,"BRSRCURL"}};
extern int nxvr_prior_open(void *,const int *);
extern int nxvr_prior_arg(void *,const int *);
extern int nxvr_prior_attach(void *,const int *);
extern int nxvr_prior_set_pub(void *,const int *);
extern int nxvr_prior_get_pub(void *,const int *);
extern int nxvr_prior_send(void *,const int *);
extern int nxvr_prior_send_str(void *,const int *);
extern int nxvr_prior_recv(void *,const int *);
extern int nxvr_prior_xml(void *,const int *);
extern int nxvr_prior_aval_get(void *,const int *);
extern int nxvr_prior_aval_set(void *,const int *);
extern int nxvr_prior_free(void *,const int *);
extern void *nxvr_hook_get(void *,unsigned int);
#ifndef NXVR_SOURCE_HELPER
#define NXVR_SOURCE_HELPER "/opt0/bn/nexus/vmc/nexus-vmc-worker"
#endif
#ifndef NXVR_BACKING
#define NXVR_BACKING "/opt0/bn/nexus/vmc/vmc-test.exfat"
#endif
#ifndef NXVR_CACHE_HELPER
#define NXVR_CACHE_HELPER "/opt0/bn/nexus/vmc/nexus-vmc-cache-worker"
#endif
#ifndef NXVR_CACHE_BASE
#define NXVR_CACHE_BASE "/opt0/bn/nexus/vmc/cache"
#endif
#ifndef NXVR_DAMAGED
#define NXVR_DAMAGED "/opt0/bn/nexus/vmc/damaged-icon.cache"
#endif
