#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Some macOS apps, notably Photos, drag "file promises": the real file is only exported
// when the app receiving the drop asks for it. JUCE only reads plain file paths, which
// for Photos is a small preview. These functions let a drop target ask for the original.
//
// Usage from a FileDragAndDropTarget:
//   fileDragEnter: FilePromises::beginDrag (getPeer(), folder, callback)
//   fileDragExit:  FilePromises::endDrag()
//   filesDropped:  if FilePromises::takePendingImport(), skip the preview path; the
//                  callback will deliver the real file (or an error) shortly.
namespace FilePromises
{
    using Callback = std::function<void (const juce::File& file, const juce::String& error)>;

   #if JUCE_MAC
    void beginDrag (juce::ComponentPeer* peer, const juce::File& destinationFolder, Callback onReceived);
    void endDrag();
    bool takePendingImport();
   #else
    inline void beginDrag (juce::ComponentPeer*, const juce::File&, Callback) {}
    inline void endDrag() {}
    inline bool takePendingImport() { return false; }
   #endif
}
