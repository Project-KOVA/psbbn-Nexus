/* SPDX-License-Identifier: MIT. Included by the Nexus-owned PsxCore build. */
#include "nexus_ps1_core.h"
static struct nx_ps1_request nx_ps1_expected;
static struct nx_ps1_arguments nx_ps1_args;

static int nx_ps1_entry(int argc,char **argv)
{
    return argc==2 && argv && argv[0] && argv[1] &&
        !strcmp(argv[0],NX_PS1_EXEC) && nx_ps1_token_decode(argv[1],&nx_ps1_expected) &&
        nx_ps1_arguments_build(&nx_ps1_expected,&nx_ps1_args);
}
