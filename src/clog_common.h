/*
 * clog_common.h — private: settings, setters and level names shared by the
 * two backends.  It defines public functions, so include it from exactly one
 * of clog_posix.c or clog_mac.c.  A header rather than a .c file, so that
 * builds which compile one backend by name keep working.
 */

#ifndef CLOG_COMMON_H
#define CLOG_COMMON_H

#include "clog.h"

static struct {
    ClogLevel         min_level;
    int               initialized;
    const char       *custom_file;
    int               append;
    int               flush_mode;
    ClogNetworkSink   net_sink;
    void             *net_sink_data;
} clog_cfg;

int clog_set_append(int enable)
{
    if (clog_cfg.initialized)
        return -1;
    clog_cfg.append = enable;
    return 0;
}

void clog_set_level(ClogLevel level)
{
    clog_cfg.min_level = level;
}

int clog_set_file(const char *filename)
{
    if (clog_cfg.initialized)
        return -1;
    clog_cfg.custom_file = filename;
    return 0;
}

int clog_set_flush(int mode)
{
    if (clog_cfg.initialized)
        return -1;
    clog_cfg.flush_mode = mode;
    return 0;
}

void clog_set_network_sink(ClogNetworkSink fn, void *user_data)
{
    clog_cfg.net_sink = fn;
    clog_cfg.net_sink_data = user_data;
}

const char *clog_level_name(ClogLevel level)
{
    switch (level) {
    case CLOG_LVL_ERR:  return "ERR";
    case CLOG_LVL_WARN: return "WRN";
    case CLOG_LVL_INFO: return "INF";
    case CLOG_LVL_DBG:  return "DBG";
    default:            return "???";
    }
}

#endif /* CLOG_COMMON_H */
