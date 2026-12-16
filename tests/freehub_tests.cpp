// Logic checks, run by ctest. M1: only that libtorrent and libmpv link, load and start.
// Later milestones add the cases from FreeHub-macOS LogicTests/main.swift here.
#include <cstdio>
#include <libtorrent/session.hpp>
#include <libtorrent/settings_pack.hpp>
#include <libtorrent/version.hpp>
#include <mpv/client.h>

static int failures = 0;

static void check(bool ok, const char *msg, int line)
{
    if (!ok) {
        ++failures;
        std::printf("FAIL line %d: %s\n", line, msg);
    }
}
#define CHECK(ok, msg) check((ok), (msg), __LINE__)

int main()
{
    {
        // Loopback only and no DHT: the check needs a working session, not the network.
        lt::settings_pack p;
        p.set_str(lt::settings_pack::listen_interfaces, "127.0.0.1:0");
        p.set_bool(lt::settings_pack::enable_dht, false);
        lt::session s(std::move(p));
        CHECK(!s.get_settings().get_bool(lt::settings_pack::enable_dht), "libtorrent session takes its settings");
        std::printf("libtorrent %s\n", lt::version());
    }
    {
        mpv_handle *mpv = mpv_create();
        CHECK(mpv != nullptr, "mpv_create");
        if (mpv) {
            mpv_set_option_string(mpv, "vo", "null");
            mpv_set_option_string(mpv, "ao", "null");
            CHECK(mpv_initialize(mpv) >= 0, "mpv_initialize");
            unsigned long api = mpv_client_api_version();
            std::printf("mpv client API %lu.%lu\n", api >> 16, api & 0xffff);
            mpv_terminate_destroy(mpv);
        }
    }
    std::printf(failures == 0 ? "All logic checks passed\n" : "%d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
