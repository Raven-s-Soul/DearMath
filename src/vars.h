#pragma once

#include "matrix.h"

#include <map>
#include <set>
#include <string>

// Central variable store, shared by the console (assignments + auto vars),
// the graph (recompiles when values change) and the Variables window.
// Holds scalars and matrices/vectors; the scalar engine only ever sees the
// scalar view, matrix names live in their own view.
class VarStore
{
public:
    enum class Kind { Scalar, Matrix };

    struct Entry
    {
        Kind kind = Kind::Scalar;
        double value = 0.0;
        math::Matrix matrix;
    };

    // Set/get/remove. 'generated' marks auto-created vars (e.g. 'ans')
    // so the UI can tell them apart from user assignments.
    void set(const std::string &name, double value, bool generated)
    {
        Entry e;
        e.kind = Kind::Scalar;
        e.value = value;
        entries_[name] = e;
        trackGenerated(name, generated);
        rebuildViews();
    }

    void set(const std::string &name, const math::Matrix &matrix, bool generated)
    {
        Entry e;
        e.kind = Kind::Matrix;
        e.matrix = matrix;
        entries_[name] = e;
        trackGenerated(name, generated);
        rebuildViews();
    }

    bool get(const std::string &name, double &out) const
    {
        auto it = entries_.find(name);
        if (it == entries_.end() || it->second.kind != Kind::Scalar)
            return false;
        out = it->second.value;
        return true;
    }

    bool get(const std::string &name, math::Matrix &out) const
    {
        auto it = entries_.find(name);
        if (it == entries_.end() || it->second.kind != Kind::Matrix)
            return false;
        out = it->second.matrix;
        return true;
    }

    Kind kindOf(const std::string &name) const
    {
        auto it = entries_.find(name);
        return it == entries_.end() ? Kind::Scalar : it->second.kind;
    }

    bool isMatrix(const std::string &name) const
    {
        auto it = entries_.find(name);
        return it != entries_.end() && it->second.kind == Kind::Matrix;
    }

    bool erase(const std::string &name)
    {
        generated_.erase(name);
        bool removed = entries_.erase(name) > 0;
        if (removed)
            rebuildViews();
        return removed;
    }

    void clear()
    {
        entries_.clear();
        generated_.clear();
        rebuildViews();
    }

    bool contains(const std::string &name) const
    {
        return entries_.count(name) != 0;
    }

    bool isGenerated(const std::string &name) const
    {
        return generated_.count(name) != 0;
    }

    // Scalar view fed to the compile-time engine (matrix names excluded).
    const std::map<std::string, double> &values() const { return scalarView_; }
    const std::map<std::string, math::Matrix> &matrices() const { return matrixView_; }

    // Full listing for the Variables window and :vars.
    const std::map<std::string, Entry> &all() const { return entries_; }

    size_t size() const { return entries_.size(); }

    // Bumped on every change; the Graph recompiles baked-in values
    // when it notices its stored version no longer matches.
    unsigned long long version() const { return version_; }

private:
    void trackGenerated(const std::string &name, bool generated)
    {
        if (generated)
            generated_.insert(name);
        else
            generated_.erase(name);
        ++version_;
    }

    void rebuildViews()
    {
        scalarView_.clear();
        matrixView_.clear();
        for (const auto &kv : entries_)
        {
            if (kv.second.kind == Kind::Scalar)
                scalarView_[kv.first] = kv.second.value;
            else
                matrixView_[kv.first] = kv.second.matrix;
        }
    }

    std::map<std::string, Entry> entries_;
    std::map<std::string, double> scalarView_;
    std::map<std::string, math::Matrix> matrixView_;
    std::set<std::string> generated_;
    unsigned long long version_ = 0;
};
