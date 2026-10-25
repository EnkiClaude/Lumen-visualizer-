// Receives file promises (e.g. originals dragged from Photos). See FilePromises.h.
// Compiled with ARC (see CMakeLists.txt).
//
// File promises must be requested while the drop is being performed, but JUCE hands drops
// to components asynchronously, after that moment has passed. So while a Lumen view is
// the drop target, we wrap the window view's performDragOperation: to request the promised
// file first and then carry on with JUCE's normal handling.

#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>

#include "FilePromises.h"
#include "MediaSource.h"

#if ! __has_feature (objc_arc)
 #error "FilePromises_mac.mm must be compiled with -fobjc-arc"
#endif

namespace
{
    struct DragState
    {
        bool active = false;
        bool pendingImport = false;
        juce::File folder;
        FilePromises::Callback onReceived;
    };

    DragState& dragState()
    {
        static DragState state;
        return state;
    }

    // The original performDragOperation: of each view class we've wrapped.
    std::map<Class, IMP>& originalImplementations()
    {
        static std::map<Class, IMP> implementations;
        return implementations;
    }

    NSOperationQueue* promiseQueue()
    {
        static NSOperationQueue* queue = [[NSOperationQueue alloc] init];
        return queue;
    }

    void deliver (FilePromises::Callback callback, juce::File file, juce::String error)
    {
        juce::MessageManager::callAsync ([callback = std::move (callback), file, error] { callback (file, error); });
    }

    void requestPromisedFiles (NSPasteboard* pasteboard)
    {
        auto& state = dragState();

        if (! state.active || state.onReceived == nullptr)
            return;

        NSArray<NSFilePromiseReceiver*>* receivers = [pasteboard readObjectsForClasses: @[ [NSFilePromiseReceiver class] ]
                                                                               options: nil];
        if (receivers.count == 0)
            return;   // an ordinary file drag: JUCE's path is the real file

        state.folder.createDirectory();
        NSURL* destination = [NSURL fileURLWithPath: [NSString stringWithUTF8String: state.folder.getFullPathName().toRawUTF8()]
                                        isDirectory: YES];

        // A Live Photo can deliver more than one file; use the first one Lumen can open.
        auto callback = state.onReceived;
        auto delivered = std::make_shared<std::atomic<bool>> (false);
        auto remaining = std::make_shared<std::atomic<int>> ((int) receivers.firstObject.fileTypes.count);
        state.pendingImport = true;

        [receivers.firstObject receivePromisedFilesAtDestination: destination
                                                         options: @{}
                                                  operationQueue: promiseQueue()
                                                          reader: ^(NSURL* fileURL, NSError* error)
        {
            const auto isLast = remaining->fetch_sub (1) <= 1;

            if (error == nil && fileURL != nil)
            {
                const juce::File file { juce::String::fromUTF8 (fileURL.path.UTF8String) };

                if (MediaSource::isSupported (file) && ! delivered->exchange (true))
                {
                    deliver (callback, file, {});
                    return;
                }
            }

            if (isLast && ! delivered->exchange (true))
                deliver (callback, {}, error != nil ? juce::String::fromUTF8 (error.localizedDescription.UTF8String)
                                                    : juce::String ("The app didn't provide a file Lumen can open"));
        }];
    }

    BOOL performDragOperationWithPromises (id self, SEL selector, id<NSDraggingInfo> sender)
    {
        requestPromisedFiles ([sender draggingPasteboard]);

        for (Class c = object_getClass (self); c != nil; c = class_getSuperclass (c))
            if (auto it = originalImplementations().find (c); it != originalImplementations().end())
                return ((BOOL (*) (id, SEL, id<NSDraggingInfo>)) it->second) (self, selector, sender);

        return NO;
    }

    void wrapPerformDragOperation (NSView* view)
    {
        Class viewClass = object_getClass (view);

        if (originalImplementations().count (viewClass) != 0)
            return;

        const SEL selector = @selector (performDragOperation:);
        Method method = class_getInstanceMethod (viewClass, selector);

        // Only wrap a method the class defines itself, never one inherited from NSView.
        if (method == nullptr
            || method_getImplementation (method) == class_getMethodImplementation (class_getSuperclass (viewClass), selector))
            return;

        originalImplementations()[viewClass] = method_setImplementation (method, (IMP) performDragOperationWithPromises);
    }
}

void FilePromises::beginDrag (juce::ComponentPeer* peer, const juce::File& destinationFolder, Callback onReceived)
{
    auto& state = dragState();
    state.active = true;
    state.folder = destinationFolder;
    state.onReceived = std::move (onReceived);

    if (peer != nullptr)
        if (NSView* view = (__bridge NSView*) peer->getNativeHandle())
            wrapPerformDragOperation (view);
}

void FilePromises::endDrag()
{
    dragState().active = false;
}

bool FilePromises::takePendingImport()
{
    return std::exchange (dragState().pendingImport, false);
}
