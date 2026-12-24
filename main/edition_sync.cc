#include "edition_sync.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "esp_timer.h"
#endif

namespace evener {
namespace {
const std::string reader = "/api/greader.php/reader/api/0/";
const char* cardError = "Check the card and free space.";
const char* invalid = "Incomplete sync reply.";
const char* different = "Library changed. Reads held.";

bool decimal(const std::string& id) {
    return !id.empty() && id.size() <= 16 && id[0] != '0' && id.find_first_not_of("0123456789") == id.npos;
}

int64_t integer(const cJSON* row, const char* name) {
    auto n = cJSON_GetNumberValue(get(row,name));
    return n >= 0 && n <= 9007199254740991. && std::trunc(n) == n ? int64_t(n) : -1;
}

bool metadata(const cJSON* info, Post& p) {
    auto feed = integer(info,"feed_id"), bytes = integer(info,"body_bytes");
    p.revision = integer(info,"read_revision");
    p.version = field(info,"content_version");
    auto read = get(info,"is_read"), saved = get(info,"is_saved");
    if (feed <= 0 || bytes < 0 || bytes > UINT32_MAX || p.revision < 0 ||
        !cJSON_IsBool(read) || !cJSON_IsBool(saved) || !cJSON_IsBool(get(info,"subscribed")) ||
        p.version.empty() || p.version.size() > 160 ||
        p.version.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_") != p.version.npos)
        return false;
    p.feed = std::to_string(feed);
    p.title = field(info,"title");
    if (p.title.empty()) p.title = "Untitled article";
    p.date = field(info,"published_at");
    p.read = cJSON_IsTrue(read);
    p.saved = cJSON_IsTrue(saved);
    p.bytes = bytes;
    auto cluster = integer(info,"cluster_id");
    if (cluster > 0) {
        p.cluster = std::to_string(cluster);
        p.headline = field(info,"headline");
    }
    return true;
}
}

void EditionSync::start() {
    *this = {};
    phase = Identity;
}

void EditionSync::fail(const char* message) {
    *this = {};
    error = message;
}

void EditionSync::include(const std::string& id) {
    if (seen.insert(id).second) queue.push_back(id);
}

#if !FREEINK_DEVICE_X4
void EditionSync::selectImage(const Archive& cache, const Section& item, size_t rank) {
    imageVersions.insert(item.imageVersion);
    if (cache.image(item)) ++hits;
    else images.emplace(rank,ImageRef{item.imageVersion,item.imageArticle});
}

void EditionSync::reportImages() const {
#ifdef ESP_PLATFORM
    unsigned tried = imageVersions.size()-images.size();
    ESP_LOGI("Evener","images=%u downloaded=%u hits=%u skipped=%u",tried,downloaded,hits,tried-downloaded-hits);
#endif
}
#endif

void EditionSync::includePage(const Archive& cache, const Paper& page) {
#if !FREEINK_DEVICE_X4
    size_t rank = 0;
    const auto count = phase == Identity ? Archive::paperImages : Archive::topicImages;
#endif
    for (const auto& item : page.sections) {
        for (const auto& id : item.sources) {
            topicSources.insert(id);
            if (!cache.contains(id)) include(id);
        }
#if !FREEINK_DEVICE_X4
        if (item.imageVersion.empty() || imageVersions.count(item.imageVersion)) continue;
        if (rank < count) selectImage(cache,item,rank++);
        else if (extraImages.size()<Archive::maxImages)
            extraImages.emplace_back(item.imageVersion,item.imageArticle);
#endif
    }
}

bool EditionSync::makeRoom(Archive& cache, const Post& post, const std::string& held) {
    if (post.bytes>Archive::maxText || post.id==held || cache.pending.count(post.id)) return false;
    if (cache.select(post,held,topicSources,victims)) return true;
    full = true;
    return false;
}

void EditionSync::finishBatch() {
    if (!candidates.empty()) {
        resume = queue.empty() ? afterDetails : Details;
        phase = Bodies;
    } else phase = queue.empty() ? afterDetails : Details;
    position = 0;
}

void EditionSync::step(Archive& cache, const Wire& wire, const Hub& server,
                       const std::atomic<bool>& stop, const std::string& held) {
    if (phase == Idle || stop) return;
    // Once the library is verified, service new read marks between batches
    // without restarting a long discovery pass or losing a partial body.
    if (phase != Identity && phase != Reads && !cache.pending.empty()) {
        afterReads = phase;
        phase = Reads;
    }
    std::string path, body;
    std::vector<std::string> batch;
    size_t offset = 0;
    // Both inline text and later body chunks can exhaust the card.
    // Finish the page before deciding whether to request another one.
    if (phase == EndPage) {
        if (cursor.empty() || full) {
            cursor.clear();
            phase = stream == Unread ? Stars : stream == Stars ? Recent : Review;
        } else phase = stream;
    }
    if (phase == Review) {
        // Check cached articles missed by current feed pages, including
        // server-side deletions, without making a second list of the card.
        for (auto it=cache.posts.upper_bound(reviewed); it!=cache.posts.end() && queue.size()<16; ++it) {
            reviewed = it->first;
            if (!it->second.checked) queue.push_back(std::to_string(reviewed));
        }
        afterDetails = Review;
        phase = queue.empty() ? Plan : Details;
    }
    const bool firstPage = cache.posts.empty() && cursor.empty();
    if (phase == Topics && topics==sections.size()) {
#if !FREEINK_DEVICE_X4
        // Give every section its share before a busy section uses the
        // remaining slots. Keep just the references, never a full page.
        for (auto& [version,id] : extraImages) {
            if (imageVersions.size()==Archive::maxImages) break;
            if (imageVersions.count(version)) continue;
            Section item;
            item.imageVersion = version;
            item.imageArticle = id;
            selectImage(cache,item,Archive::paperImages);
        }
        extraImages.clear();
        // Only a complete set of pages can retire the previous selection.
        cache.keepImages(imageVersions);
        if (images.empty()) reportImages();
#endif
        // Revalidate missing newspaper sources before scanning feeds.
        phase = Subscriptions;
        if (!queue.empty()) {
            phase = Details;
            afterDetails = Subscriptions;
        }
    }
    auto request = phase;
#if !FREEINK_DEVICE_X4
    // Give the paper and each ranked page one picture before text.
    // Alternate later rounds with text batches, keeping page order on ties.
    if (phase != Reads && !images.empty() &&
        (images.begin()->first == 0 || (resume == Idle && (imageTurn || phase == Plan)))) {
        // A warm card can still hold the previous issue's pictures.
        // Keep blocked leads queued until keepImages releases stale slots.
        if (cache.imageRoom(images.begin()->second.first)) request = Images;
        else if (phase == Plan) {
            images.clear();
            reportImages();
        }
    }
#endif

#ifdef ESP_PLATFORM
    auto preparing = esp_timer_get_time();
#endif
    size_t requested = 0;
    if (request == Topics) {
        path = "/api/offline/topics";
        body = "{\"library_id\":"+quote(cache.library)+",\"generation\":"+quote(cache.generation)+",\"topic_ids\":[";
        std::string versions;
        std::set<uint64_t> ids;
        for (size_t i=topics; i<sections.size(); ++i) {
            auto& item = sections[i];
            if (stop) return;
            if (!ids.insert(item.id).second) break;
            if (!item.checked) {
                auto page = cache.topic(item.slot,item.id);
                if (page) item.version = page->version;
                item.checked = true;
            }
            if (requested) {
                body += ',';
                versions += ',';
            }
            body += std::to_string(item.id);
            versions += quote(item.version);
            ++requested;
#if FREEINK_DEVICE_X4
            // Keep single responses small on boards without external RAM.
            break;
#endif
        }
        body += "],\"known_versions\":["+versions+"],\"max_bytes\":"+std::to_string(sectionBytes)+"}";
    }
#if !FREEINK_DEVICE_X4
    else if (request == Images) {
        auto& [version,id] = images.begin()->second;
        path = "/api/offline/images/"+std::to_string(id)+"?version="+version;
    }
#endif
    else if (request == Identity) path = "/api/offline/paper";
    else if (request == Subscriptions) path = reader+"subscription/list?output=json";
    else if (request == Unread || request == Stars || request == Recent) {
        auto count = firstPage ? Issue::pageSize : 128;
        path = reader+"stream/items/ids?output=json&n="+std::to_string(count)+"&s=user/-/state/com.google/";
        path += phase == Stars ? "starred" : "reading-list";
        if (phase == Unread) path += "&xt=user/-/state/com.google/read";
        if (!cursor.empty()) path += "&c="+cursor;
    } else if (request == Reads || request == Details) {
        const bool writing = phase == Reads;
        path = writing ? "/api/offline/read" : "/api/offline/revalidate";
        body = "{\"library_id\":"+quote(cache.library)+",\"generation\":"+quote(cache.generation)+",";
        if (writing) {
            body += "\"reads\":[";
            for (auto& [id,revision] : cache.pending) {
                if (!batch.empty()) body += ',';
                body += "{\"article_id\":"+id+",\"read_revision\":"+std::to_string(revision)+"}";
                batch.push_back(id);
                if (batch.size() == 16) break;
            }
        } else {
            body += "\"known_versions\":[";
            for (auto& id : queue) {
                if (!batch.empty()) body += ',';
                auto local = cache.find(id);
                body += local ? quote(local->version) : "\"\"";
                batch.push_back(id);
                if (batch.size() == 16) break;
            }
            body += "],\"article_ids\":[";
            for (size_t i = 0; i < batch.size(); ++i) {
                if (i) body += ',';
                body += batch[i];
            }
        }
        body += "]}";
    } else {
        if (position == candidates.size()) {
            if (phase == Plan) cache.completed = std::time(nullptr);
            if ((changed || phase==Plan) && !cache.commit()) return fail(cardError);
            changed = false;
            if (phase==Plan) cache.report("updated");
#ifdef ESP_PLATFORM
            if (phase==Plan) {
                unsigned present = 0;
                for (const auto& id : topicSources) if (cache.contains(id)) ++present;
                ESP_LOGI("Evener","topics=%u sources=%u present=%u",
                         unsigned(topics),unsigned(topicSources.size()),present);
            }
#endif
            phase = resume;
            resume = Idle;
            position = 0;
            candidates.clear();
            return;
        }
        auto& p = candidates[position];
        if (p.id==held || cache.pending.count(p.id) || !makeRoom(cache,p,held)) {
            ++position;
            return;
        }
        offset = cache.offset(p);
        path = "/api/offline/articles/"+p.id+"?version="+p.version+"&offset="+std::to_string(offset);
    }
    int status;
#ifdef ESP_PLATFORM
    auto sent = esp_timer_get_time();
#endif
    auto started = std::chrono::steady_clock::now();
    auto reply = wire.edition(server,path,body,status,&stop);
#ifdef ESP_PLATFORM
    auto received = esp_timer_get_time();
#endif
    if (stop) return;
    // The paper and each ranked page share a 64 KiB limit. If the paper
    // consumed a quarter of the request time, leave room for link variation.
    auto elapsed = std::chrono::steady_clock::now()-started;
    if (request == Identity && elapsed >= std::chrono::seconds(Wire::editionSeconds/4))
        sectionBytes = std::min<size_t>(sectionBytes,128*1024);
    // A short HTTP 200 has not committed any section. Request fewer bytes
    // from the same position, down to one page, without restarting sync.
    if (request == Topics && status == 200 && !reply && sectionBytes > 64*1024) {
        sectionBytes /= 2;
        return;
    }
    if (status == 401 || status == 403) {
        fail("Sign in to Edition again.");
        revoked = true;
        return;
    }
#if !FREEINK_DEVICE_X4
    if (request == Images) {
        auto encoded = status==200 && reply ? cJSON_PrintUnformatted(reply.get()) : nullptr;
        if (encoded && cache.saveImage(images.begin()->second.first,encoded)) ++downloaded;
        cJSON_free(encoded);
        images.erase(images.begin());
        imageTurn = false;
        reportImages();
        return;
    }
    imageTurn = phase == Details;
#endif
    if (status == 409 && phase != Bodies) return fail(different);
    if (status == 404 || status == 409) return fail("Sync unavailable. Try again.");
    if (status != 200 || !reply) return fail("Sync paused. Will retry.");
    auto root = reply.get();
    if (phase == Subscriptions) {
        auto list = get(root,"subscriptions");
        if (!cJSON_IsArray(list) || cJSON_GetArraySize(list) > 2048) return fail(invalid);
        std::vector<Feed> feeds;
        cJSON* f;
        cJSON_ArrayForEach(f,list) {
            auto id = field(f,"id");
            if (!id.starts_with("feed/") || !decimal(id.substr(5))) return fail(invalid);
            auto category = cJSON_GetArrayItem(get(f,"categories"),0);
            feeds.push_back({id.substr(5),field(f,"title"),field(category,"label"),0});
        }
        cache.feeds = std::move(feeds);
        if (resume == Subscriptions) {
            resume = queue.empty() ? Unread : Details;
            afterDetails = Unread;
            phase = Bodies;
        } else phase = Unread;
        return;
    }
    if (phase == Unread || phase == Stars || phase == Recent) {
        auto refs = get(root,"itemRefs");
        if (!cJSON_IsArray(refs) || cJSON_GetArraySize(refs) > 128) return fail(invalid);
        seen.clear();
        cJSON* row;
        cJSON_ArrayForEach(row,refs) {
            auto id = field(row,"id");
            if (!decimal(id)) return fail(invalid);
            auto current = cache.posts.find(Archive::keyOf(id));
            if (current==cache.posts.end() || (cursor.empty() && queue.size()<16 && !current->second.checked))
                include(id);
        }
        auto next = field(root,"continuation");
        if (!next.empty() && (!decimal(next) || next == cursor || !refs->child)) return fail(invalid);
        // Saved articles can displace unread ones even when the last
        // unread page was full. Only refusals on this page count.
        stream = phase;
        cursor = next;
        full = false;
        afterDetails = EndPage;
        phase = queue.empty() ? EndPage : Details;
        return;
    }
    bool newLibrary = cache.library.empty();
    if (!cache.identify(field(root,"library_id"),field(root,"generation"))) return fail(different);
    if (phase == Topics) {
        auto results = get(root,"results");
        if (!cJSON_IsArray(results) || !results->child || size_t(cJSON_GetArraySize(results))>requested)
            return fail(invalid);
        [[maybe_unused]] unsigned downloaded = 0, reused = 0, rows = 0;
        cJSON* result;
        cJSON_ArrayForEach(result,results) {
            if (stop) return;
            auto& item = sections[topics];
            auto version = field(result,"version");
            if (integer(result,"topic_id")!=int64_t(item.id) || version.empty() || version.size()>128)
                return fail(invalid);
            std::shared_ptr<Paper> page;
            if (auto content = get(result,"page")) {
                if (!cJSON_IsObject(content) || get(content,"sync_version") ||
                    !cJSON_AddStringToObject(content,"sync_version",version.c_str())) return fail(invalid);
                auto encoded = cJSON_PrintUnformatted(content);
                if (encoded) page = cache.topic(item.slot,item.id,encoded);
                cJSON_free(encoded);
                ++downloaded;
            } else {
                if (version!=item.version) return fail(invalid);
                page = cache.topic(item.slot,item.id);
                ++reused;
            }
            if (!page || page->version!=version) return fail(cardError);
            // A matching page still supplies sources and pictures to the
            // new issue, including any downloads interrupted last time.
            includePage(cache,*page);
            rows += page->sections.size();
            ++topics;
        }
#ifdef ESP_PLATFORM
        ESP_LOGI("Evener","topic_batch=%u changed=%u reused=%u rows=%u prepare_ms=%u request_ms=%u apply_ms=%u",
                 downloaded+reused,downloaded,reused,rows,unsigned((sent-preparing)/1000),
                 unsigned((received-sent)/1000),unsigned((esp_timer_get_time()-received)/1000));
#endif
        return;
    }
    if (phase == Identity) {
        auto encoded = cJSON_PrintUnformatted(root);
        bool saved = encoded && cache.updatePaper(encoded);
        cJSON_free(encoded);
        // A fresh card needs the library identity to reopen the paper
        // even if the connection drops before any text arrives.
        if (!saved || (newLibrary && !cache.commit())) return fail(cardError);
        for (auto& row : cache.posts) row.second.checked = false;
        includePage(cache,*cache.paper);
        for (size_t slot=1; slot<=Archive::topicSlots && slot<cache.paper->sections.size(); ++slot) {
            const auto& brief = cache.paper->sections[slot];
            if (brief.topicID && !brief.dimmed) sections.push_back({slot,brief.topicID,{}});
        }
        phase = Topics;
        return;
    }
    if (phase == Reads || phase == Details) {
        auto results = get(root,"results");
        if (!cJSON_IsArray(results) || cJSON_GetArraySize(results) != int(batch.size())) return fail(invalid);
        const auto before = cache.posts.size();
        [[maybe_unused]] unsigned applied = 0;
        for (size_t i=0; i<batch.size(); ++i) {
            // Leave the unprocessed IDs queued if a tap arrives during SD writes.
            if (phase == Details && stop) {
                batch.resize(i);
                break;
            }
            auto row = cJSON_GetArrayItem(results,i);
            auto state = field(row,"status");
            auto id = batch[i];
            if (field(row,"kind") != "article" || std::to_string(integer(row,"id")) != id)
                return fail(invalid);
            if (state == "missing") {
                changed |= cache.discard(id);
                continue;
            }
            if (phase == Reads ? state != "applied" && state != "already_read" && state != "conflict"
                               : state != "present") return fail(invalid);
            Post p;
            p.id = id;
            auto info = get(row,"article");
            if (!metadata(info,p)) return fail(invalid);
            if (phase == Reads) {
                if (p.read == (state == "conflict")) return fail(invalid);
                conflict |= state == "conflict";
                if (state == "applied") ++applied;
            }
            auto existing = cache.find(id);
            if (existing && existing->version == p.version) {
                p.digest = existing->digest;
                p.rootBody = existing->rootBody;
                if (*existing != p) {
                    if (!cache.update(p)) return fail(cardError);
                    changed = true;
                }
            } else if (existing && phase == Reads) {
                existing->read = p.read;
                existing->revision = p.revision;
                if (!cache.update(*existing)) return fail(cardError);
            }
            if (phase==Reads) continue;
            if (!p.saved && !cJSON_IsTrue(get(info,"subscribed"))) {
                if (id!=held && !cache.pending.count(id)) changed |= cache.discard(id);
                continue;
            }
            auto text = get(info,"text");
            if (text && (!cJSON_IsString(text) || field(info,"text").size() != p.bytes)) return fail(invalid);
            if ((!existing || existing->version!=p.version) && id!=held && !cache.pending.count(id)) {
                if (!text) candidates.push_back(std::move(p));
                else if (makeRoom(cache,p,held)) {
                    if (!cache.append(p,0,field(info,"text"),victims)) return fail(cardError);
                    changed = true;
                }
            }
            auto current = cache.posts.find(Archive::keyOf(id));
            if (current!=cache.posts.end()) current->second.checked = true;
        }
        if (phase == Reads) {
            if (!cache.commit() || !cache.acknowledge(batch)) return fail(cardError);
#ifdef ESP_PLATFORM
            ESP_LOGI("Evener","reads=%u applied=%u waiting=%u",unsigned(batch.size()),applied,unsigned(cache.pending.size()));
#endif
            if (cache.pending.empty()) phase = afterReads;
        } else {
            for (size_t i=0; i<batch.size(); ++i) queue.pop_front();
            if (changed) {
                if (!cache.commit()) return fail(cardError);
                changed = false;
                if (cache.posts.size() > before) cache.report("checkpoint");
            }
            // Let short inline articles reach the card together. Keep at
            // most two batches of larger bodies and yield after the first
            // long source if the library has no other readable article.
            if (afterDetails==Subscriptions && cache.posts.empty() && !candidates.empty()) {
                resume = Subscriptions;
                phase = Bodies;
            } else if (queue.empty() || candidates.size()>=16) finishBatch();
        }
        return;
    }
    auto& p = candidates[position];
    auto chunk = field(root,"text");
    auto next = integer(root,"next_offset");
    auto more = get(root,"has_more");
    if (std::to_string(integer(root,"article_id")) != p.id || field(root,"content_version") != p.version ||
        !cJSON_IsString(get(root,"text")) || !cJSON_IsBool(more) || chunk.size() > 10240 ||
        next != int64_t(offset+chunk.size()) || next > int64_t(p.bytes) ||
        (next < int64_t(p.bytes)) != bool(cJSON_IsTrue(more)) || (chunk.empty() && offset < p.bytes))
        return fail(invalid);
    if (!cache.append(p,offset,chunk,victims)) return fail(cardError);
    if (next == int64_t(p.bytes)) {
        cache.posts.at(Archive::keyOf(p.id)).checked = true;
        ++position;
        if (resume==Subscriptions && position==1) phase = Subscriptions;
        changed = true;
        if (position == 1 || position%16 == 0) {
            if (!cache.commit()) return fail(cardError);
            changed = false;
            cache.report("checkpoint");
        }
    }
}
}
