#include "edition_sync.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#ifdef ESP_PLATFORM
#include "esp_log.h"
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
            if (phase == Topics && topicSources.size() < Archive::maxPosts) topicSources.insert(id);
            if (!cache.find(id) && seen.size() < Archive::maxPosts) include(id);
        }
#if !FREEINK_DEVICE_X4
        if (item.imageVersion.empty() || imageVersions.count(item.imageVersion)) continue;
        if (rank < count) selectImage(cache,item,rank++);
        else if (extraImages.size()<Archive::maxImages)
            extraImages.emplace_back(item.imageVersion,item.imageArticle);
#endif
    }
}

bool EditionSync::plan(Archive& cache, const std::string& held) {
    // Round-robin within each priority so a busy feed cannot fill the card.
    std::sort(candidates.begin(),candidates.end(),[](auto& a, auto& b) {
        return a.date > b.date;
    });
    std::map<std::string,size_t> ranks, counts;
    for (auto& p : candidates) {
        int priority = p.saved ? 0 : topicSources.count(p.id) ? 1 : !p.read ? 2 : 3;
        ranks[p.id] = priority*100000 + counts[std::to_string(priority)+"/"+p.feed]++;
    }
    std::stable_sort(candidates.begin(),candidates.end(),[&](auto& a, auto& b) {
        return ranks.at(a.id) < ranks.at(b.id);
    });
    std::set<std::string> keep;
    size_t left = cache.space(cache.limit);
    for (auto& [id,p] : cache.posts) if (id == held || cache.pending.count(id)) {
        keep.insert(id);
        left -= cache.cost(p.bytes);
    }
    size_t next = 0;
    for (auto& p : candidates) {
        if (keep.count(p.id) || keep.size() >= Archive::maxPosts ||
            p.bytes > Archive::maxText || cache.cost(p.bytes) > left) continue;
        left -= cache.cost(p.bytes);
        keep.insert(p.id);
        auto existing = cache.find(p.id);
        if (!existing || existing->version != p.version) {
            if (existing) changed |= cache.discard(p.id);
            if (next != size_t(&p-candidates.data())) candidates[next] = std::move(p);
            ++next;
        }
    }
    candidates.resize(next);
    for (auto it = cache.posts.begin(); it != cache.posts.end();) {
        auto id = (it++)->first;
        if (!keep.count(id)) {
            cache.discard(id);
            changed = true;
        }
    }
    return !changed || cache.commit();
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
    const bool firstPage = cache.posts.empty() && seen.empty() && cursor.empty();
    uint64_t topicID = 0;
    if (phase == Topics) {
        while (cache.paper && topicSlot<=Archive::topicSlots && topicSlot<cache.paper->sections.size()) {
            auto& brief = cache.paper->sections[topicSlot];
            if (brief.topicID && !brief.dimmed) {
                topicID = brief.topicID;
                break;
            }
            ++topicSlot;
        }
        if (!topicID) {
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
    }
    auto request = phase;
#if !FREEINK_DEVICE_X4
    // Give the paper and each ranked page one picture before text.
    // Alternate later rounds with text batches, keeping page order on ties.
    if (phase != Reads && phase != FirstSource && !images.empty() &&
        (images.begin()->first == 0 || (resume == Idle && (imageTurn || phase == Plan)))) {
        if (cache.imageRoom(images.begin()->second.first)) request = Images;
        else if (phase == Plan) {
            images.clear();
            reportImages();
        }
    }
#endif
    if (request == Plan) {
        if (!plan(cache,held)) return fail(cardError);
        request = phase = Bodies;
    }
    if (request == Topics) path = "/api/offline/topics/"+std::to_string(topicID);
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
            if (resume == Idle) cache.completed = std::time(nullptr);
            if (!cache.commit()) return fail(cardError);
            cache.report("updated");
#ifdef ESP_PLATFORM
            if (resume == Idle) {
                unsigned present = 0;
                for (const auto& id : topicSources) if (cache.find(id)) ++present;
                ESP_LOGI("Evener","topics=%u sources=%u present=%u",
                         unsigned(topics),unsigned(topicSources.size()),present);
            }
#endif
            phase = resume;
            resume = Idle;
            position = 0;
            candidates.clear();
            seen.clear();
            return;
        }
        auto& p = candidates[position];
        offset = cache.offset(p);
        path = "/api/offline/articles/"+p.id+"?version="+p.version+"&offset="+std::to_string(offset);
    }
    int status;
    auto reply = wire.edition(server,path,body,status,&stop);
    if (stop) return;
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
    if (status == 409 && phase != Bodies && phase != FirstSource) return fail(different);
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
        phase = Unread;
        return;
    }
    if (phase == Unread || phase == Stars || phase == Recent) {
        auto refs = get(root,"itemRefs");
        if (!cJSON_IsArray(refs) || cJSON_GetArraySize(refs) > 128) return fail(invalid);
        cJSON* row;
        for (row = refs->child; row && seen.size() < Archive::maxPosts; row = row->next) {
            auto id = field(row,"id");
            if (!decimal(id)) return fail(invalid);
            // On a warm card find missing text first. Keep the newest page
            // current and revisit the rest even if they leave the ID window.
            if (cache.find(id) && seen.size() >= 16) {
                if (seen.insert(id).second) cached.push_back(id);
            } else include(id);
        }
        auto next = field(root,"continuation");
        if (!next.empty() && (!decimal(next) || next == cursor || !refs->child)) return fail(invalid);
        if (!next.empty() && seen.size() < (phase == Unread ? 2048 : Archive::maxPosts)) {
            cursor = next;
            if (firstPage) resume = phase;
            else afterDetails = phase;
        } else {
            cursor.clear();
            if (phase == Unread) afterDetails = Stars;
            else if (phase == Stars) afterDetails = Recent;
            else {
                afterDetails = Idle;
                queue.insert(queue.end(),cached.begin(),cached.end());
                cached.clear();
                for (auto& [id,p] : cache.posts) include(id);
            }
        }
        if (!queue.empty()) phase = Details;
        else if (afterDetails != Idle) phase = afterDetails;
        else phase = Plan;
        return;
    }
    bool newLibrary = cache.library.empty();
    if (!cache.identify(field(root,"library_id"),field(root,"generation"))) return fail(different);
    if (phase == Topics) {
        auto encoded = cJSON_PrintUnformatted(root);
        auto page = encoded ? cache.topic(topicSlot,topicID,encoded) : nullptr;
        cJSON_free(encoded);
        if (!page) return fail(cardError);
        ++topics;
        includePage(cache,*page);
#ifdef ESP_PLATFORM
        ESP_LOGI("Evener","topic=cached rows=%u",unsigned(page->sections.size()));
#endif
        ++topicSlot;
        return;
    }
    if (phase == Identity) {
        auto encoded = cJSON_PrintUnformatted(root);
        bool saved = encoded && cache.updatePaper(encoded);
        cJSON_free(encoded);
        // A fresh card needs the library identity to reopen the paper
        // even if the connection drops before any text arrives.
        if (!saved || (newLibrary && !cache.commit())) return fail(cardError);
        includePage(cache,*cache.paper);
        phase = Topics;
        return;
    }
    if (phase == Reads || phase == Details) {
        auto results = get(root,"results");
        if (!cJSON_IsArray(results) || cJSON_GetArraySize(results) != int(batch.size())) return fail(invalid);
        const auto before = cache.posts.size();
        const auto batchStart = candidates.size();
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
            if (auto existing = cache.find(id)) {
                if (existing->version == p.version) {
                    p.digest = existing->digest;
                    if (*existing != p) {
                        cache.posts[id] = p;
                        changed = true;
                    }
                } else if (phase == Reads) {
                    cache.posts[id].read = p.read;
                    cache.posts[id].revision = p.revision;
                }
            }
            if (phase == Details && (p.saved || cJSON_IsTrue(get(info,"subscribed")))) {
                auto text = get(info,"text");
                if (text && (!cJSON_IsString(text) || field(info,"text").size() != p.bytes)) return fail(invalid);
                // Partial discovery may fill free space. Only the complete
                // ranked plan can evict posts to make room for other feeds.
                if (text && !cache.find(id) && cache.fits(p) && !cache.append(p,0,field(info,"text")))
                    return fail(cardError);
                candidates.push_back(std::move(p));
            }
        }
        if (phase == Reads) {
            if (!cache.commit() || !cache.acknowledge(batch)) return fail(cardError);
#ifdef ESP_PLATFORM
            ESP_LOGI("Evener","reads=%u applied=%u waiting=%u",unsigned(batch.size()),applied,unsigned(cache.pending.size()));
#endif
            if (cache.pending.empty()) phase = afterReads;
        } else {
            for (size_t i=0; i<batch.size(); ++i) queue.pop_front();
            if (cache.posts.size() > before) {
                if (!cache.commit()) return fail(cardError);
                cache.report("checkpoint");
            }
            // When no source fits inline, finish one readable article
            // without waiting for discovery or committing to the whole batch.
            if (afterDetails == Subscriptions && cache.posts.empty()) {
                auto first = std::find_if(candidates.begin()+batchStart,candidates.end(),
                    [&](const Post& p) { return cache.fits(p); });
                if (first != candidates.end()) {
                    position = first-candidates.begin();
                    phase = FirstSource;
                    return;
                }
            }
            if (queue.empty()) {
                if (afterDetails != Idle) phase = afterDetails;
                else phase = Plan;
            }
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
    if (!cache.append(p,offset,chunk)) return fail(cardError);
    if (next == int64_t(p.bytes)) {
        ++position;
        // Checkpoint the first article immediately, then amortize card writes.
        if (phase == FirstSource || position == 1 || position%16 == 0) {
            if (!cache.commit()) return fail(cardError);
            cache.report("checkpoint");
        }
        if (phase == FirstSource) {
            phase = queue.empty() ? Subscriptions : Details;
            position = 0;
        }
    }
}
}
