// Single-writer benchmark on new files, separate from the paired archive.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "sqlite3.h"
#ifdef ESP_PLATFORM
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#define REPORT(...) ESP_LOGI("Evener", __VA_ARGS__)
static int64_t now() { return esp_timer_get_time(); }
#else
#include <chrono>
#define REPORT(...) do { printf(__VA_ARGS__); puts(""); } while (0)
static int64_t now() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
#endif

namespace {
constexpr unsigned rows = 8192, perPage = 16;
struct Row {
    uint64_t id;
    unsigned char data[240];
    bool operator==(const Row&) const = default;
};
using Page = std::array<Row,perPage>;

Row article(unsigned i) {
    Row r{};
    r.id = 100000+3*i;
    for (unsigned j=0; j<sizeof(r.data); ++j) r.data[j] = (13*i+j)%251;
    return r;
}

struct Paged {
    FILE* file = nullptr;
    unsigned char padding[4096-sizeof(Page)]{};
    std::array<uint64_t,rows/perPage> keys{};
    Page page{};
    unsigned loaded = rows;

    bool open(const std::string& name, bool create) {
        file = fopen(name.c_str(), create ? "w+b" : "rb");
        return file && (create || fread(keys.data(),1,sizeof(keys),file)==sizeof(keys));
    }

    bool append(unsigned first, unsigned count) {
        for (unsigned i=first; i<first+count; i+=perPage) {
            for (unsigned j=0; j<perPage; ++j) page[j]=article(i+j);
            auto n=i/perPage;
            keys[n]=page.front().id;
            if (fseek(file, sizeof(keys)+4096*n, SEEK_SET) ||
                fwrite(page.data(),1,sizeof(page),file)!=sizeof(page) ||
                fwrite(padding,1,sizeof(padding),file)!=sizeof(padding)) return false;
        }
        return !fseek(file,0,SEEK_SET) && fwrite(keys.data(),1,sizeof(keys),file)==sizeof(keys) &&
               !fflush(file) && !fsync(fileno(file));
    }

    bool get(const Row& want) {
        auto it=std::upper_bound(keys.begin(),keys.end(),want.id);
        if (it==keys.begin()) return false;
        unsigned n=it-keys.begin()-1;
        if (loaded!=n) {
            if (fseek(file,sizeof(keys)+4096*n,SEEK_SET) ||
                fread(page.data(),1,sizeof(page),file)!=sizeof(page)) return false;
            loaded=n;
        }
        for (auto& r:page) if (r.id==want.id) return r==want;
        return false;
    }

    bool scan() {
        for (unsigned i=0; i<rows; ++i) if (!get(article(i))) return false;
        return true;
    }

    bool close() {
        auto f=file;
        file=nullptr;
        return !fclose(f);
    }
    ~Paged() { if (file) close(); }
};

struct Sql {
    sqlite3* db = nullptr;
    sqlite3_stmt* stmt = nullptr;
    bool exec(const char* sql) { return sqlite3_exec(db,sql,nullptr,nullptr,nullptr)==SQLITE_OK; }

    bool open(const std::string& name, bool create) {
        int flags=create ? SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY;
        if (sqlite3_open_v2(name.c_str(),&db,flags,nullptr)) return false;
        if (!exec("PRAGMA page_size=4096; PRAGMA cache_size=8; PRAGMA temp_store=MEMORY; PRAGMA synchronous=FULL;")) return false;
        if (create && !exec("PRAGMA journal_mode=DELETE; CREATE TABLE post(id INTEGER PRIMARY KEY, metadata BLOB NOT NULL);")) return false;
        auto sql = create ? "INSERT INTO post VALUES(?,?)" : "SELECT metadata FROM post WHERE id=?";
        return !sqlite3_prepare_v2(db,sql,-1,&stmt,nullptr);
    }

    bool append(unsigned first, unsigned count) {
        if (!exec("BEGIN IMMEDIATE")) return false;
        for (unsigned i=first; i<first+count; ++i) {
            Row r=article(i);
            if (sqlite3_bind_int64(stmt,1,r.id) ||
                sqlite3_bind_blob(stmt,2,r.data,sizeof(r.data),SQLITE_TRANSIENT) ||
                sqlite3_step(stmt)!=SQLITE_DONE || sqlite3_reset(stmt)) return false;
        }
        return exec("COMMIT");
    }

