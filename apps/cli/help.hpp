#pragma once

#include <string_view>

namespace valstore::cli::detail {

inline constexpr std::string_view kHelp =
    "Usage: valstore [options]\n"
    "\n"
    "Options:\n"
    "  --maxmemory <size>  Max memory limit (e.g. 100mb, 1gb, 512kb)\n"
    "  --port <number>     Listen on TCP port (0 selects a free port, default: console mode)\n"
    "  --timeout <seconds> TCP read/write timeout (default: 300, 0 disables)\n"
    "  --help              Show this help\n"
    "\n"
    "Commands:\n"
    "  DEL key [key ...]          KEYS [pattern]\n"
    "  EXISTS key [key ...]       TYPE key\n"
    "  EXPIRE key seconds         TTL key\n"
    "  FLUSHDB                    DBSIZE\n"
    "  MEMORY USAGE key\n"
    "  CONFIG SET maxmemory <size>\n"
    "  CONFIG GET maxmemory\n"
    "  SET key value              GET key\n"
    "  APPEND key value           STRLEN key\n"
    "  MSET k v [k v ...]         MGET key [key ...]\n"
    "  GETSET key value\n"
    "  LPUSH/RPUSH key val [val ...]\n"
    "  LPOP/RPOP key [count]\n"
    "  LLEN/LRANGE/LINDEX/LSET/LINSERT\n"
    "  SADD/SREM/SISMEMBER/SMEMBERS/SCARD\n"
    "  SUNION/SINTER/SDIFF/SMOVE\n"
    "  GEOADD/GEODIST/GEOPOS/GEOSEARCH\n"
    "  GEOSEARCHSTORE dest source FROMLONLAT lon lat BYRADIUS radius unit [ASC|DESC] [COUNT n]\n"
    "  GEOCOORDS key <point_name>\n"
    "  GEOKEYS key\n"
    "  CLEAR\n"
    "  QUIT / EXIT\n";

} // namespace valstore::cli::detail
