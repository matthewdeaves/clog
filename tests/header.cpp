// A C++ caller of clog, for tests/header.sh
#include "clog.h"

int main()
{
    int rc = clog_init("HeaderTest", CLOG_LVL_WARN);
    CLOG_ERR("from C++ %d", rc);
    clog_shutdown();
    return rc;
}
