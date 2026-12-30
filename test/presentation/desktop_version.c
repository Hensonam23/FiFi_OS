#include <assert.h>
#include "desktop_version.h"
int main(int argc, char **argv) {
    assert(argc == 2);
    char label[64];
    assert(!desktop_version_read(argv[1],label,sizeof label));
    FILE *f=fopen(argv[1],"w");
    assert(f);
    fputs("FiFi OS linux-desktop V1.050 (build abc, test channel)\n",f);
    fclose(f);
    assert(desktop_version_read(argv[1],label,sizeof label));
    assert(!strcmp(label,"FiFi OS V1.050"));
    f=fopen(argv[1],"w");
    assert(f);
    fputs("FiFi OS linux-desktop V2.10002 (build def, stable channel)\n",f);
    fclose(f);
    assert(desktop_version_read(argv[1],label,sizeof label));
    assert(!strcmp(label,"FiFi OS V2.10002"));
    assert(!desktop_version_read(argv[1],label,8));
    f=fopen(argv[1],"w");
    assert(f);
    fputs("FiFi OS linux-desktop V1.05x\n",f);
    fclose(f);
    assert(!desktop_version_read(argv[1],label,sizeof label));
    puts("[version] running image version, preserved digits and invalid metadata PASS");
}
