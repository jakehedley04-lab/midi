#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>

//==============================================================================
/**
    RealtimeHandoff<T> — safely hands an immutable object (e.g. a loaded sample,
    later a list of notes) from the message thread to the real-time audio thread.

    Rules it guarantees:
      * The audio thread never allocates, never frees and never waits on a lock.
      * An object is only ever deleted on the message thread, and only once the
        audio thread is provably no longer using it.

    How it works (a single "hazard pointer"):
      * publish() stores the newest object in `latest` and keeps it alive in a
        list owned by the message thread.
      * The audio thread calls acquire(): it announces which object it is about
        to use in `inUse`, then double-checks `latest` hasn't changed in the
        meantime (if it has, it retries). From then on that object is safe to
        read until the audio thread's next acquire().
      * collectGarbage() (message thread) deletes every retired object that is
        neither `latest` nor `inUse`.

    Threading:
      * publish(), getLatest(), collectGarbage(): message thread only.
      * acquire(): audio thread only (a single audio thread).
*/
template <typename T>
class RealtimeHandoff
{
public:
    RealtimeHandoff() = default;

    ~RealtimeHandoff()
    {
        // By the time this runs, audio processing has stopped, so everything can go.
        latest.store (nullptr);
        inUse.store (nullptr);
    }

    /** Makes `object` (may be nullptr) the one the audio thread will see next. */
    void publish (std::shared_ptr<const T> object)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        if (object != nullptr)
            alive.push_back (object);

        latestOwner = std::move (object);
        latest.store (latestOwner.get());
        collectGarbage();
    }

    /** Message thread: the most recently published object (shared ownership). */
    std::shared_ptr<const T> getLatest() const
    {
        JUCE_ASSERT_MESSAGE_THREAD
        return latestOwner;
    }

    /** Audio thread: returns the object to use for this block (may be nullptr).
        Wait-free in practice; lock-free in theory (it can only retry if the
        message thread publishes during the few instructions in between). */
    const T* acquire() noexcept
    {
        for (;;)
        {
            const T* candidate = latest.load();
            inUse.store (candidate);
            if (latest.load() == candidate)
                return candidate;
        }
    }

    /** Message thread: frees objects that are no longer needed. Call regularly
        (e.g. from a timer) so replaced objects don't pile up. */
    void collectGarbage()
    {
        JUCE_ASSERT_MESSAGE_THREAD
        const T* current = latest.load();
        const T* busy    = inUse.load();

        alive.erase (std::remove_if (alive.begin(), alive.end(),
                                     [&] (const std::shared_ptr<const T>& p)
                                     {
                                         return p.get() != current && p.get() != busy;
                                     }),
                     alive.end());
    }

private:
    std::atomic<const T*>  latest { nullptr };   // newest object (seq_cst)
    std::atomic<const T*>  inUse  { nullptr };   // object the audio thread is reading
    std::shared_ptr<const T>               latestOwner;  // message thread only
    std::vector<std::shared_ptr<const T>>  alive;        // message thread only

    JUCE_DECLARE_NON_COPYABLE (RealtimeHandoff)
};
