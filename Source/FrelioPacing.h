#pragma once
#include <atomic>
#include <memory>

namespace pacing {
// Instrument the single Receive invocation, not repaints by other threads.
// Only the renderer destructor writes to disk. No frame data are recorded.
enum Mark { Enter, Accepted, Prepare, Clock, Locks, PreCopy, Transfer, Copy, Paint, Submit, Target, Flip, Stats, Exit, N };
struct Entry {
    LONGLONG ticks[N]{};
    LONGLONG pts=0, requested=0, syncQpc=0;
    UINT id=0, seen=0, refresh=0, sync=0, timeout=0;
    int priority=0, hr=0;
};
inline thread_local Entry* current=nullptr;
inline void mark(Mark i) {
    if (current) {
        LARGE_INTEGER v; QueryPerformanceCounter(&v); current->ticks[i]=v.QuadPart;
    }
}
struct Buffer {
    static constexpr UINT capacity=16384;
    std::unique_ptr<Entry[]> entries;
    std::atomic<UINT> count{0};
    wchar_t path[1024]{};
    Buffer() {
        auto n=GetEnvironmentVariableW(L"FRELIO_MPC_TRACE",path,1000);
        if (n && n<1000) {
            wcscat_s(path,L".pace");
            entries.reset(new (std::nothrow) Entry[capacity]());
        }
    }
    ~Buffer() {
        if (!entries || !count.load()) return;
        FILE *f=nullptr;
        if (_wfopen_s(&f,path,L"ab") || !f) return;
        LARGE_INTEGER hz;
        QueryPerformanceFrequency(&hz);
        fprintf(f,"hz,pts,requested,id,seen,refresh,sync,syncq,timeout,priority,hr,enter,accepted,prepare,clock,locks,precopy,transfer,copy,paint,submit,target,flip,stats,exit\n");
        for (UINT i=0;i<count.load() && i<capacity;++i) {
            const auto& e=entries[i];
            fprintf(f,"%lld,%lld,%lld,%u,%u,%u,%u,%lld,%u,%d,%d",hz.QuadPart,e.pts,e.requested,
                e.id,e.seen,e.refresh,e.sync,e.syncQpc,e.timeout,e.priority,e.hr);
            for (auto v : e.ticks) fprintf(f,",%lld",v);
            fputc('\n',f);
        }
        fclose(f);
    }
};
struct Trace {
    Entry* prior=current;
    explicit Trace(Buffer& b, IMediaSample* sample) {
        current=nullptr;
        if (!b.entries) return;
        auto n=b.count.fetch_add(1);
        if (n>=Buffer::capacity) return;
        current=b.entries.get()+n;
        mark(Enter);
        REFERENCE_TIME stop;
        sample->GetTime(&current->pts,&stop);
        current->priority=GetThreadPriority(GetCurrentThread());
    }
    ~Trace() { mark(Exit);current=prior; }
};
} // namespace pacing
