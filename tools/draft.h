#pragma once
#include "wire.h"
#include <map>

namespace evener {
enum class Delivery { Sent, Queued, Confirmed, Refused, Unknown, Storage };
struct Draft {
    std::string ref, instance, text, mutation, method;
    ProjectTarget target;
    std::string startedRef;
    size_t cursor = 0;
    static Draft load(std::string ref, std::string instance);
    bool save() const;
    bool insert(const std::string& value);
    bool appendTake(const std::string& value);
    bool replaceWord(size_t start, const std::string& value);
    void undoWord();
    void move(int direction);
    void erase();
    bool prepare(const Wire& wire, const Hub& hub);
    Delivery deliver(const Wire& wire, const Hub& hub);
private:
    std::string path() const;
    bool prepared = false;
};

// Keep unsent text and pending receipts in RAM, scoped to a single paired Hub.
class DraftShelf {
public:
    bool keep(Draft& draft);
    bool resume(Draft& draft, const std::string& ref, const std::string& instance);
    std::map<std::string, std::string> locations() const;
private:
    std::map<std::string, Draft> kept;
};
}
