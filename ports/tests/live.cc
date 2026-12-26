#include "wire.h"
#include <cassert>

using namespace evener;

int main() {
    Wire wire;
    assert(!wire.readOnly());
    Hub hub{"100.66.1.1",9180,"mac"};
    Hub site{"100.66.1.2",8080,"paper"};
    wire.liveHub=hub;
    wire.liveEdition=site;
    assert(wire.readOnly());
    assert(wire.accepts(hub));
    assert(!wire.accepts(site));
    assert(!wire.accepts({hub.host,hub.port,site.token}));
    for (auto method:{"evener/navigation/read","thread/read","thread/turns/list"})
        assert(wire.browse(method));
    for (auto method:{"thread/start","turn/start","evener/host/request","thread/markRead","other"})
        assert(!wire.browse(method));
    assert(wire.fetch(site,"/api/offline/paper",""));
    assert(wire.fetch(site,"/api/articles/42",""));
    assert(wire.fetch(site,"/api/feeds",""));
    assert(!wire.fetch(site,"/api/feeds","{}"));
    assert(!wire.fetch(site,"/api/sidebar",""));
    assert(wire.fetch(site,"/api/offline/topics","{}"));
    assert(wire.fetch(site,"/api/offline/revalidate","{}"));
    assert(!wire.fetch(hub,"/api/offline/paper",""));
    assert(!wire.fetch({site.host,site.port,hub.token},"/api/offline/paper",""));
    assert(!wire.fetch({hub.host,site.port,site.token},"/api/offline/paper",""));
    for (auto path:{"/api/offline/read","/api/articles/42/save","/api/articles/42/read",
                   "/api/auth/device/start","/api/other"})
        assert(!wire.fetch(site,path,"{}"));
}
