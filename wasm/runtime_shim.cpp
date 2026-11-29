// GhostPixel - Team TriLogy
// runtime_shim.cpp : memory allocation for the WebAssembly build.
//
// The stock operator new reports failure by throwing std::bad_alloc, which
// needs a C++ exception runtime that plain clang + WASI does not ship.
// GhostPixel never relies on that exception, so the WebAssembly build uses
// these malloc-based versions instead. The console build does not use this file.

#include <cstdlib>
#include <new>

void* operator new(std::size_t n) {
    void* p = std::malloc(n ? n : 1);
    if (!p) std::abort();
    return p;
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept { return std::malloc(n ? n : 1); }
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept { return std::malloc(n ? n : 1); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { std::free(p); }

// Parts of libc++ (std::to_string's object file, for example) are compiled
// with references to the exception runtime. GhostPixel never throws, so if
// one of those paths were ever reached it is a bug: stop cleanly instead.
extern "C" void* __cxa_allocate_exception(std::size_t) { std::abort(); }
extern "C" void __cxa_throw(void*, void*, void (*)(void*)) { std::abort(); }
