#pragma once

#include <map>
#include <set>
#include <string>

// Central variable store, shared by the console (assignments + auto vars),
// the graph (recompiles when values change) and the Variables window.
// Scalars only for now; vectors/matrices are on the roadmap.
class VarStore
{
public:
    // Set/get/remove. 'generated' marks auto-created vars (e.g. 'ans')
    // so the UI can tell them apart from user assignments.
    void set(const std::string &name, double value, bool generated)
    {
        values_[name] = value;
        if (generated)
            generated_.insert(name);
        else
            generated_.erase(name);
        ++version_;
    }

    bool get(const std::string &name, double &out) const
    {
        auto it = values_.find(name);
        if (it == values_.end())
            return false;
        out = it->second;
        return true;
    }

    bool erase(const std::string &name)
    {
        generated_.erase(name);
        return values_.erase(name) > 0;
    }

    void clear()
    {
        values_.clear();
        generated_.clear();
        ++version_;
    }

    bool contains(const std::string &name) const
    {
        return values_.count(name) != 0;
    }

    bool isGenerated(const std::string &name) const
    {
        return generated_.count(name) != 0;
    }

    const std::map<std::string, double> &values() const { return values_; }
    size_t size() const { return values_.size(); }

    // Bumped on every change; the Graph recompiles baked-in values
    // when it notices its stored version no longer matches.
    unsigned long long version() const { return version_; }

private:
    std::map<std::string, double> values_;
    std::set<std::string> generated_;
    unsigned long long version_ = 0;
};
