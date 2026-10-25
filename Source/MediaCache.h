#pragma once

#include "MediaSource.h"

// Decoded images and 3D models, kept in memory so clips switch instantly.
//
// Items are keyed by file path and modification time (an edited file is decoded again),
// and the least recently used are dropped once the memory budget is reached. Videos aren't
// cached: they stream from disk and open quickly anyway.
class MediaCache
{
public:
    struct Item
    {
        std::shared_ptr<const MediaFrame> image;
        std::shared_ptr<const ModelMesh> model;
        size_t bytes = 0;
    };

    MediaCache() = default;
    ~MediaCache();

    static bool isCacheable (const juce::File&);   // images and models

    // Any thread
    std::optional<Item> find (const juce::File&);
    static std::optional<Item> decode (const juce::File&, juce::String& error);   // slow: off the message thread
    void insert (const juce::File&, Item);

    // Decode these in the background, in order, until the budget is full.
    void preload (const juce::Array<juce::File>&);

    static constexpr size_t budgetBytes = 768u * 1024u * 1024u;

private:
    struct Entry
    {
        juce::String key;
        Item item;
    };

    static juce::String keyFor (const juce::File&);

    juce::CriticalSection lock;
    std::list<Entry> entries;   // most recently used first
    size_t totalBytes = 0;
    juce::ThreadPool preloader { juce::ThreadPoolOptions{}.withThreadName ("Lumen Preload").withNumberOfThreads (1) };

    JUCE_DECLARE_NON_COPYABLE (MediaCache)
};
