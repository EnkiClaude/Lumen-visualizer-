#include "MediaCache.h"

MediaCache::~MediaCache()
{
    preloader.removeAllJobs (true, 5000);
}

bool MediaCache::isCacheable (const juce::File& file)
{
    const auto extension = file.getFileExtension().trimCharactersAtStart (".").toLowerCase();
    return MediaSource::imageExtensions().contains (extension) || ModelLoader::isModelFile (file);
}

juce::String MediaCache::keyFor (const juce::File& file)
{
    return file.getFullPathName() + "|" + juce::String (file.getLastModificationTime().toMilliseconds());
}

std::optional<MediaCache::Item> MediaCache::find (const juce::File& file)
{
    const auto key = keyFor (file);
    const juce::ScopedLock sl (lock);

    for (auto it = entries.begin(); it != entries.end(); ++it)
    {
        if (it->key == key)
        {
            entries.splice (entries.begin(), entries, it);   // now the most recently used
            return entries.front().item;
        }
    }

    return std::nullopt;
}

std::optional<MediaCache::Item> MediaCache::decode (const juce::File& file, juce::String& error)
{
    Item item;

    if (ModelLoader::isModelFile (file))
    {
        item.model = ModelLoader::load (file, error);
        if (item.model == nullptr)
            return std::nullopt;

        item.bytes = item.model->vertices.size() * sizeof (float) + item.model->indices.size() * sizeof (juce::uint32);
        for (auto& texture : item.model->textures)
            item.bytes += texture.pixels.size();
    }
    else
    {
        item.image = MediaSource::decodeImage (file, error);
        if (item.image == nullptr)
            return std::nullopt;

        item.bytes = item.image->pixels.size();
    }

    return item;
}

void MediaCache::insert (const juce::File& file, Item item)
{
    const auto key = keyFor (file);
    const juce::ScopedLock sl (lock);

    for (auto it = entries.begin(); it != entries.end(); ++it)
    {
        if (it->key == key)
        {
            totalBytes -= it->item.bytes;
            entries.erase (it);
            break;
        }
    }

    totalBytes += item.bytes;
    entries.push_front ({ key, std::move (item) });

    while (totalBytes > budgetBytes && entries.size() > 1)
    {
        totalBytes -= entries.back().item.bytes;
        entries.pop_back();   // anything still on screen stays alive through its shared_ptr
    }
}

void MediaCache::preload (const juce::Array<juce::File>& files)
{
    preloader.removeAllJobs (true, 0);   // newer list replaces the old queue

    preloader.addJob ([this, files]
    {
        size_t queued = 0;

        for (auto& file : files)
        {
            if (preloader.getNumJobs() > 1)   // a newer preload request arrived
                return;

            if (! isCacheable (file) || ! file.existsAsFile())
                continue;

            if (auto existing = find (file))
            {
                queued += existing->bytes;
            }
            else
            {
                juce::String error;
                if (auto item = decode (file, error))
                {
                    queued += item->bytes;
                    insert (file, std::move (*item));
                }
            }

            if (queued > budgetBytes / 2)   // leave room for whatever plays next
                return;
        }
    });
}