    bool get(const Row& want) {
        return !sqlite3_bind_int64(stmt,1,want.id) && sqlite3_step(stmt)==SQLITE_ROW &&
               sqlite3_column_bytes(stmt,0)==sizeof(want.data) &&
               !memcmp(sqlite3_column_blob(stmt,0),want.data,sizeof(want.data)) && !sqlite3_reset(stmt);
    }

    bool scan() {
        sqlite3_finalize(stmt);
        stmt=nullptr;
        if (sqlite3_prepare_v2(db,"SELECT id,metadata FROM post ORDER BY id",-1,&stmt,nullptr)) return false;
        for (unsigned i=0;i<rows;++i) {
            Row want=article(i);
            if (sqlite3_step(stmt)!=SQLITE_ROW || uint64_t(sqlite3_column_int64(stmt,0))!=want.id ||
                sqlite3_column_bytes(stmt,1)!=sizeof(want.data) ||
                memcmp(sqlite3_column_blob(stmt,1),want.data,sizeof(want.data))) return false;
        }
        return sqlite3_step(stmt)==SQLITE_DONE;
    }

    bool close() {
        int result=sqlite3_finalize(stmt);
        stmt=nullptr;
        if (sqlite3_close(db)) return false;
        db=nullptr;
        return !result;
    }
    ~Sql() {
        if (db) {
            REPORT("cardbench sql_error=%d",sqlite3_extended_errcode(db));
            close();
        }
    }
};

template<class Store>
bool measure(const std::string& name, const char* backend) {
    auto begin=now();
    auto store=std::make_unique<Store>();
    if (!store->open(name,true)) return false;
    for (unsigned i=0; i<rows; i+=128) {
        if (!store->append(i,128)) return false;
        if (i%2048==0) REPORT("cardbench %s durable=%u",backend,i+128);
    }
    if (!store->close()) return false;
    auto written=now();
    struct stat info{};
    if (stat(name.c_str(),&info)) return false;
    store.reset();
    auto start=now();
    store=std::make_unique<Store>();
    if (!store->open(name,false) || !store->get(article(rows-1))) return false;
    auto ready=now();
    for (unsigned i=0; i<256; ++i)
        if (!store->get(article((i*3313+37)%rows))) return false;
    auto random=now();
    if (!store->scan()) return false;
    auto scanned=now();
    if (!store->close()) return false;
    REPORT("cardbench %s bytes=%u write_us=%u open_us=%u random_us=%u scan_us=%u",backend,
           unsigned(info.st_size),unsigned(written-begin),unsigned(ready-start),unsigned(random-ready),unsigned(scanned-random));
    return !unlink(name.c_str());
}

bool benchmark(const std::string& dir) {
    if (mkdir(dir.c_str(),0700)) return false;
    for (int round=0;round<2;++round) {
        if (round==0 && !measure<Paged>(dir+"/pages","paged")) return false;
        if (!measure<Sql>(dir+"/catalog","sqlite")) return false;
        if (round==1 && !measure<Paged>(dir+"/pages","paged")) return false;
    }
    return !rmdir(dir.c_str());
}
}

#ifdef ESP_PLATFORM
extern "C" void edition_card_benchmark() {
    auto run=[](void*) {
        REPORT("cardbench start rows=%u",rows);
        bool ok=benchmark("/sdcard/.edition-test-"+std::to_string(esp_timer_get_time()));
        REPORT("cardbench complete=%u stack=%u",unsigned(ok),unsigned(uxTaskGetStackHighWaterMark(nullptr)));
        vTaskDelete(nullptr);
    };
    if (xTaskCreate(run,"card_bench",32768,nullptr,4,nullptr)!=pdPASS)
        REPORT("cardbench task_failed");
}
#else
int main(int argc,char** argv) {
    return argc==2 && benchmark(argv[1]) ? 0 : 1;
}
#endif
