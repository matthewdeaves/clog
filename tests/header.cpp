/* A caller of clog for the `test_header_*` tests, compiled as C89 and as C++ */
#include "clog.h"

int main(void)
{
    int rc = clog_init("HeaderTest", CLOG_LVL_WARN);

    CLOG_ERR("a message only");
    CLOG_ERR("with a number %d", rc);
    clog_shutdown();
    return rc;
}
